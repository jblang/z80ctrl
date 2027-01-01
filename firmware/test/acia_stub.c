#include "simh/acia.h"

/* Storage-only fixtures have no ACIA file attachments. */
bool acia_conflict(const FIL* file, bool writing)
{
    (void)file;
    (void)writing;
    return false;
}

FRESULT acia_sync(void)
{
    return FR_OK;
}

void acia_drop_files(void)
{
}
