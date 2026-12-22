/** @file
 * @ingroup guest
 * @brief SIMH clock snapshots and deferred RTC writes from guest memory.
 */
#include "internal.h"

#if FEAT_SIMH_PSEUDO
#include <stdio.h>
#include <string.h>
#include "calendar.h"
#include "harvard.h"
#include "memory.h"

bool clock_get(bool cpm3, uint8_t* out)
{
    if (cpm3)
        return calendar_get_cpm3(out);
    zsdos_clock_t record;
    if (!calendar_get_zsdos(&record))
        return false;
    memcpy(out, &record, sizeof record);
    return true;
}

void clock_set(bool cpm3, uint16_t addr)
{
    union {
        zsdos_clock_t zsdos;
        uint8_t cpm3[5];
    } record;
    uint8_t length = cpm3 ? sizeof record.cpm3 : sizeof record.zsdos;
    if (mem_type == MEM_NONE || addr > UINT16_MAX - (length - 1))
        return;
    mem_read16(addr, &record, length);
    bool valid = cpm3 ? calendar_set_cpm3(record.cpm3) : calendar_set_zsdos(&record.zsdos);
    if (!valid)
        puts_P(PSTR("SIMH: invalid or unavailable clock"));
}
#endif
