#include <assert.h>
#include <string.h>

#include "dma.h"
#include "io.h"

static uint8_t guest[0x10000];
void (*dma_function)(void);
uint8_t dma_pending;
volatile uint8_t SREG;

static uint8_t last_fat_cmd;
static unsigned bdos_calls;

void fat_execute(uint16_t addr, uint8_t cmd) { assert(addr == dma_mailbox_address()); last_fat_cmd = cmd; }
void bdos_execute(uint16_t addr) { assert(addr == dma_mailbox_address()); ++bdos_calls; }

void mem_read(uint32_t addr, void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    memcpy(buf, guest + addr, len);
}

void mem_write(uint32_t addr, const void* buf, uint32_t len)
{
    assert(addr + len <= sizeof guest);
    memcpy(guest + addr, buf, len);
}

void mem_write_P(uint32_t addr, const void* buf, uint32_t len) { mem_write(addr, buf, len); }

static void exec_dma_raw(uint8_t cmd, void* mb, size_t sz)
{
    mem_write(dma_mailbox_address(), mb, (uint32_t)sz);
    dma_command(cmd);
    assert(dma_function != NULL && DMA_PENDING_GET());
    dma_function();
    dma_function = NULL;
    DMA_PENDING_CLEAR();
    mem_read(dma_mailbox_address(), mb, (uint32_t)sz);
}

static void test_args_and_routing(void)
{
    /* PRG args */
    memset(guest, 0xaa, sizeof guest);
    dma_clear_prg_args();
    dma_args_mailbox_t amb = { .bufaddr = 0x2000, .maxlen = 0 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_OK && amb.argc == 0 && amb.total_len == 0);

    char* argv[] = { "copy.prg", "/src/a.bin", "/dst/b.bin" };
    dma_set_prg_args(3, argv);
    amb = (dma_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 10 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE && amb.argc == 3 && amb.total_len == 31 && guest[0x2000] == 0xaa);

    amb = (dma_args_mailbox_t){ .bufaddr = 0xFFF0, .maxlen = 64 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE);

    /* The shared mailbox reserves all 12 bytes even for an 8-byte request. */
    amb = (dma_args_mailbox_t){ .bufaddr = DMA_MAILBOX_ADDR - 30, .maxlen = 31 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE && amb.argc == 3 && amb.total_len == 31);
    assert(guest[DMA_MAILBOX_ADDR - 30] == 0xaa && guest[DMA_MAILBOX_ADDR - 1] == 0xaa);
    amb.bufaddr = DMA_MAILBOX_ADDR + 11;
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_RANGE && guest[DMA_MAILBOX_ADDR + 11] == 0xaa);

    /* Only the bytes actually copied need to fit on either side. */
    const uint16_t destinations[] = { DMA_MAILBOX_ADDR - 31, DMA_MAILBOX_ADDR + 12, 0xffe1 };
    for (unsigned i = 0; i < sizeof destinations / sizeof destinations[0]; i++) {
        amb = (dma_args_mailbox_t){ .bufaddr = destinations[i], .maxlen = 64 };
        exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
        assert(amb.status == DMA_ST_OK && amb.total_len == 31);
        assert(!memcmp(guest + destinations[i], "copy.prg\0/src/a.bin\0/dst/b.bin", 31));
    }

    amb = (dma_args_mailbox_t){ .bufaddr = 0x2000, .maxlen = 31 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &amb, sizeof amb);
    assert(amb.status == DMA_ST_OK && memcmp(guest + 0x2000, "copy.prg\0/src/a.bin\0/dst/b.bin\0", 31) == 0);
    assert(guest[0x2000 + 31] == 0xaa);
    dma_clear_prg_args();

    uint8_t reply[DMA_MAILBOX_SIZE] = {0};
    /* FAT and operating system service routing */
    exec_dma_raw(FAT_CMD_OPEN, reply, sizeof reply);
    assert(last_fat_cmd == FAT_CMD_OPEN);
    exec_dma_raw(FAT_CMD_GETFREE, reply, sizeof reply);
    assert(last_fat_cmd == FAT_CMD_GETFREE);

    assert(dma_probe() == DMA_MAGIC);
    const uint8_t bdos_ops[] = { BDOS_PROBE, F_DELETE };
    for (unsigned i = 0; i < sizeof bdos_ops; ++i) {
        bdos_mailbox_t mb;
        memset(&mb, 0xa5, sizeof mb);
        mb.func = bdos_ops[i];
        bdos_mailbox_t expected_mb = mb;
        if (!FEAT_CPM_FAT) {
            expected_mb.ret = 0xff;
            expected_mb.count = 0;
        }
        exec_dma_raw(DMA_CMD_BDOS, &mb, sizeof mb);
        assert(!memcmp(&mb, &expected_mb, sizeof mb));
    }
    assert(bdos_calls == (FEAT_CPM_FAT ? 2 : 0));

    /* Every retired or unknown opcode is ignored without acquiring the bus. */
    for (unsigned cmd = 0; cmd <= UINT8_MAX; cmd++) {
        if (cmd == DMA_CMD_SET_MB || cmd == DMA_CMD_BDOS || cmd == DMA_CMD_SYS_GET_ARGS ||
            (cmd >= FAT_CMD_OPEN && cmd <= FAT_CMD_GETFREE))
            continue;
        dma_command((uint8_t)cmd);
        assert(!DMA_PENDING_GET() && !dma_function);
    }
}

