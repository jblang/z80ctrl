/* Keyboard adapter for the integration executable. The parent owns terminal modes. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>

#include "avr_uart.h"
#include "console.h"
#include "uart.h"

bool console_active;
bool console_guest;
static bool closing;
static int status;
enum { NO_KEY = -2 };

#ifdef _WIN32
#include <windows.h>

static int read_key(bool wait)
{
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD count, mode;
    if (GetConsoleMode(input, &mode)) {
        INPUT_RECORD event;
        for (;;) {
            if (!wait && WaitForSingleObject(input, 0) == WAIT_TIMEOUT)
                return NO_KEY;
            if (!ReadConsoleInputA(input, &event, 1, &count))
                break;
            if (event.EventType == KEY_EVENT && event.Event.KeyEvent.bKeyDown &&
                event.Event.KeyEvent.uChar.AsciiChar)
                return (unsigned char)event.Event.KeyEvent.uChar.AsciiChar;
        }
    } else {
        if (!wait && GetFileType(input) == FILE_TYPE_PIPE &&
            PeekNamedPipe(input, NULL, 0, NULL, &count, NULL) && !count)
            return NO_KEY;
        unsigned char byte;
        if (ReadFile(input, &byte, 1, &count, NULL))
            return count ? byte : EOF;
        if (GetLastError() == ERROR_BROKEN_PIPE)
            return EOF;
    }
    fprintf(stderr, "Console read failed (%lu)\n", GetLastError());
    status = EXIT_FAILURE;
    return EOF;
}
#else
#include <poll.h>
#include <unistd.h>

static int read_key(bool wait)
{
    struct pollfd input = { STDIN_FILENO, POLLIN, 0 };
    for (;;) {
        int ready = poll(&input, 1, wait ? -1 : 0);
        if (!ready)
            return NO_KEY;
        if (ready > 0) {
            unsigned char byte;
            ssize_t n = read(STDIN_FILENO, &byte, 1);
            if (n >= 0)
                return n ? byte : EOF;
        }
        if (errno != EINTR) {
            perror("Console read");
            status = EXIT_FAILURE;
            return EOF;
        }
    }
}
#endif

void console_receive(void)
{
    int key = read_key(!console_guest);
    if (key == EOF) {
        if (!console_guest)
            console_exit(status);
        /* Let z80_run close guest files before closing the image. */
        closing = true;
        watch_flag = 1;
    } else if (key >= 0)
        host_uart_rx(0, key);
}

void console_stop(void)
{
    if (!console_guest)
        return;
    if (closing)
        console_exit(status);
    if (watch_flag) {
        /* We stop polling as soon as the ISR sees the halt key. Discard
         * guest typeahead through that byte, leaving later keys on the host. */
        while (uart_testrx(0))
            uart_getc(0);
        watch_flag = 0;
        putchar('\n');
    }
    console_guest = false;
}
