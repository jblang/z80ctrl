#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "simh/acia.h"
#include "io.h"
#include "memory.h"
#include "simh/simh.h"
#include "simh/irq.h"
#include "simh/internal.h"

static uint8_t ram[65536];
mem_type_t mem_type = MEM_64K;
void (*dma_function)(void);
uint8_t dma_pending;
static char attached[128];
static unsigned prepares, attaches, detaches, rewinds, ends, closes;
static unsigned match_index;
static bool fail_first, fail_next;
static const char* find_directory = "/SRC";
static uint8_t divider = 4;
static unsigned clock_restarts;
static uint32_t millis;
static uint16_t set_clock_addr;
static bool set_clock_cpm3;
volatile uint8_t watch_flag;
uint8_t get_clkdiv(void) { return divider; }
void set_clkdiv(uint8_t div) { divider = div; }
void clk_run(void) { clock_restarts++; }
int printf_P(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    int result = vprintf(format, args);
    va_end(args);
    return result;
}
uint32_t timer_millis(void) { return millis; }
bool iorq_port_enabled(uint8_t port) { (void)port; return true; }
bool clock_get(bool cpm3, uint8_t* out)
{
    for (uint8_t i = 0; i < (cpm3 ? 5 : 6); i++)
        out[i] = i + 1;
    return true;
}
void clock_set(bool cpm3, uint16_t addr)
{
    set_clock_cpm3 = cpm3;
    set_clock_addr = addr;
}

void mem_read16(uint16_t addr, void* buf, uint16_t len)
{
    assert((uint32_t)addr + len <= sizeof ram);
    memcpy(buf, ram + addr, len);
}

void tape_prepare_read(void) { prepares++; }
bool tape_attach(uint8_t dir, const char* filename)
{
    assert(dir <= ACIA_INPUT);
    strcpy(attached, filename);
    attaches++;
    return true;
}
bool tape_detach(uint8_t dir) { assert(dir <= ACIA_INPUT); detaches++; return true; }
void tape_rewind(void) { rewinds++; }
void tape_end(void) { ends++; }

FRESULT f_findfirst(DIR* dp, FILINFO* fno, const TCHAR* path, const TCHAR* pattern)
{
    assert(!strcmp(path, find_directory));
    assert(!strcmp(pattern, "*.TXT"));
    dp->pat = pattern;
    if (fail_first)
        return FR_DISK_ERR;
    match_index = 0;
    strcpy(fno->fname, "A.TXT");
    return FR_OK;
}
FRESULT f_findnext(DIR* dp, FILINFO* fno)
{
    assert(!strcmp(dp->pat, "*.TXT"));
    if (fail_next)
        return FR_DISK_ERR;
    strcpy(fno->fname, match_index++ == 0 ? "B.TXT" : "");
    return FR_OK;
}
FRESULT f_closedir(DIR* dp) { (void)dp; closes++; return FR_OK; }

static void out(uint8_t data)
{
    simh_write(data);
    if (dma_function) {
        dma_function();
        dma_function = NULL;
    }
}

static void tail(uint16_t addr, const char* name)
{
    ram[addr] = 0x80 | (strlen(name) + 1);
    ram[addr + 1] = ' ';
    memcpy(ram + addr + 2, name, strlen(name));
}

static void read_name(const char* name)
{
    do {
        out(0x1d);
        assert(simh_read() == (uint8_t)*name);
    } while (*name++);
}

