#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define FAT_IMAGE_STREAMS
#include "../fat_image.h"
#include "simh/acia.h"
#include "avr_uart.h"
#include "board.h"
#include "console.h"
#include "bdos/bdos.h"
#include "simh/image.h"
#include "fat/fat.h"
#include "io.h"
#include "memory.h"
#include "control.h"
#include "uart.h"
#include "z80ctrl.h"
#include "z80.h"

#ifdef _WIN32
#include <fcntl.h>
#include <share.h>
/* The firmware's io.h shadows the CRT header that declares _setmode. */
_CRTIMP int __cdecl _setmode(int fd, int mode);
#else
#include <sys/file.h>
#endif

/* Each FatFs mount has its own cache. Hold the lock through fclose(),
 * including the final writes on quit or EOF. */
static FILE* open_image(const char* path)
{
#ifdef _WIN32
    FILE* file = _fsopen(path, "r+b", _SH_DENYWR);
#else
    FILE* file = fopen(path, "r+b");
    if (file && flock(fileno(file), LOCK_EX | LOCK_NB) != 0) {
        fprintf(stderr, "Cannot lock FAT image %s: %s\n", path, strerror(errno));
        fclose(file);
        return NULL;
    }
#endif
    if (!file)
        fprintf(stderr, "Cannot open FAT image %s: %s\n", path, strerror(errno));
    return file;
}

static int close_image(void)
{
    bool failed = false;
    for (uint8_t unit = 0; unit < ACIA_COUNT; unit++) {
        if (!acia_attach(unit, ACIA_OUTPUT, ACIA_UNATTACHED, NULL))
            failed = true;
        if (!acia_attach(unit, ACIA_INPUT, ACIA_UNATTACHED, NULL))
            failed = true;
    }
    if (FEAT_CPM_FAT && bdos_close_all(true) != FR_OK)
        failed = true;
    if (fat_close_all() != FR_OK)
        failed = true;
    /* Report any guest file close failures above, then end the suspended
     * session to release the RomWBW mount lock before unmounting the images. */
    z80_end_session();
    for (uint8_t unit = 0; unit < SIMH_IMAGE_COUNT; unit++)
        if (simh_image_get(unit)->mounted && simh_image_unmount(unit) != FR_OK)
            failed = true;
    if (f_mount(NULL, "", 0) != FR_OK)
        failed = true;
    if (fclose(image) != 0)
        failed = true;
    if (failed)
        fprintf(stderr, "Failed to close the FAT image\n");
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}

void cli_quit(int argc, char* argv[])
{
    (void)argc;
    (void)argv;
    exit(close_image());
}