/* A port scan must never start a request or change the selection in progress. */
static void select_mailbox(uint16_t addr, uint16_t expected)
{
    uint16_t old = dma_mailbox_address();
    dma_command(DMA_CMD_SET_MB);
    assert(!dma_function && !DMA_PENDING_GET() && dma_probe() == DMA_MAGIC);
    dma_command((uint8_t)addr);
    assert(!dma_function && !DMA_PENDING_GET() && dma_probe() == DMA_MAGIC && dma_mailbox_address() == old);
    dma_command(addr >> 8);
    assert(!dma_function && !DMA_PENDING_GET() && dma_probe() == DMA_MAGIC && dma_mailbox_address() == expected);
}

static void test_mailbox_move(void)
{
    memset(guest, 0, sizeof guest);
    assert(dma_mailbox_address() == DMA_MAILBOX_ADDR);
    select_mailbox(0x1a1a, 0x1a1a);
    select_mailbox(0xfff5, 0x1a1a);
    select_mailbox(0xffff, 0x1a1a);

    guest[DMA_MAILBOX_ADDR] = 0xaa;
    dma_args_mailbox_t args = { .status = 0xff };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK && guest[DMA_MAILBOX_ADDR] == 0xaa);
    fat_mailbox_t fat = { 0 };
    exec_dma_raw(FAT_CMD_GETFREE, &fat, sizeof fat);
    assert(last_fat_cmd == FAT_CMD_GETFREE);
    bdos_calls = 0;
    bdos_mailbox_t bdos = { .func = BDOS_PROBE };
    exec_dma_raw(DMA_CMD_BDOS, &bdos, sizeof bdos);
    assert(FEAT_CPM_FAT ? bdos_calls == 1 : bdos.ret == 0xff);

    dma_command(DMA_CMD_SET_MB);
    dma_command(0xf4);
    assert(dma_mailbox_address() == 0x1a1a && dma_probe() == DMA_MAGIC);
    dma_command(0xff);
    assert(!dma_function && !DMA_PENDING_GET() && dma_mailbox_address() == 0xfff4);

    select_mailbox(0, 0);
    char* argv[] = { "a" };
    dma_set_prg_args(1, argv);
    args = (dma_args_mailbox_t){ .maxlen = 2, .bufaddr = 11 };
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_RANGE);
    args.bufaddr = 12;
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK && !memcmp(guest + 12, "a", 2));
    dma_clear_prg_args();

    dma_command(DMA_CMD_SET_MB);
    dma_command(0x34);
    dma_mailbox_reset();
    assert(dma_mailbox_address() == DMA_MAILBOX_ADDR);
    exec_dma_raw(DMA_CMD_SYS_GET_ARGS, &args, sizeof args);
    assert(args.status == DMA_ST_OK);
}

int main(void)
{
    test_args_and_routing();
    test_mailbox_move();
    return 0;
}
