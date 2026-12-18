/* RomWBW's CP/NET batch build expects python3.exe. Run the PlatformIO
 * interpreter without requiring a Python alias on the Windows PATH. */
#include <process.h>
#include <stdlib.h>

int main(int argc, char** argv)
{
    const char* python = getenv("Z80CTRL_PYTHON");
    if (!python || argc < 2)
        return 1;
    /* The CP/NET script passes only relative filenames without spaces. */
    argv[0] = "python3";
    return _spawnv(_P_WAIT, python, (const char* const*)argv);
}