void console_exit(int status)
{
    putchar('\n');
    if (close_image() != EXIT_SUCCESS)
        status = EXIT_FAILURE;
    exit(status);
}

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
    if (aux || !strcmp(scenario, "acia"))
        command("attach 1 rw uart1");
    if (!strcmp(scenario, "acia")) {
        command("attach 2 w OUTPUT.TXT");
        command("attach 3 rw uart1");
    } else if (!strcmp(scenario, "sparse")) {
        command("attach 1 rw none");
        command("attach 3 rw uart1");
    } else if (!strcmp(scenario, "ls"))
        command("ls");
    else if (!strcmp(scenario, "pending")) {
        /* An earlier halt can leave both the latch and a queued RX byte. */
        host_uart_rx(0, watch_key);
        assert(watch_flag);
    } else if (!strcmp(scenario, "banks"))
        assert(io_out(MEM_BANK_BASE, initial_banks));
    else if (!strcmp(scenario, "cpm22"))
        boot((const char*[]){"1.0\r", NULL}, delay, false);
    else if (!strcmp(scenario, "cpm3"))
        boot((const char*[]){"1.3\r", NULL}, delay, false);
    else if (!strcmp(scenario, "mounts")) {
        command("mount A: /FLOPPY.DSK");
        command("mount I: /ALTAIR.DSK");
        boot(NULL, delay, false);
        assert(simh_image_get(0)->mounted && simh_image_get(0)->format == SIMH_IMAGE_ALTAIRZ80);
        assert(simh_image_get(7)->mounted && simh_image_get(7)->format == SIMH_IMAGE_HDSK);
        assert(simh_image_get(8)->mounted && simh_image_get(8)->hdsk_simh);
        command("mount");
        command("unmount A:");
        command("mount A: /ROMWBW/HD0.IMG");
        command("mount B: /ROMWBW/HD0.IMG");
        assert(simh_image_get(0)->mounted && simh_image_get(0)->format == SIMH_IMAGE_ALTAIRZ80);
        assert(!simh_image_get(1)->mounted);
        command("mount");

        /* Continue from the existing boot prompt and ask for help. */
        board_boot(NULL, delay, false);
        host_uart_rx(0, 'H');
        host_uart_rx(0, '\r');
        command("run");
        if (!board_sent_halt() || !watch_flag)
            board_failure("unexpected return while resuming RomWBW");
        assert(uart_testrx(0) && uart_getc(0) == watch_key);

        command("reset");
        command("unmount A:");
        command("mount A: /ROMWBW/HD0.IMG");
        assert(simh_image_get(0)->mounted && simh_image_get(0)->format == SIMH_IMAGE_HDSK);
        command("mount");
        return;
    } else if (!strcmp(scenario, "debug-halt")) {
        boot(NULL, delay, false);
        assert(simh_image_get(0)->mounted);
        board_halt_next_fetch();
        command("debug");
        command("unmount 0");
        assert(!simh_image_get(0)->mounted);
        return;
    } else if (!strcmp(scenario, "clock")) {
        const char* commands[] = {
            "1.0\r", "TIMER\r", "CPUSPD H\r", "DIR\r",
            "TIMER\r", "TIMER /Z\r", "TIMER\r", NULL,
        };
        boot(commands, delay, false);
        return;
    } else if (!strcmp(scenario, "zsdos-clock")) {
        board_clock_run();
        boot((const char*[]){"1.1\r", "LDDS\r", NULL}, delay, false);
        return;
    } else if (!strncmp(scenario, "bad-count-", 10) || !strncmp(scenario, "bad-revision-", 13) ||
               !strncmp(scenario, "bad-setting-", 12)) {
        bool cpm3 = scenario[strlen(scenario) - 1] == '3';
        bool revision = !strncmp(scenario, "bad-revision-", 13);
        if (!strncmp(scenario, "bad-setting-", 12))
            board_bad_setting(28, true);
        else
            board_bad_probe(revision, true);
        command("share C /SHARE");
        boot((const char*[]){cpm3 ? "1.3\r" : "1.0\r",
                             cpm3 ? "NDOS3\r" : "CPNETLDR\r", NULL}, delay, false);
        board_check_probe();
        return;
    } else if (!strcmp(scenario, "share22") || !strcmp(scenario, "share3")) {
        bool cpm3 = !strcmp(scenario, "share3");
        const char* commands[] = {
            cpm3 ? "1.3\r" : "1.0\r", cpm3 ? "NDOS3\r" : "CPNETLDR\r",
            "NETWORK K:=C:[0]\r", "TYPE K:HELLO.TXT\r", NULL,
        };
        command("share C /SHARE");
        boot(commands, delay, false);
        return;
    } else if (!strcmp(scenario, "iowait-00-3f")) {
        const char* commands[] = {
            "1.0\r", "CPNETLDR\r", "NETWORK K:=C:[0]\r",
            "TYPE K:HELLO.TXT\r", "TIMER\r", NULL,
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
    bool interactive = argc == 3 && !strcmp(argv[2], "interactive");
    assert(interactive || argc >= 4);
#ifdef _WIN32
    if (!interactive)
        assert(_setmode(_fileno(stdout), _O_BINARY) != -1);
#endif
    setvbuf(stdout, NULL, interactive ? _IONBF : _IOLBF, 0);
    board_init();
    if (!interactive &&
        ((!strcmp(argv[2], "iowait-00-3f")) ||
         (!strcmp(argv[2], "romwbw") && !strcmp(argv[3], "iowait-00-3f"))))
        board_set_iowait(IOWAIT_00_3F);
    image = open_image(argv[1]);
    if (!image)
        return EXIT_FAILURE;
    if (f_mount(&fs, "", 1) != FR_OK) {
        fprintf(stderr, "Cannot mount FAT image %s\n", argv[1]);
        fclose(image);
        return EXIT_FAILURE;
    }
    iorq_init();
    mem_detect();
    if (interactive) {
        host_uart_init();
        console_active = true;
        fputs(z80ctrl_banner, stdout);
        cli_start();
    } else if (!strcmp(argv[2], "monitor")) {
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
            if (!strcmp(argv[2], "nmi"))
                board_pulse(NMI);
            if (!strcmp(argv[2], "reset"))
                board_pulse(RESET);
            if (!strncmp(argv[2], "pause-before-", 13))
                board_pause_io(strtoul(argv[2] + 13, NULL, 10), false);
            if (!strncmp(argv[2], "pause-after-", 12))
                board_pause_io(strtoul(argv[2] + 12, NULL, 10), true);
            bool zsdos_debug = !strcmp(argv[2], "zsdos-debug");
            if (zsdos_debug)
                board_pause_io(1, false);
            bool bad_probe = !strcmp(argv[2], "bad-count") || !strcmp(argv[2], "bad-revision");
            bool bad_setting = !strncmp(argv[2], "bad-setting-", 12);
            if (bad_probe)
                board_bad_probe(!strcmp(argv[2], "bad-revision"), false);
            if (bad_setting)
                board_bad_setting(strtoul(argv[2] + 12, NULL, 10), false);
            if (!strncmp(argv[2], "banks-", 6))
                board_expect_banks(strtoul(argv[2] + 6, NULL, 16));
            bool benchmark = !strcmp(argv[2], "bench") || !strcmp(argv[2], "bench-bad");
            if (benchmark)
                board_benchmark(!strcmp(argv[2], "bench-bad"));
            run_guest(argc - 3, argv + 3);
            if (!strncmp(argv[2], "pause-", 6) || zsdos_debug)
                board_check_pause();
            if (zsdos_debug)
                assert(!bdos_control_standalone());
            if (bad_probe || bad_setting)
                board_check_probe();
            if (benchmark)
                board_benchmark_report();
            assert(board_spi_transfers() == (!strcmp(argv[2], "spi") ? 2 : 0));
        }
    }
    return close_image();
}
