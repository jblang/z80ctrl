"""Sources and preprocessor definitions for the native integration runner."""

SOURCES = (
    "test/integration/main.c", "test/integration/console.c",
    "test/integration/board.c", "test/integration/uart.c", "test/integration/ihex.c",
    "test/integration/rz80.c", "lib/bus/bus.c",
    "src/benchmark.c", "src/benchmark_micro.c", "src/term.c", "src/io.c", "src/z80.c", "src/hardware.c", "src/coleco.c",
    "src/z80ctrl.c", "src/cli.c", "src/cpm.c", "src/file.c", "src/memory.c",
    "lib/bus/io.c", "lib/bus/z80.c", "lib/bus/memory.c", "lib/bus/memstream.c",
    "lib/emulation/calendar.c", "lib/emulation/control.c", "lib/emulation/dma.c", "lib/emulation/iox.c",
    "lib/emulation/simh/image.c", "lib/emulation/simh/sector.c",
    "lib/emulation/fat/fat.c", "lib/emulation/fat/file.c",
    "lib/emulation/fat/directory.c", "lib/emulation/fat/path.c",
    "lib/emulation/bdos/bdos.c", "lib/emulation/bdos/cache.c",
    "lib/emulation/bdos/drive.c", "lib/emulation/bdos/error.c",
    "lib/emulation/bdos/fcb.c", "lib/emulation/bdos/launch.c",
    "lib/emulation/bdos/metadata.c", "lib/emulation/bdos/mutate.c",
    "lib/emulation/bdos/path.c", "lib/emulation/bdos/record.c",
    "lib/emulation/bdos/search.c", "lib/emulation/bdos/share.c",
    "lib/emulation/simh/acia.c", "lib/emulation/simh/tape.c",
    "lib/emulation/simh/files.c", "lib/emulation/simh/timing.c",
    "lib/emulation/simh/clock.c", "lib/emulation/simh/floppy.c",
    "lib/emulation/simh/hdsk.c", "lib/emulation/simh/irq.c", "lib/emulation/simh/simh.c",
    "lib/fatfs/ff.c",
    "lib/iox/mcp23s17.c", "lib/peripherals/rtc.c",
    "lib/util/searchpath.c", "lib/util/disasm.c", "lib/util/ffwrap.c", "lib/util/strutil.c", "lib/util/term.c",
)

DEFINES = [
    "Z80CTRL_HOST", "__AVR_ATmega1284P__", ("F_CPU", "20000000UL"),
    ("FEAT_RTC", 1), ("FEAT_RTC_DS1302", 0),
    ("FEAT_MSX_KEY", 0), ("FEAT_SN76489", 0),
    ("IOX_SPI_MASKS", "0x10,0,0,0,0,0,0"),
    ("FEAT_XYMODEM", 0), ("FEAT_ZMODEM", 0),
    ("FEAT_TMS9918", 0),
]
