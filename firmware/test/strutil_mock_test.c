#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "strutil.h"

static unsigned errors;

int printf_P(const char* format, ...)
{
    (void)format;
    errors++;
    return 0;
}

static void check_hex_output(void)
{
    for (unsigned value = 0; value <= 0xff; value++) {
        char expected[5];
        sprintf(expected, "%02X%02x", value, value);
        char output[] = "....!";
        char* p = append_hex_byte(output, value, HEX_UPPER);
        assert(p == output + 2 && output[2] == '.');
        p = append_hex_byte(p, value, HEX_LOWER);
        assert(p == output + 4 && *p == '!');
        assert(!memcmp(output, expected, 4));
    }
}

static void check_parse_uint(void)
{
    uint32_t value = 0xdeadbeefUL;

    assert(parse_hex("0", 0xff, &value) && value == 0);
    assert(parse_hex("  +0xAB ", 0xff, &value) && value == 0xab);
    assert(parse_hex("fffff", 0xfffffUL, &value) && value == 0xfffffUL);
    assert(!parse_hex("", 0xff, &value));
    assert(!parse_hex("   ", 0xff, &value));
    assert(!parse_hex("0x", 0xff, &value));
    assert(!parse_hex("-0", 0xff, &value));
    assert(!parse_hex("-1", 0xff, &value));
    assert(!parse_hex("12g", 0xff, &value));
    assert(!parse_hex("100", 0xff, &value));
    assert(!parse_hex("100000000000000000000", 0xfffffUL, &value));

    assert(parse_dec(" 42 ", 100, &value) && value == 42);
    assert(parse_dec("+0", 10, &value) && value == 0);
    assert(!parse_dec("0x10", 100, &value));
    assert(!parse_dec("101", 100, &value));
    assert(!parse_dec("12a", 100, &value));
    assert(parse_hex("0X0", 0, &value) && value == 0);
    assert(!parse_hex("0x ", 0xff, &value));
    assert(parse_hex("ffffffff", UINT32_MAX, &value) && value == UINT32_MAX);
    assert(!parse_hex("100000000", UINT32_MAX, &value));
    assert(parse_dec("4294967295", UINT32_MAX, &value) && value == UINT32_MAX);
    assert(!parse_dec("4294967296", UINT32_MAX, &value));
    assert(parse_hex_err("7f", 0xff, &value) && value == 0x7f && errors == 0);
    assert(!parse_dec_err("bad", 100, &value) && errors == 1);
    assert(value == 0x7f);
}

static void check_pgm_strings(void)
{
    static const char words[] PROGMEM = "alpha\0beta\0gamma\0";
    assert(strcmp(skip_strings(words, 0), "alpha") == 0);
    assert(strcmp(skip_strings(words, 1), "beta") == 0);
    assert(strcmp(skip_strings(words, 2), "gamma") == 0);

    assert(find_pgm_string("alpha", words, 3) == 0);
    assert(find_pgm_string("BETA", words, 3) == 1);
    assert(find_pgm_string("GaMmA", words, 3) == 2);
    assert(find_pgm_string("delta", words, 3) == -1);
    assert(find_pgm_string("", words, 3) == -1);
    assert(find_pgm_string("gamma", words, 2) == -1);
}

static void check_misc(void)
{
    char buf[16];
    assert(printable_char(0x1f, '.') == '.');
    assert(printable_char(0x20, '.') == ' ');
    assert(printable_char('Z', '.') == 'Z');
    assert(printable_char(0x7e, '.') == '~');
    assert(printable_char(0x7f, '.') == '.');

    assert(filename_with_suffix(buf, sizeof buf, "demo", ".com"));
    assert(strcmp(buf, "demo.com") == 0);
    assert(filename_with_suffix(buf, sizeof buf, "DEMO.COM", ".com"));
    assert(strcmp(buf, "DEMO.COM") == 0);
    assert(!filename_with_suffix(buf, 8, "demo", ".com"));
}

static bool match_unix(char flag, void* ctx)
{
    unsigned* mask = ctx;
    if (flag == 'l') {
        *mask |= 1;
        return true;
    }
    if (flag == 'a') {
        *mask |= 2;
        return true;
    }
    return false;
}

static bool match_dos(const char* spec, void* ctx)
{
    unsigned* mask = ctx;
    if (strcasecmp(spec, "w") == 0) {
        *mask |= 1;
        return true;
    }
    if (strcasecmp(spec, "o-s") == 0) {
        *mask |= 2;
        return true;
    }
    return false;
}

static void check_opt_parsers(void)
{
    unsigned mask = 0;
    char* unix_argv[] = {"ls", "-la", "--", "-x", "-", "FILE.TXT", NULL};
    int argc = parse_unix_opts(6, unix_argv, match_unix, &mask);
    assert(argc == 4 && mask == 3);
    assert(!strcmp(unix_argv[1], "-x") && !strcmp(unix_argv[2], "-") &&
           !strcmp(unix_argv[3], "FILE.TXT") && unix_argv[4] == NULL);

    unsigned before = errors;
    char* bad_argv[] = {"ls", "-lz", NULL};
    assert(parse_unix_opts(2, bad_argv, match_unix, &mask) == -1);
    assert(errors == before + 1);

    mask = 0;
    char* dos_argv[] = {"dir", "/W", "/o-s", "/", "/TESTS", "/TESTS/NEST", "/*.TXT",
                        "/A.TXT", "--", "/w", NULL};
    argc = parse_dos_opts(10, dos_argv, match_dos, &mask);
    assert(argc == 7 && mask == 3);
    assert(!strcmp(dos_argv[1], "/") && !strcmp(dos_argv[2], "/TESTS") &&
           !strcmp(dos_argv[3], "/TESTS/NEST") && !strcmp(dos_argv[4], "/*.TXT") &&
           !strcmp(dos_argv[5], "/A.TXT") && !strcmp(dos_argv[6], "/w") &&
           dos_argv[7] == NULL);

    uint8_t flags = 0xff;
    char* fu_argv[] = {"rm", "-rR", "--", "-f", "A.TXT", NULL};
    argc = parse_flag_opts(5, fu_argv, false, PSTR("rRf"), &flags);
    assert(argc == 3 && flags == 3);
    assert(!strcmp(fu_argv[1], "-f") && !strcmp(fu_argv[2], "A.TXT") && fu_argv[3] == NULL);

    before = errors;
    char* fbad_argv[] = {"rm", "-rz", NULL};
    assert(parse_flag_opts(2, fbad_argv, false, PSTR("rRf"), &flags) == -1);
    assert(errors == before + 1);

    char* fd_argv[] = {"copy", "/S", "/y", "/SUB", "--", "/y", NULL};
    argc = parse_flag_opts(6, fd_argv, true, PSTR("ys"), &flags);
    assert(argc == 3 && flags == 3);
    assert(!strcmp(fd_argv[1], "/SUB") && !strcmp(fd_argv[2], "/y") && fd_argv[3] == NULL);
}

int main(void)
{
    check_hex_output();
    check_parse_uint();
    check_pgm_strings();
    check_misc();
    check_opt_parsers();
    return 0;
}
