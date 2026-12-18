/* Keep the firmware's z80_reset(address) and the model's reset distinct. */
#define z80_reset rz80_reset
#include "rz80/z80_alu.c"
#include "rz80/z80_pla.c"
#include "rz80/z80_regfile.c"
#include "rz80/z80_timing.c"
#include "rz80/z80_core.c"
