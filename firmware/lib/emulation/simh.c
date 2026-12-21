/**
 * @file
 * @ingroup guest
 * @brief SIMH003 file transfers using ACIA1 and the SD card root.
 */
#include "simh.h"

#if FEAT_SIMH
#include "acia.h"
#include "ffwrap.h"
#include "harvard.h"
#include "io.h"
#include "memory.h"

enum {
    CMD_REWIND = 0x03, CMD_ATTACH_READ, CMD_DETACH_READ, CMD_VERSION,
    CMD_SET_ZSDOS_CLOCK = 0x08, CMD_SET_CPM3_CLOCK = 0x0a, CMD_SET_BANK = 0x0c,
    CMD_RESET = 0x0e, CMD_ATTACH_WRITE = 0x10, CMD_DETACH_WRITE, CMD_BANK_COUNT,
    CMD_SET_INT_INTERVAL = 0x17, CMD_SET_INT_HANDLER,
    CMD_SEPARATOR = 0x1c, CMD_FIND, CMD_URL, CMD_GET_SPEED, CMD_SET_SPEED,
    CMD_REQUEST_INT, CMD_SET_TAIL
};

static uint8_t command, position, result, parameters;
static uint16_t tail = 0x80;
static uint16_t argument; // Also holds the current CPU speed reply.
static uint8_t saved_divider;
static bool hardware_clock;
static DIR search;
static FILINFO match;
/* FatFs retains a pointer to the search pattern. Attach commands must
 * use a different buffer, including when READ changes its command tail. */
static char pattern[128];
static uint8_t prefix_length; // Zero means no active search.
static uint8_t name_position;
static const char version[] PROGMEM = "SIMH003";

/** Normalize a bounded command-tail path and return its last component.
 * Keep offset zero available for the root slash of relative paths. */
static char* read_path(char* path)
{
    uint8_t length;
    if (mem_type == MEM_NONE)
        return NULL;
    mem_read16(tail, &length, 1);
    length &= 0x7f;
    if (length < 2 || tail > UINT16_MAX - length)
        return NULL;
    mem_read16(tail + 2, path + 1, length - 1);
    path[length] = '\0';
    path[0] = '/';
    char* component = path + 1;
    char* end = path + length;
    for (char* p = component; ; p++) {
        uint8_t c = *p;
        if (c == '\\')
            *p = c = '/';
        if (c == '/' || p == end) {
            // Reject parent components before FatFs sees the path.
            if (p - component == 2 && component[0] == '.' && component[1] == '.')
                return NULL;
            if (p == end)
                return p == component ? NULL : component;
            component = p + 1;
        } else if (c <= ' ' || c == ':') {
            return NULL;
        }
    }
}

// Keep the original name at offset one for wildcard replies.
static inline char* absolute_path(char* path)
{
    return path + (path[1] == '/');
}

static void end_search(void)
{
    if (prefix_length)
        f_closedir(&search);
    prefix_length = 0;
}

static void start_search(void)
{
    char* name = read_path(pattern);
    if (!name)
        return;
    prefix_length = name - pattern;
    char* root = absolute_path(pattern);
    char* slash = name - 1;
    *slash = '\0';
    if (f_findfirst(&search, &match, slash == root ? "/" : root, name) != FR_OK)
        end_search();
    *slash = '/';
    name_position = 1;
}

static uint8_t search_byte(void)
{
    if (!prefix_length || !match.fname[0]) {
        end_search();
        command = 0;
        return 0;
    }
    if (name_position < prefix_length)
        return pattern[name_position++];
    uint8_t data = match.fname[name_position++ - prefix_length];
    if (!data) {
        name_position = 1;
        if (f_findnext(&search, &match) != FR_OK)
            match.fname[0] = '\0';
    }
    return data;
}

static void attach_file(void)
{
    char path[128];
    if (read_path(path))
        result = !acia_simh_attach(command == CMD_ATTACH_READ ? ACIA_INPUT : ACIA_OUTPUT,
                                    absolute_path(path));
}

