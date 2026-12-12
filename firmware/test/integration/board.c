/* Rev 6 host adapter. The AVR's run loop samples /WAIT and then /IOXINT.
 * Advance the CPU to the next observable event on the first sample and
 * hold its pins stable until the dispatcher finishes that transaction. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

/* The monitor exports its own z80_reset(address). */
#define CHIPS_IMPL
#define z80_reset chips_reset
#include "chips/z80.h"
#undef z80_reset

#include "avr_uart.h"
#include "board.h"
#include "bus.h"
#include "dma.h"
#include "rtc.h"
#include "uart.h"

static z80_t cpu;
static uint64_t pins;
static uint8_t ram[512 * 1024], banks;
static uint8_t divider = 2;
static unsigned cycles, timer_phase;
static uint8_t address, latch, strobes, high_address;
static bool driving, memory_request, sampling_interrupt;
static uint8_t iox[8][32], nvram[31];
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
static unsigned fetches;
static uint8_t last_port, last_data, last_command, mailbox[2], last_tx;
static bool last_write, saw_io, saw_dma, saw_tx;
static uint8_t mapper_writes[HISTORY];
static unsigned mapper_count;

static void select_banks(uint8_t value)
{
    banks = value;
    mapper_writes[mapper_count++ % HISTORY] = value;
}

static void trace_reset(const char* event)
{
    fprintf(stderr, "%s banks=%02x vector=%02x %02x %02x watch=%u\n",
            event, banks, *mapped(0), *mapped(1), *mapped(2), watch_flag);
}

