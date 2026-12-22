/* Rev 6 host adapter. Both the PWM and software clock drive the same Z80 pins. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

/* The monitor exports its own z80_reset(address). */
#define z80_reset rz80_reset
#include "rz80/z80.h"
#undef z80_reset

#include "avr_spi.h"
#include "avr_timer.h"
#include "avr_uart.h"
#include "chipsel.h"
#include "board.h"
#include "bus.h"
#include "console.h"
#include "dma.h"
#include "control.h"
#include "io.h"
#include "memory.h"
#include "rtc.h"
#include "simh/irq.h"
#include "uart.h"

static z80_t cpu;
static uint8_t iox[8][OLATB + 1], opcode, reg, phase;
static uint8_t ram[512 * 1024], banks;
static uint16_t period;
static unsigned cycles, timer_phase, last_poll;
static uint32_t elapsed_ms;
static bool rtc_running;
static uint32_t rtc_started;
static uint8_t address, latch, strobes, high_address;
static uint8_t iowait_jumper = IOWAIT_ALL;
static bool driving, memory_request, clock_high, initialized, bus_dma_pending;
static uint8_t pulse, external;
static unsigned pause_event, io_events;
static bool pause_after, early_wait_sample, pause_dispatch;
static int expected_banks = -1;
static bool bad_probe, bad_revision, reject_probe, probe_after_boot;
static uint8_t active_ctrl, bdos_function, bad_setting;
static unsigned setting_attempts;
static bool setting_abort, setting_exercised;
static bool bdos_first_operand, halt_next_fetch;

void board_halt_next_fetch(void)
{
    halt_next_fetch = true;
}

void board_bad_probe(bool revision, bool requester)
{
    bad_probe = !requester;
    bad_revision = revision;
    probe_after_boot = requester;
}

void board_bad_setting(uint8_t function, bool requester)
{
    board_bad_probe(false, requester);
    bad_setting = function;
    setting_abort = requester;
}

void board_check_probe(void)
{
    if (bad_setting) {
        if (!setting_exercised || (!setting_abort && setting_attempts < 3))
            board_failure("failed setting was not checked and retried");
        return;
    }
    if (!reject_probe)
        board_failure("malformed probe was not exercised");
}

void board_pause_io(unsigned event, bool after)
{
    pause_event = event;
    pause_after = after;
}

void board_check_pause(void)
{
    if (pause_event || pause_dispatch)
        board_failure("requested I/O pause was not exercised");
}

void board_expect_banks(uint8_t expected)
{
    expected_banks = expected;
}
static rtc_time_t rtc = {
    .year = 0x26, .month = 0x12, .day = 0x10, .hour = 0x20, .minute = 0x30, .weekday = 5
};

static uint8_t* mapped(uint16_t addr)
{
    unsigned page = addr < 0x8000 ? banks & 15 : banks >> 4;
    return &ram[page * 32768 + (addr & 0x7fff)];
}

enum { HISTORY = 32 };
static struct fetch {
    uint16_t pc;
    uint8_t banks, opcode;
} history[HISTORY];
static unsigned next_fetch, fetch_count;
static uint8_t last_port, last_data, last_command, mailbox[2], last_tx;
static bool last_write, saw_io, saw_dma, saw_tx;
static uint8_t mapper_writes[HISTORY];
static unsigned mapper_count;

/* Time the batch with two clock reads, including guest validation between
 * requests. Start after loading the PRG and stop before console output. */
enum { BATCH_SIZE = 4096, BAD_REPLY = BATCH_SIZE / 2 };
static bool benchmark, corrupt_reply, timed_batch;
static unsigned free_reply;
static unsigned requests, selector_reads;
static double started, finished;

double board_seconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER ticks, frequency;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&ticks))
        board_failure("performance counter unavailable");
    return (double)ticks.QuadPart / frequency.QuadPart;
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        board_failure("monotonic clock unavailable");
    return now.tv_sec + now.tv_nsec * 1e-9;
#endif
}

void board_benchmark(bool corrupt)
{
    benchmark = true;
    corrupt_reply = corrupt;
}

