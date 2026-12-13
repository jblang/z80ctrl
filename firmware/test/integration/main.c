#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "../fat_image.h"
#include "avr_uart.h"
#include "board.h"
#include "diskimg.h"
#include "io.h"
#include "control.h"
#include "uart.h"
#include "z80ctrl.h"

#ifdef _WIN32
#include <fcntl.h>
/* The firmware's io.h shadows the CRT header that declares _setmode. */
_CRTIMP int __cdecl _setmode(int fd, int mode);
#endif

const char z80ctrl_banner[] = "integration";
const char z80ctrl_copyright[] = "";

static void command(const char* line)
{
    char buffer[MAXBUF];
    assert(strlen(line) < sizeof buffer);
    strcpy(buffer, line);
    cli_dispatch(buffer);
}

int printf_P(const char* format, ...)
{
    /* AVR %S refers to a program-memory string. */
    char host[256];
    assert(strlen(format) < sizeof host);
    strcpy(host, format);
    for (char* p = host; (p = strstr(p, "%S")); p += 2)
        p[1] = 's';
    va_list args;
    va_start(args, format);
    int written = vprintf(host, args);
    va_end(args);
    return written;
}

static void boot(const char* const* responses, unsigned delay, bool aux)
{
    board_boot(responses, delay, aux);
    command("romwbw");
    if (!board_sent_halt() || !watch_flag)
        board_failure("unexpected monitor return");
    /* The real monitor consumes the queued halt key before the next command. */
    assert(uart_testrx(0) && uart_getc(0) == watch_key);
}

static void replay(const char* scenario, unsigned delay, uint8_t initial_banks)
{
    fprintf(stderr, "scenario=%s prompt delay=%u cycles\n", scenario, delay);
    bool aux = !strcmp(scenario, "aux");
    if (!strcmp(scenario, "acia")) {
        command("attach 2 w OUTPUT.TXT");
        command("attach 3 rw uart1");
    } else if (!strcmp(scenario, "sparse")) {
        command("assign 20 acia1");
        command("attach 3 rw uart1");
    } else if (!strcmp(scenario, "ls"))
        command("ls");
    else if (!strcmp(scenario, "pending")) {
        /* An earlier halt can leave both the latch and a queued RX byte. */
        host_uart_rx(0, watch_key);
        assert(watch_flag);
    } else if (!strcmp(scenario, "banks"))
        assert(io_out(BANK_PORT, initial_banks));
    else if (!strcmp(scenario, "cpm22"))
        boot((const char*[]){"1.0\r", NULL}, delay, false);
    else if (!strcmp(scenario, "cpm3"))
        boot((const char*[]){"1.3\r", NULL}, delay, false);
    else if (!strcmp(scenario, "share22") || !strcmp(scenario, "share3")) {
        bool cpm3 = !strcmp(scenario, "share3");
        const char* commands[] = {
            cpm3 ? "1.3\r" : "1.0\r", cpm3 ? "NDOS3\r" : "CPNETLDR\r",
            "NETWORK K:=C:[0]\r", "TYPE K:HELLO.TXT\r", NULL,
        };
        command("share C /SHARE");
        boot(commands, delay, false);
        return;
    } else
        assert(!strcmp(scenario, "bare") || aux);
    boot(NULL, delay, aux);
}

static void run_guest(int argc, char** argv)
{
    command("cd /TESTS");
    command("share A /_CPNTST");
    command("share B /_BDOSTST");
    for (int i = 0; i < argc; ++i)
        command(argv[i]);
    if (watch_flag)
        board_failure("unexpected halt key");
    assert(get_clkdiv() == 2 && uart_get_baud(1) == 115200);
}

int main(int argc, char** argv)
{
    assert(argc >= 4);
#ifdef _WIN32
    assert(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
    setvbuf(stdout, NULL, _IOLBF, 0);
    iox_init();
    MREQ_HI;
    image = fopen(argv[1], "r+b");
    assert(image && f_mount(&fs, "", 1) == FR_OK);
    iorq_init();
    if (!strcmp(argv[2], "monitor")) {
        for (int i = 3; i < argc; ++i) {
            printf("> %s\n", argv[i]);
            command(argv[i]);
        }
    } else {
        host_uart_init();
        if (!strcmp(argv[2], "romwbw")) {
            assert(argc == 6);
            command("base 0");
            command("break reset off");
            if (!strcmp(argv[3], "aux")) {
                /* Replay the original UART1 injection with the captured key. */
                command("break key ^Y");
                assert(watch_key == 0x19);
            } else {
                assert(watch_key == 0x1d);
            }
            if (strcmp(argv[3], "bare"))
                command("watch halt on");
            replay(argv[3], strtoul(argv[4], NULL, 10), strtoul(argv[5], NULL, 10));
        } else {
            run_guest(argc - 3, argv + 3);
            assert(board_spi_transfers() == (!strcmp(argv[2], "spi") ? 2 : 0));
        }
    }
    for (uint8_t unit = 0; unit < DISKIMG_NUM_DRIVES; unit++)
        if (diskimg_get(unit)->mounted)
            assert(diskimg_unmount(unit) == FR_OK);
    assert(f_mount(NULL, "", 0) == FR_OK && fclose(image) == 0);
}