void board_failure(const char* reason)
{
    fprintf(stderr, "%s after %u cycles, PC=%04x banks=%02x watch=%u\n",
            reason, cycles, cpu.pc, banks, watch_flag);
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
    for (unsigned i = fetches > HISTORY ? fetches - HISTORY : 0; i < fetches; i++) {
        struct fetch f = history[i % HISTORY];
        fprintf(stderr, "%02x:%04x=%02x ", f.banks, f.pc, f.opcode);
    }
    fputc('\n', stderr);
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

/* Return true only for an actual guest I/O cycle. A timer interrupt or
 * a UART wakeup can arrive while the previous cycle's pins are still set. */
static bool advance(void)
{
    for (;;) {
        if (cycles == 100000000)
            board_failure("cycle budget exceeded");
        cycles++;
        if (input && cycles >= deliver_at) {
            uint8_t byte = *input++;
            host_uart_rx(0, byte);
            fprintf(stderr, "cycle %u UART0 RX=%02x watch=%u\n", cycles, byte, watch_flag);
            if (!*input)
                input = NULL;
            deliver_at = cycles + 869;
            if (byte == watch_key) {
                sent_halt = true;
                return false;
            }
        }
        timer_phase += divider;
        if (timer_phase >= F_CPU / 100) {
            timer_phase -= F_CPU / 100;
            dma_timer_tick_100hz();
            if (dma_timer_irq_pending() && !(pins & Z80_INT))
                return false;  /* Let the production run loop assert /INT. */
        }
        pins = z80_tick(&cpu, pins);
        uint16_t addr = Z80_GET_ADDR(pins);
        if (pins & Z80_MREQ) {
            uint8_t* data = mapped(addr);
            if (pins & Z80_RD) {
                Z80_SET_DATA(pins, *data);
                if (pins & Z80_M1) {
                    if (!fetches)
                        trace_reset("first fetch");
                    history[fetches++ % HISTORY] = (struct fetch){ addr, banks, *data };
                }
            } else if (pins & Z80_WR) {
                *data = Z80_GET_DATA(pins);
            }
        } else if (pins & Z80_IORQ) {
            if (pins & Z80_M1) {
                Z80_SET_DATA(pins, 0xff);
                continue;
            }
            last_port = address = (uint8_t)addr;
            last_write = (pins & Z80_WR) != 0;
            if (!saw_io)
                fprintf(stderr, "cycle %u first guest %s %02x\n", cycles, last_write ? "OUT" : "IN", address);
            saw_io = true;
            strobes = last_write ? RD : WR;
            if (last_write) {
                last_data = Z80_GET_DATA(pins);
                if (address == BANK_PORT)
                    select_banks(last_data);
            } else {
                last_data = 0xff;
                Z80_SET_DATA(pins, 0xff);
            }
            return true;
        }
        if (pins & Z80_HALT)
            return false;
    }
}

uint8_t mock_gpio_read(uint8_t port)
{
    switch (port) {
    case B:
        sampling_interrupt = !sampling_interrupt;
        if (sampling_interrupt)
            return advance() ? 0 : WAIT;
        return pins & Z80_HALT ? 0 : IOXINT;
    case D:
        return strobes;  /* /BUSACK asserted immediately on request. */
    case A:
        return address;
    case C:
        if (memory_request)
            return *mapped((high_address << 8) | address);
        if (driving)
            return latch;
        return (pins & Z80_IORQ) ? Z80_GET_DATA(pins) : 0xff;
    default:
        abort();
    }
}

void mock_gpio_direction(uint8_t port, uint8_t mask, bool output)
{
    if (port == C) {
        driving = output;
        if (output && (pins & Z80_IORQ) && (pins & Z80_RD)) {
            last_data = latch;
            if (address == 0x03)
                fprintf(stderr, "cycle %u guest IN 03=%02x\n", cycles, latch);
            Z80_SET_DATA(pins, latch);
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
    if (port != D || mask != WR || high)
        return;
    if (memory_request)
        *mapped((high_address << 8) | address) = latch;
    else if (address == BANK_PORT)
        select_banks(latch);
}

void mock_gpio_toggle(uint8_t port, uint8_t mask) { abort(); }

void iox0_write(uint8_t reg, uint8_t value)
{
    if (reg == IOX_GPIO(ADDRHI_PORT))
        high_address = value;
}

uint8_t iox0_read(uint8_t reg)
{
    assert(reg == IOX_INTCAP(CTRLX_PORT));
    return RESET | INTERRUPT | NMI | (pins & Z80_HALT ? 0 : HALT);
}

void iox0_set(uint8_t reg, uint8_t mask)
{
    if (reg == IOX_GPIO(CTRLX_PORT) && mask == MREQ)
        memory_request = false;
    if (reg == IOX_IODIR(CTRLX_PORT) && mask == INTERRUPT)
        pins &= ~Z80_INT;
}

void iox0_clear(uint8_t reg, uint8_t mask)
{
    if (reg == IOX_GPIO(CTRLX_PORT) && mask == MREQ)
        memory_request = true;
    if (reg == IOX_IODIR(CTRLX_PORT) && mask == INTERRUPT)
        pins |= Z80_INT;
}

void bus_reset(void)
{
    pins = z80_init(&cpu);
    cycles = fetches = 0;
    saw_io = saw_dma = saw_tx = false;
    sampling_interrupt = false;

    /* The Z80 can fetch 0000h while bus_reset clocks it to /BUSACK.
     * A later bank change would be too late for the first opcode. */
    trace_reset("at reset");
    if (mapped(0) != &ram[base_addr % sizeof ram])
        board_failure("wrong bank for reset fetch");
}

uint8_t bus_request(void) { return 1; }
uint8_t bus_release(void)
{
    /* Capture completion while the mailbox is still in the issuing bank.
     * Disk status is byte 1, system status is byte 0. */
    if ((pins & Z80_IORQ) && last_write && last_port == 7) {
        saw_dma = true;
        last_command = last_data;
        uint16_t addr = dma_mailbox_address();
        mailbox[0] = *mapped(addr);
        mailbox[1] = *mapped(addr + 1);
    }
    return 1;
}
void clk_run(void) {}
void clk_stop(void) {}
void sn76489_mute(void) {}
bus_stat bus_status(void) { abort(); }
void bus_log(bus_stat status) { abort(); }
uint8_t get_clkdiv(void) { return divider; }
void set_clkdiv(uint8_t value) { divider = value; }
uint8_t iox_read(uint8_t chip, uint8_t reg) { return iox[chip][reg]; }
void iox_write(uint8_t chip, uint8_t reg, uint8_t value) { iox[chip][reg] = value; }
void rtc_get(rtc_time_t* value) { *value = rtc; }
void rtc_set(const rtc_time_t* value) { rtc = *value; }
uint8_t rtc_nvram_size(void) { return sizeof nvram; }
uint8_t rtc_nvram_read(uint8_t index) { return nvram[index]; }
void rtc_nvram_write(uint8_t index, uint8_t value) { nvram[index] = value; }