void board_benchmark_report(void)
{
    unsigned expected = corrupt_reply ? BAD_REPLY : BATCH_SIZE;
    if (selector_reads != expected)
        board_failure("unexpected selector read count");
    if (requests != expected)
        board_failure("unexpected FGETFREE request count");
    if (!corrupt_reply) {
        if (finished <= started)
            board_failure("missing FGETFREE timing");
        printf("FGETFREE %u %.9f s\n", requests, finished - started);
    }
}

static void select_banks(uint8_t value)
{
    banks = value;
    mapper_writes[mapper_count++ % HISTORY] = value;
}

static void trace_reset(const char* event)
{
    if (console_active)
        return;
    fprintf(stderr, "%s banks=%02x vector=%02x %02x %02x watch=%u\n",
            event, banks, *mapped(0), *mapped(1), *mapped(2), watch_flag);
}

_Noreturn void board_failure(const char* reason)
{
    fprintf(stderr, "%s after %u cycles, PC=%04x banks=%02x watch=%u\n",
            reason, cycles, cpu.rf[RFP_PC], banks, watch_flag);
    if (saw_io)
        fprintf(stderr, "Last %s %02x=%02x\n", last_write ? "OUT" : "IN", last_port, last_data);
    if (saw_dma)
        fprintf(stderr, "DMA=%02x mailbox=%02x %02x\n", last_command, mailbox[0], mailbox[1]);
    if (saw_tx)
        fprintf(stderr, "Last UART0 TX=%02x\n", last_tx);
    fprintf(stderr, "Recent bank selections:");
    for (unsigned i = mapper_count > HISTORY ? mapper_count - HISTORY : 0; i < mapper_count; i++)
        fprintf(stderr, " %02x", mapper_writes[i % HISTORY]);
    fputc('\n', stderr);
    fprintf(stderr, "Recent fetches (banks:PC=opcode)\n");
    for (unsigned i = 0; i < fetch_count; i++) {
        struct fetch f = history[(next_fetch + HISTORY - fetch_count + i) % HISTORY];
        fprintf(stderr, "%02x:%04x=%02x ", f.banks, f.pc, f.opcode);
    }
    fputc('\n', stderr);
    if (console_active)
        console_exit(EXIT_FAILURE);
    exit(1);
}

/* Respond only to complete prompts. Space bytes by one 115200-baud frame
 * at 10 MHz, and route even the deliberate halt through the RX ISR. */
static const char* prompt;
static const char* const* responses;
static const char* input;
static unsigned matched, deliver_at, delay_cycles;
static bool sent_halt, inject_aux;
static const char boot_prompt[] = "Boot [H=Help]:";

void host_uart_tx(uint8_t byte)
{
    putchar(byte);
    saw_tx = true;
    last_tx = byte;
    if (!prompt)
        return;
    matched = byte == prompt[matched] ? matched + 1 : (byte == prompt[0]);
    if (prompt[matched])
        return;
    matched = 0;
    if (inject_aux) {
        inject_aux = false;
        host_uart_rx(1, 0x19);
        fprintf(stderr, "cycle %u UART1 RX=19 watch=%u\n", cycles, watch_flag);
        assert(uart_peek(1) == 0x19);
        prompt = boot_prompt;
        return;
    }
    deliver_at = cycles + delay_cycles;
    if (responses && *responses) {
        input = *responses++;
        if (probe_after_boot && (!strcmp(input, "CPNETLDR\r") || !strcmp(input, "NDOS3\r"))) {
            bad_probe = true;
            probe_after_boot = false;
        }
        prompt = "A>";
    } else {
        static char halt_input[2];
        halt_input[0] = watch_key;
        input = halt_input;
        prompt = NULL;
    }
}

void board_boot(const char* const* commands, unsigned delay, bool aux)
{
    trace_reset("before load");
    inject_aux = aux;
    prompt = aux ? "MD0: TY" : boot_prompt;
    matched = 0;
    responses = commands;
    delay_cycles = delay;
    sent_halt = false;
}

bool board_sent_halt(void)
{
    return sent_halt;
}

static void reset_released(void)
{
    cycles = timer_phase = last_poll = 0;
    next_fetch = fetch_count = 0;
    saw_io = saw_dma = saw_tx = false;
    if (initialized) {
        trace_reset("at reset");
        if (expected_banks >= 0 && banks != expected_banks)
            board_failure("wrong mapping at reset");
    }
}

