/* Route short transfers through each service test's existing guest RAM mock. */
#include "memory.h"

void mem_read16(uint16_t addr, void* buf, uint16_t len)
{
    if (len)
        mem_read(addr, buf, len);
}

void mem_write16(uint16_t addr, const void* buf, uint16_t len)
{
    if (len)
        mem_write(addr, buf, len);
}
