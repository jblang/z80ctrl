/* Shared DMA fixture for exported drives. Addresses are in emulated guest RAM. */
#include "bdos.h"
#include "dma.h"
#include "memory.h"

enum { EXPORT_FCB = 0x1000, EXPORT_DMA = 0x2000 };

const char* bdos_path(uint8_t index) { (void)index; return NULL; }

static bdos_mailbox_t export_call(uint8_t func, uint8_t user, uint16_t operand, uint8_t ro)
{
    bdos_mailbox_t mb = {
        .func = func, .usernum = user, .de = operand, .dma = EXPORT_DMA, .rodsk = ro,
    };
    mem_write(DMA_MAILBOX_ADDR, &mb, sizeof mb);
    bdos_execute(DMA_MAILBOX_ADDR);
    mem_read(DMA_MAILBOX_ADDR, &mb, sizeof mb);
    return mb;
}

static uint16_t export_file(uint8_t func, uint8_t user, fcb_t* file)
{
    mem_write(EXPORT_FCB, file, sizeof *file);
    uint16_t result = export_call(func, user, EXPORT_FCB, 0).ret;
    mem_read(EXPORT_FCB, file, sizeof *file);
    return result;
}