void board_pulse(uint8_t signal)
{
    assert(signal == RESET || signal == NMI);
    pulse = signal;
}

static void drive_inputs(void)
{
    uint8_t released = iox[0][IODIRA] & ~external;
    cpu.pins.reset_n = released & RESET;
    cpu.pins.int_n = released & INTERRUPT;
    cpu.pins.nmi_n = released & NMI;
}

/* Drive RAM and peripherals from the active strobes. A strobe may
 * last several phases, including any extra wait states. */
static void clock_edge(void)
{
    z80_pins_t* p = &cpu.pins;
    bool rd = p->rd_n, wr = p->wr_n, iorq = p->iorq_n;
    clock_high = !clock_high;
    z80_phase_step(&cpu);
    if (!p->busack_n)
        assert(!p->addr_drive && !p->ctl_drive && !p->data_drive);
    if (!p->rfsh_n)
        assert(p->rd_n && p->wr_n);
    if (!p->mreq_n) {
        if (!p->rd_n) {
            p->data_in = *mapped(p->addr);
            if (rd && !p->m1_n && p->reset_n) {
                if (halt_next_fetch) {
                    halt_next_fetch = false;
                    p->data_in = *mapped(p->addr) = 0x76;
                }
                if (!fetch_count && initialized) {
                    assert(p->addr == 0);
                    trace_reset("first fetch");
                    if (expected_banks >= 0) {
                        if (banks != expected_banks)
                            board_failure("wrong mapping at first fetch");
                        expected_banks = -1;
                    }
                }
                history[next_fetch] = (struct fetch){ p->addr, banks, p->data_in };
                next_fetch = (next_fetch + 1) % HISTORY;
                if (fetch_count < HISTORY)
                    fetch_count++;
                /* Poll at the start of a fetch. A halt key during a port
                 * cycle could release /WAIT before the firmware services it. */
                if (console_guest && !watch_flag && cycles - last_poll >= 4096) {
                    last_poll = cycles;
                    console_receive();
                }
            }
        } else if (wr && !p->wr_n)
            *mapped(p->addr) = p->data_out;
    } else if (!p->iorq_n) {
        if (!p->m1_n) {
            p->data_in = driving ? latch : 0xff;
#if FEAT_SIMH_PSEUDO
            if (iorq && simh_irq_pending())
                p->wait_n = !p->busreq_n;
#endif
        } else if ((rd && !p->rd_n) || (wr && !p->wr_n)) {
            last_port = p->addr;
            last_write = !p->wr_n;
            if (!console_active && !saw_io)
                fprintf(stderr, "cycle %u first guest %s %02x\n", cycles, last_write ? "OUT" : "IN", last_port);
            saw_io = true;
            last_data = last_write ? p->data_out : 0xff;
            if (pause_event && ++io_events == pause_event) {
                if (pause_after)
                    pause_dispatch = true;
                else {
                    /* PWM may sample WAIT just before this transaction starts. */
                    early_wait_sample = period != 0;
                    host_uart_rx(0, watch_key);
                }
                pause_event = 0;
            }
            /* The 512 KiB RAM board decodes all of 70h-7Fh. */
            if (last_write && (last_port & 0xf0) == (MEM_BANK_BASE & 0xf0))
                select_banks(last_data);
            if (last_write && last_port == CTRL_BASE) {
                active_ctrl = last_data;
                bdos_first_operand = active_ctrl == 0x50;
                if (reject_probe && active_ctrl >= 0x50 && active_ctrl <= 0x57)
                    board_failure("BDOS request after failed discovery");
                bus_dma_pending = true;
                if (benchmark && last_data == 0)
                    timed_batch = !timed_batch;
                if (benchmark && timed_batch && last_data == 0x3a) {
                    free_reply = 7;
                    if (!requests)
                        started = board_seconds();
                }
            }
            if (last_write && last_port == CTRL_BASE + 1 && bdos_first_operand) {
                bdos_function = last_data;
                bdos_first_operand = false;
                if (bdos_function == bad_setting && bad_setting)
                    setting_attempts++;
                if (bad_probe && bad_revision && bdos_function != 0xff)
                    board_failure("BDOS side effect before revision probe");
            }
            p->data_in = 0xff;
            p->wait_n = !p->busreq_n;
        }
    }
    if (clock_high || !(iox[0][IODIRA] & RESET))
        return;
    if (!console_active && cycles == 100000000)
        board_failure("cycle budget exceeded");
    cycles++;
    if (pulse && cycles == 128) {
        external = pulse;
        pulse = 0;
        drive_inputs();
    } else if (external && cycles == 132) {
        external = 0;
        drive_inputs();
    }
    if (input && cycles >= deliver_at) {
        uint8_t byte = *input++;
        host_uart_rx(0, byte);
        fprintf(stderr, "cycle %u UART0 RX=%02x watch=%u\n", cycles, byte, watch_flag);
        if (!*input)
            input = NULL;
        deliver_at = cycles + 869;
        if (byte == watch_key)
            sent_halt = true;
    }
    if (period) {
        timer_phase += period;
        if (timer_phase >= F_CPU / 100) {
            timer_phase -= F_CPU / 100;
            elapsed_ms += 10;
        }
    }
}

