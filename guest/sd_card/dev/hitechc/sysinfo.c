/* Display z80ctrl control-interface capabilities using LIBZ8C.LIB */
#include <stdio.h>
#include "z80ctrl.h"

main()
{
    z8c_sysinfo_t info;
    z8c_rtc_t rtc;
    char cwd[64];
    uint8_t len;
    uint32_t free_kib;
    uint16_t spc;

    if (!z8c_probe(&info)) {
        printf("z80ctrl control interface not detected.\n");
        return 0;
    }

    printf("z80ctrl rev %u, features=0x%04x\n",
           (unsigned)info.rev, (unsigned)info.features);
    printf("Speed: %u kHz\n", (unsigned)z8c_get_speed());
    printf("Uptime: %lu ms\n", (unsigned long)z8c_uptime_ms());

    if ((info.features & Z8C_FEAT_RTC) && z8c_rtc_get(&rtc) == Z8C_FR_OK) {
        printf("RTC: 20%02x-%02x-%02x %02x:%02x:%02x\n",
               (unsigned)rtc.year, (unsigned)rtc.month, (unsigned)rtc.day,
               (unsigned)rtc.hour, (unsigned)rtc.min, (unsigned)rtc.sec);
    }

    if (info.features & Z8C_FEAT_NATIVE_FAT) {
        if (z8c_fgetcwd(cwd, sizeof(cwd), &len) == Z8C_FR_OK)
            printf("CWD: %s\n", cwd);
        if (z8c_fgetfree(&free_kib, &spc) == Z8C_FR_OK)
            printf("Free: %lu KiB (%u sectors/cluster)\n",
                   (unsigned long)free_kib, (unsigned)spc);
    }
    return 0;
}
