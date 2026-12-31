/** @file
 * @ingroup guest
 * @brief SIMH clock snapshots and deferred RTC writes from guest memory.
 */
#include "internal.h"

#if FEAT_SIMH_PSEUDO
#include <stdio.h>
#include "calendar.h"
#include "harvard.h"
#include "memory.h"

bool clock_get(bool cpm3, uint8_t* out)
{
    return cpm3 ? calendar_get_cpm3(out) : calendar_get_zsdos(out);
}

void clock_set(bool cpm3, uint16_t addr)
{
    uint8_t record[6];
    uint8_t length = cpm3 ? 5 : 6;
    if (mem_type == MEM_NONE || addr > UINT16_MAX - (length - 1))
        return;
    mem_read16(addr, record, length);
    bool valid = cpm3 ? calendar_set_cpm3(record) : calendar_set_zsdos(record);
    if (!valid)
        puts_P(PSTR("SIMH: invalid or unavailable clock"));
}
#endif