uint8_t timer_pwm_start_ticks(uint16_t period_ticks, uint16_t high_ticks)
{
    period = period_ticks;
    console_guest = console_active;
    return 1;
}

uint32_t timer_millis(void)
{
    return elapsed_ms + timer_phase / (F_CPU / 1000);
}

void timer_pwm_stop(void)
{
    period = 0;
    console_stop();
}

static uint8_t controls(void)
{
    const z80_pins_t* p = &cpu.pins;
    uint8_t pins = (p->m1_n ? M1 : 0) | (p->halt_n ? HALT : 0) | (p->iorq_n ? IORQ : 0)
        | (p->mreq_n ? MREQ : 0) | RESET | INTERRUPT | NMI;
    pins &= ~external;
    uint8_t inputs = iox[0][IODIRA];
    return (pins & inputs) | (iox[0][OLATA] & ~inputs);
}

static bool expander_interrupt(void)
{
    uint8_t low = external | (cpu.pins.halt_n ? 0 : HALT)
        | (cpu.pins.iorq_n ? 0 : IORQ);
    return low & iox[0][GPINTENA];
}

static void run_clock(void)
{
    const z80_pins_t* p = &cpu.pins;
    while (p->busreq_n && p->wait_n && !watch_flag &&
           !expander_interrupt()
#if FEAT_SIMH_PSEUDO
           && !(p->int_n && simh_irq_pending())
#endif
           ) {
        clock_edge();
#if FEAT_SIMH_PSEUDO
        if (simh_irq_timer_active())
            simh_irq_poll(timer_millis());
#endif
        if (!p->wait_n) {
            /* Let PWM continue beyond the normal end of the I/O cycle.
             * The CPU must hold the transaction until /BUSRQ frees /WAIT. */
            uint16_t addr = p->addr;
            bool acknowledge = !p->m1_n;
            for (unsigned i = 0; i < 8; i++) {
                clock_edge();
                assert(!p->iorq_n && p->addr == addr);
                if (!acknowledge) {
                    assert(p->rd_n == last_write);
                    assert(p->wr_n != last_write && (!last_write || p->data_out == last_data));
                }
            }
        }
    }
}