static uint16_t clock_khz(void)
{
    return (uint16_t)(F_CPU / 1000UL) / get_clkdiv();
}

static void set_speed(void)
{
    uint16_t requested = argument;
    /* At the supported 20 MHz AVR clock, the rounded numerator fits in
     * 16 bits even for the largest guest request. */
    uint16_t divider = requested ? ((uint16_t)(F_CPU / 1000UL) + requested / 2u) / requested : 2;
    if (divider < 2)
        divider = 2;
    if (divider > UINT8_MAX)
        divider = UINT8_MAX;
    if (!saved_divider)
        saved_divider = get_clkdiv();
    set_clkdiv((uint8_t)divider);
    if (hardware_clock)
        clk_run();
}

void simh_run_start(void)
{
    hardware_clock = true;
}

static void reset_parser(void)
{
    end_search();
    command = position = result = parameters = 0;
    tail = 0x80;
}

void simh_end(void)
{
    reset_parser();
    acia_simh_end();
    if (saved_divider) {
        set_clkdiv(saved_divider);
        saved_divider = 0;
    }
    hardware_clock = false;
}

uint8_t simh_read(void)
{
    uint8_t data = 0;
    switch (command) {
    case CMD_VERSION:
        data = pgm_read_byte(version + position++);
        if (data)
            return data;
        break;
    case CMD_ATTACH_READ:
    case CMD_ATTACH_WRITE:
        data = result;
        break;
    case CMD_SEPARATOR:
        data = '/';
        break;
    case CMD_FIND:
        return search_byte();
    case CMD_GET_SPEED:
        if (position++ == 0)
            return (uint8_t)argument;
        data = argument >> 8;
        break;
    }
    command = parameters = 0;
    return data;
}

static void receive_parameter(uint8_t data)
{
    // Two little-endian bytes shift out the previous word. The upper
    // two bytes of a relocated command-tail address must be zero.
    if (command == CMD_SET_TAIL && parameters <= 2) {
        if (data)
            argument = UINT16_MAX;
    } else {
        argument = (argument >> 8) | ((uint16_t)data << 8);
    }
    if (--parameters)
        return;
    if (command == CMD_SET_TAIL && argument != UINT16_MAX)
        tail = argument;
    else if (command == CMD_SET_SPEED)
        iorq_schedule_dma(set_speed);
    command = 0;
}

void simh_write(uint8_t data)
{
    if (parameters) {
        receive_parameter(data);
        return;
    }
    if (command == CMD_URL && data != CMD_RESET) {
        if (!data)
            command = 0;
        return; // URL fetching is unavailable. Consume the string.
    }
    command = data;
    position = 0;
    switch (data) {
    case CMD_RESET:
        reset_parser();
        break;
    case CMD_REWIND:
        acia_simh_rewind();
        break;
    case CMD_ATTACH_READ:
        acia_simh_prepare_read();
        /* fall through */
    case CMD_ATTACH_WRITE:
        result = 1;
        iorq_schedule_dma(attach_file);
        break;
    case CMD_DETACH_READ:
    case CMD_DETACH_WRITE:
        acia_simh_detach(data == CMD_DETACH_READ ? ACIA_INPUT : ACIA_OUTPUT);
        break;
    case CMD_FIND:
        if (!prefix_length)
            iorq_schedule_dma(start_search);
        break;
    case CMD_GET_SPEED:
        argument = clock_khz();
        break;
    case CMD_SET_TAIL:
        parameters = 4;
        break;
    case CMD_SET_BANK: // Unsupported bank selection.
        parameters = 1;
        break;
    case CMD_SET_ZSDOS_CLOCK:
    case CMD_SET_CPM3_CLOCK:
    case CMD_SET_INT_INTERVAL:
    case CMD_SET_INT_HANDLER:
    case CMD_REQUEST_INT:
    case CMD_SET_SPEED:
        parameters = 2;
        break;
    default:
        /* Reply-only and unsupported commands need no write-side work. */
        break;
    }
}
#endif