int main(void)
{
    assert(simh_read() == 0);
    out(0x06);
    for (const char* p = "SIMH003"; *p; p++)
        assert(simh_read() == *p);
    assert(!simh_read() && !simh_read());
    out(0x06);
    assert(simh_read() == 'S');
    out(0x1c);
    assert(simh_read() == '/');
    out(0xff);
    assert(!simh_read());
    out(0x12);
    assert(!simh_read());
    out(0x1b); // Idle returns immediately and leaves no reply.
    assert(!simh_read());

    tail(0x80, "SRC/*.TXT");
    out(0x1d);
    read_name("SRC/A.TXT");
    tail(0x80, "SRC/A.TXT");
    simh_write(4); // bus timeout leaves result failing
    assert(prepares == 1 && attaches == 0 && simh_read() != 0);
    dma_function = NULL;
    out(4);
    assert(!simh_read() && !strcmp(attached, "/SRC/A.TXT"));
    out(3);
    out(5);
    assert(rewinds == 1 && detaches == 1);
    read_name("SRC/B.TXT");
    read_name("");
    assert(closes == 1);

    // Preserve the supplied prefix even though FatFs sees an absolute path.
    tail(0x80, "/SRC/*.TXT");
    read_name("/SRC/A.TXT");
    read_name("/SRC/B.TXT");
    read_name("");
    tail(0x80, "\\SRC\\*.TXT");
    read_name("/SRC/A.TXT");
    read_name("/SRC/B.TXT");
    read_name("");
    find_directory = "/";
    tail(0x80, "*.TXT");
    read_name("A.TXT");
    read_name("B.TXT");
    read_name("");
    tail(0x80, "/*.TXT");
    read_name("/A.TXT");
    read_name("/B.TXT");
    read_name("");

    out(0x22);
    out(0x00); out(0x02); out(0); out(0);
    tail(0x200, "/OUT/FILE.BIN");
    out(0x10);
    assert(!simh_read() && !strcmp(attached, "/OUT/FILE.BIN"));
    out(0x22);
    out(0xff); out(0xff); out(0xff); out(0);
    out(0x10);
    assert(!simh_read() && !strcmp(attached, "/OUT/FILE.BIN"));
    out(0x22);
    out(0); out(0); out(0); out(1); // upper address byte invalid, low word valid
    out(0x10);
    assert(!simh_read() && !strcmp(attached, "/OUT/FILE.BIN"));
    tail(0x200, "SRC/../BAD.BIN");
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    tail(0x200, "SRC/..");
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    tail(0x200, "SRC\\..\\BAD.BIN");
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    tail(0x200, "SRC/");
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    tail(0x200, "SRC/FILE.BIN");
    ram[0x204] = 0; // Embedded NUL inside the declared tail.
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    tail(0x200, "SRC/.. /BAD.BIN");
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    tail(0x200, "0:BAD.BIN");
    out(0x10);
    assert(simh_read() != 0 && attaches == 4);
    out(0x22);
    out(0xfe); out(0xff); out(0); out(0);
    ram[0xfffe] = 127;
    out(4);
    assert(simh_read() != 0 && attaches == 4);
    out(0x22);
    out(0); // repeated resets recover from a partial address
    for (int i = 0; i < 8; i++)
        out(0x0e);
    tail(0x80, "ROOT.TXT");
    out(4);
    assert(!simh_read() && !strcmp(attached, "/ROOT.TXT"));
    out(0x20); out(0xd0); out(0x07); // 2 MHz
    assert(divider == 10 && clock_restarts == 0);
    simh_run_start();
    out(0x20); out(0xa0); out(0x0f); // 4 MHz
    assert(divider == 5 && clock_restarts == 1);
    out(0x1f);
    assert(simh_read() == 0xa0 && simh_read() == 0x0f);
    out(0x20); out(0); out(0); // maximum speed
    assert(divider == 2 && clock_restarts == 2);
    out(0x20); out(0xd0); // Pause before the final speed parameter
    simh_run_drain();
    out(0x07);
    assert(divider == 10 && clock_restarts == 2);
    simh_run_stop();
    out(0x20); out(0xa0); out(0x0f); // Change speed in the debugger
    assert(divider == 5 && clock_restarts == 2);
    simh_run_start();
    out(0x20); out(0); out(0);
    assert(divider == 2 && clock_restarts == 3);
    out(0x13); out(0x14);
    assert(divider == 2);
    out(0x08); out(4); out(0x10); // clock-set address
    assert(attaches == 5);
    out(0x20); out(1); out(0); // slowest supported divider
    assert(divider == UINT8_MAX);
    out(0x20); out(0xff); out(0xff); // largest request, clamped to maximum speed
    assert(divider == 2);
    simh_end();
    assert(ends == 1 && !simh_read() && divider == 4);
    out(0x22);
    out(0xfd); out(0xff); out(0); out(0);
    tail(0xfffd, "A"); // command tail ends at the last byte of guest memory
    out(4);
    assert(!simh_read() && !strcmp(attached, "/A"));
    simh_end();
    // Release the directory on search errors and allow a fresh listing.
    find_directory = "/SRC";
    tail(0x80, "SRC/*.TXT");
    unsigned old_closes = closes;
    fail_first = true;
    read_name("");
    assert(closes == old_closes + 1);
    fail_first = false;
    fail_next = true;
    read_name("SRC/A.TXT");
    read_name("");
    assert(closes == old_closes + 2);
    fail_next = false;
    read_name("SRC/A.TXT");
    read_name("SRC/B.TXT");
    read_name("");
    assert(closes == old_closes + 3);

    out(0x19);
    millis += 0x10034;
    out(0x1a);
    assert(simh_read() == 0x34);
    millis += 250;
    assert(simh_read() == 0 && simh_read() == 0);
    out(0x07);
    for (uint8_t i = 1; i <= 6; i++)
        assert(simh_read() == i);
    assert(!simh_read());
    out(0x08); out(0); out(2);
    assert(!set_clock_cpm3 && set_clock_addr == 0x200);
    out(0x0a); out(0x34); out(0x12);
    assert(set_clock_cpm3 && set_clock_addr == 0x1234);
    out(0x09);
    for (uint8_t i = 1; i <= 5; i++)
        assert(simh_read() == i);
    mem_type = MEM_512K_RAM;
    out(0x12);
    assert(!simh_read());
    out(0x0d);
    assert(!simh_read() && !simh_read());
    out(0x0b);
    assert(!simh_read());
    unsigned before = prepares;
    out(0x0c); out(4);
    assert(prepares == before && !simh_read() && !watch_flag);
    out(0x06);
    assert(simh_read() == 'S');
    simh_run_start();
    out(0x21); out(2);
    simh_run_drain();
    out(0x40); // Complete an interrupt request issued under PWM.
    simh_run_stop();
    uint8_t vector;
    assert(simh_irq_ack(&vector) && vector == 0x40);
    out(0x21); out(2); out(0x40); // Software clock cannot start interrupts.
    assert(!simh_irq_pending());
    simh_run_start();
    out(0x18); out(0x15); out(0x04); // Consume handler address bytes as parameters.
    assert(!simh_irq_timer_active() && prepares == before);
    out(0x17); out(0x60); out(0xea); // 60-second period.
    out(0x15);
    millis += 1;
    out(0x17); out(10); out(0);
    millis += 9;
    simh_irq_poll(millis);
    assert(!simh_irq_pending());
    out(0x1b);
    millis += 1;
    simh_irq_poll(millis);
    assert(simh_irq_ack(&vector) && vector == 0xff);
    out(0x16);
    assert(!simh_irq_timer_active());
    simh_end();
    return 0;
}