uint8_t mock_gpio_read(uint8_t port)
{
    const z80_pins_t* p = &cpu.pins;
    switch (port) {
    case B:
        /* During PWM advance to the next event visible to z80_run.
         * A second sample of the same port must still see a pending wait. */
        if (period)
            run_clock();
        {
            bool wait_n = p->wait_n;
            if (early_wait_sample) {
                early_wait_sample = false;
                wait_n = true;
            }
            if (!p->busack_n && p->busreq_n &&
                !(iox[0][IODIRA] & IORQ) && !(iox[0][OLATA] & IORQ) &&
                !(iox[0][OLATA] & MWAIT) &&
                (iowait_jumper & (1u << (address >> 6))))
                wait_n = false;
            return (p->busreq_n ? BUSRQ : 0) | (wait_n ? WAIT : 0)
                | (expander_interrupt() ? 0 : IOXINT);
        }
    case D:
        return (clock_high ? CLK : 0) |
            (p->busack_n ? BUSACK | (p->rd_n ? RD : 0) | (p->wr_n ? WR : 0) : strobes);
    case A:
        return p->busack_n ? p->addr : address;
    case C:
        if (driving)
            return latch;
        if (p->busack_n)
            return p->data_drive ? p->data_out : p->data_in;
        if (memory_request && !(strobes & RD))
            return *mapped((high_address << 8) | address);
        return 0xff;
    default:
        abort();
    }
}

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    if (port == A)
        assert(!cpu.pins.busack_n);
    if (port == C) {
        driving = output;
        if (output && !cpu.pins.iorq_n && (!cpu.pins.rd_n || !cpu.pins.m1_n)) {
            last_data = cpu.pins.data_in = latch;
            /* Change only what reaches the guest, after the AVR supplied the byte. */
            if (bad_probe && bad_setting && active_ctrl == 0x50 &&
                bdos_function == bad_setting && last_port == CTRL_BASE + 1 &&
                setting_attempts == (setting_abort ? 1 : 2)) {
                bad_probe = false;
                setting_exercised = true;
                reject_probe = setting_abort;
                cpu.pins.data_in ^= 1;
            }
            if (bad_probe && !bad_setting &&
                ((!bad_revision && active_ctrl == 1 && last_port == CTRL_BASE) ||
                 (bad_revision && active_ctrl == 0x50 && bdos_function == 0xff &&
                  last_port == CTRL_BASE + 1))) {
                bad_probe = false;
                reject_probe = true;
                cpu.pins.data_in ^= 1;
            }
            if (benchmark && timed_batch && last_port == CTRL_BASE) {
                if (++selector_reads == BAD_REPLY && corrupt_reply)
                    cpu.pins.data_in ^= 1;
            }
            if (benchmark && timed_batch && last_port == CTRL_BASE + 1 && free_reply && !--free_reply && requests == BATCH_SIZE)
                finished = board_seconds();
            if (!console_active && last_port == 0x13)
                fprintf(stderr, "cycle %u guest IN 13=%02x\n", cycles, latch);
        }
    }
}

void mock_gpio_write(uint8_t port, uint8_t value)
{
    if (port == A)
        address = value;
    else if (port == C)
        latch = value;
}

void mock_gpio_control(uint8_t port, uint8_t mask, bool high)
{
    if (port == B && mask == BUSRQ) {
        if (high && pause_dispatch) {
            pause_dispatch = false;
            host_uart_rx(0, watch_key);
        }
        cpu.pins.busreq_n = high;
        if (!high)
            cpu.pins.wait_n = true;
        else if (bus_dma_pending) {
            /* Capture completion before the guest can switch banks. */
            bus_dma_pending = false;
            saw_dma = true;
            last_command = last_data;
            if (benchmark && timed_batch && last_command == 0x3a) {
                ++requests;
                /* Simulate a failed FAT request. */
                if (corrupt_reply && requests == BAD_REPLY)
                    control_mock_fail_reply();
            }
            mailbox[0] = control_sel_read();
            mailbox[1] = 0;
        }
    } else if (port == D && mask == CLK) {
        if (high != clock_high)
            clock_edge();
    } else if (port == D) {
        strobes = high ? strobes | mask : strobes & ~mask;
        if (!high && (mask & WR)) {
            assert(!cpu.pins.busack_n && driving);
            if (memory_request)
                *mapped((high_address << 8) | address) = latch;
            else if ((address & 0xf0) == (MEM_BANK_BASE & 0xf0))
                select_banks(latch);
        }
    }
}

void mock_gpio_toggle(uint8_t port, uint8_t mask)
{
    assert(port == D && mask == CLK);
    clock_edge();
}

/* Run the production IOX driver. Model addressed BANK=0 registers here.
 * The IOX mock separately exercises BANK and HAEN recovery. */
static bool expander_selected;
static unsigned spi_byte, spi_transfers;
static spi_speed_t speed;

unsigned board_spi_transfers(void) { return spi_transfers; }

void cs_init(void) {}
void spi_init(void)
{
    speed = SPI_FAST;
    for (unsigned i = 0; i < 8; ++i)
        iox[i][IODIRA] = iox[i][IODIRB] = 0xff;
}

void spi_speed(spi_speed_t value) { speed = value; }

void cs_activate(chipsel_t device)
{
    assert(speed == SPI_FAST);
    if (device == CS_IOX) {
        assert(!expander_selected);
        if (spi_byte) {
            if (!console_active)
                assert(spi_byte == (spi_transfers ? 256 : 3));
            spi_transfers++;
        }
        spi_byte = phase = 0;
        expander_selected = true;
    } else {
        assert(device == CS_IDLE && expander_selected && (phase == 3 || phase == 4));
        expander_selected = false;
    }
}

uint8_t spi_exchange(uint8_t value)
{
    if (!expander_selected) {
        /* Only the scripted SPI test requires a particular pair of transfers.
         * On the console each chip selection starts a fresh reply. */
        assert(!((iox[1][IODIRB] | iox[1][OLATB]) & 0x10));
        unsigned index = spi_byte++;
        if (!console_active) {
            static const uint8_t command[] = { 1, 0x80, 0 };
            if (!spi_transfers)
                assert(speed == SPI_SLOW && index < sizeof command && command[index] == value);
            else
                assert(spi_transfers == 1 && speed == SPI_FAST && index < 256 && value == 0xff);
        }
        if (speed == SPI_FAST)
            return (uint8_t)index;
        static const uint8_t reply[] = { 0xff, 2, 0xa5 };
        return index < sizeof reply ? reply[index] : 0xff;
    }
    if (++phase == 1) {
        opcode = value;
        return 0;
    }
    if (phase == 2) {
        assert(value <= OLATB);
        reg = value;
        return 0;
    }
    unsigned chip = (opcode >> 1) & 7;
    uint8_t* regs = iox[chip];
    if (opcode & 1) {
        if (phase == 4)
            reg ^= 1; // BANK=0 byte mode alternates the A and B registers.
        if (!chip && (reg == GPIOA || reg == INTCAPA))
            return controls();
        if (!chip && reg == GPIOB && regs[IODIRB])
            return cpu.pins.addr >> 8;
        if (chip == 1 && reg == GPIOA && regs[IODIRA] == 0xfe)
            return (regs[OLATA] & ~2) | ((regs[OLATA] & 1) << 1); // A0 to A1
        if (chip && (reg == GPIOA || reg == GPIOB)) {
            uint8_t bank = reg & 1;
            uint8_t dir = regs[IODIRA + bank];
            return ((regs[reg] & dir) | (regs[OLATA + bank] & ~dir)) ^ regs[IPOLA + bank];
        }
        return regs[reg];
    }
    if (phase == 4 && !(regs[IOCONA] & BANK))
        reg ^= 1;
    regs[reg] = value;
    if (reg == GPIOA || reg == GPIOB)
        regs[reg + 2] = value;
    if (!chip) {
        if (reg == IOX_GPIO(ADDRHI_PORT))
            high_address = value;
        if (reg == IOX_GPIO(CTRLX_PORT))
            memory_request = !(value & MREQ);
        if (reg == IOX_IODIR(CTRLX_PORT)) {
            if (!cpu.pins.reset_n && !external && (value & RESET))
                reset_released();
            drive_inputs();
        }
    }
    return 0;
}

void board_init(void)
{
    z80_init(&cpu);
    bus_init();
    initialized = true;
}

void sn76489_mute(void) {}
/* The ZSDOS clock loader needs to observe a real seconds transition.
 * Other scenarios retain the historical fixed calendar fixture. */
void board_clock_run(void)
{
    rtc_started = timer_millis();
    rtc_running = true;
}

void rtc_get(rtc_time_t* value)
{
    *value = rtc;
    if (rtc_running) {
        uint32_t seconds = rtc_to_decimal(rtc.hour) * 3600UL +
            rtc_to_decimal(rtc.minute) * 60UL + rtc_to_decimal(rtc.second) +
            (timer_millis() - rtc_started) / 1000;
        // The clock detection scenario runs for a few seconds on one date.
        assert(seconds < 24UL * 3600);
        value->hour = rtc_from_decimal(seconds / 3600);
        value->minute = rtc_from_decimal(seconds / 60 % 60);
        value->second = rtc_from_decimal(seconds % 60);
    }
}

void rtc_set(const rtc_time_t* value)
{
    rtc = *value;
    rtc_started = timer_millis();
}
