"""Integration harness sources and Rev 6 test variants for PlatformIO."""

SOURCES = (
    "test/integration/main.c",
    "test/integration/board.c", "test/integration/uart.c",
    "src/term.c", "src/io.c", "src/z80.c", "src/hardware.c", "src/coleco.c",
    "src/cli.c", "src/cpm.c", "src/file.c", "src/memory.c",
    "lib/bus/io.c", "lib/bus/z80.c", "lib/bus/memory.c", "lib/bus/memstream.c",
    "lib/emulation/acia.c", "lib/emulation/bdos.c",
    "lib/emulation/control.c",
    "lib/emulation/cpmclock.c", "lib/emulation/cpmfs.c", "lib/emulation/cpnet.c",
    "lib/emulation/diskimg.c", "lib/emulation/dma.c", "lib/emulation/fat.c",
    "lib/emulation/fcb.c", "lib/emulation/floppy.c", "lib/fatfs/ff.c",
    "lib/iox/mcp23s17.c", "lib/peripherals/rtc.c",
    "lib/util/disasm.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
)


def register_cases(run_rev6_mock, firmware):
    run_rev6_mock("bus-reset", (
        "test/bus_reset_mock_test.c", "lib/bus/bus.c",
    ))
    run_rev6_mock("memory-transfer", (
        "test/memory_transfer_mock_test.c", "lib/bus/memory.c", "lib/bus/memstream.c",
        "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c", "lib/util/xmodem.c", "src/memory.c", "src/file.c",
    ))
    cli_sources = (
        "test/cli_mock_test.c", "test/memory16_mock.c", "src/cli.c", "src/cpm.c", "src/memory.c",
        "lib/bus/memstream.c", "lib/emulation/bdos.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/cpmclock.c",
        "lib/emulation/fcb.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_rev6_mock("cli", cli_sources)
    run_rev6_mock("cli-xymodem", cli_sources, ("-DFEAT_XYMODEM=1",))
    run_rev6_mock("cli-bdos-only", cli_sources, ("-DFEAT_CPNET_FAT=0",))
    run_rev6_mock("cli-reduced", cli_sources,
                  ("-DFEAT_DISASM=0", "-DFEAT_INTEL_HEX=0", "-DFEAT_XYMODEM=0", "-DFEAT_ZMODEM=0",
                   "-DFEAT_HELP_DESCRIPTIONS=0", "-DFEAT_TMS9918=0",
                   "-DFEAT_BDOS_FAT_PATH=0", "-DFEAT_BDOS_FAT_INITIAL_USER=0"))
    run_rev6_mock("cli-no-bdos", cli_sources, ("-DFEAT_BDOS_FAT=0",))
    run_rev6_mock("cli-no-altair", cli_sources, ("-DFEAT_SIMH_FLOPPY=0",))
    native_flags = ("-DFEAT_ROMWBW=0", "-DFEAT_SIMH_FLOPPY=0", "-DFEAT_BDOS_FAT=0")
    run_rev6_mock("cli-no-romwbw", cli_sources, ("-DFEAT_ROMWBW=0",))
    run_rev6_mock("cli-native", cli_sources, native_flags)
    run_rev6_mock("cli-trace", cli_sources,
                  ("-DDEBUG_BDOS=1",))
    io_sources = ("test/io_mock_test.c", "lib/bus/io.c", "lib/bus/z80.c", "lib/util/strutil.c")
    io_flags = ("-DMSX_KEY_BASE=0xA9", "-DSN76489_PORT=0xFF",
                "-Werror=incompatible-function-pointer-types", "-Werror=return-type")
    run_rev6_mock("io", io_sources, io_flags)
    run_rev6_mock("io-no-bdos", io_sources, (*io_flags, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("io-no-altair", io_sources, (*io_flags, "-DFEAT_SIMH_FLOPPY=0"))
    run_rev6_mock("io-no-video", io_sources, (*io_flags, "-DFEAT_TMS9918=0"))
    run_rev6_mock("io-rtc", io_sources, (*io_flags, "-DUSE_RTC"))
    run_rev6_mock("acia", (
        "test/acia_mock_test.c", "lib/emulation/acia.c", "lib/util/strutil.c",
    ), ("-Werror=return-type",))
    control_sources = (
        "test/iox_mock.c", "lib/iox/mcp23s17.c",
        "test/control_mock_test.c", "lib/emulation/control.c",
        "lib/emulation/acia.c", "lib/bus/io.c", "lib/util/strutil.c",
    )
    control_flags = ("-DMSX_KEY_BASE=0xA9", "-DSN76489_PORT=0xFF", "-Werror=return-type")
    run_rev6_mock("control", control_sources, control_flags)
    spi_masks = "-DIOX_SPI_MASKS=0xf0,0x20,0x20,0,0x40,0,0x80"
    run_rev6_mock("control-rtc", (*control_sources, "lib/peripherals/rtc.c"),
                  (*control_flags, "-DUSE_RTC", spi_masks))
    run_rev6_mock("control-spi", control_sources,
                  (*control_flags, "-DIOX_SPI_MASKS=0,0,0,0,0,0,0xf0"))
    run_rev6_mock("floppy", (
        "test/floppy_mock_test.c", "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    ), test_args=(firmware.parent / "guest/assets/SIMHBOOT.BIN",))
    dma_sources = (
        "test/dma_mock_test.c", "test/memory16_mock.c", "lib/emulation/dma.c",
        "lib/emulation/floppy.c", "lib/emulation/diskimg.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    dma_flags = ("-DF_CPU=20000000UL", "-Werror=return-type")
    run_rev6_mock("dma", dma_sources, dma_flags)
    run_rev6_mock("dma-spi", (
        *dma_sources, "test/iox_mock.c", "lib/iox/mcp23s17.c", "lib/emulation/control.c",
    ), (*dma_flags, spi_masks))
    run_rev6_mock("dma-no-bdos", dma_sources, (*dma_flags, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("dma-no-altair", dma_sources, (*dma_flags, "-DFEAT_SIMH_FLOPPY=0"))
    run_rev6_mock("dma-no-romwbw", dma_sources, (*dma_flags, "-DFEAT_ROMWBW=0"))
    run_rev6_mock("dma-native", dma_sources, (*dma_flags, *native_flags))
    run_rev6_mock("dma-rtc", (
        *dma_sources, "lib/peripherals/mmc.c", "lib/peripherals/rtc.c",
    ), (*dma_flags, "-DUSE_RTC"))
    run_rev6_mock("xmodem", (
        "test/xmodem_mock_test.c", "lib/util/xmodem.c", "lib/util/ffwrap.c",
    ))
    run_rev6_mock("zmodem", (
        "test/zmodem_mock_test.c", "lib/util/zmodem.c", "lib/util/xmodem.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    ))
    bdos_sources = (
        "test/bdos_mock_test.c", "test/memory16_mock.c",
        "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/cpmclock.c", "lib/emulation/fcb.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_rev6_mock("bdos", bdos_sources, ("-Werror=return-type",))
    run_rev6_mock("bdos-bdos-only", bdos_sources, ("-DFEAT_CPNET_FAT=0",))
    run_rev6_mock("bdos-reduced", bdos_sources,
                  ("-DFEAT_BDOS_FAT_PATH=0", "-DFEAT_BDOS_FAT_SUBMIT_SCAN=0",
                   "-DFEAT_BDOS_FAT_FILE_STAMP_WRITE=0", "-DFEAT_BDOS_FAT_CLOCK_SET=0"))
    run_rev6_mock("bdos-trace", bdos_sources,
                  ("-DDEBUG_BDOS=1", "-Werror=return-type"))
    cpmfs_sources = (
        "test/cpmfs_mock_test.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/fcb.c",
        "lib/emulation/floppy.c", "lib/emulation/diskimg.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_rev6_mock("cpmfs", cpmfs_sources, ("-Werror=return-type",))
    run_rev6_mock("cpmfs-exact-mutations", cpmfs_sources,
                  ("-DFEAT_BDOS_FAT_WILDCARD_MUTATIONS=0",))
    clock_sources = (
        "test/cpmclock_mock_test.c", "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c",
    )
    run_rev6_mock("cpmclock", clock_sources)
    run_rev6_mock("cpmclock-rtc", clock_sources, ("-DUSE_RTC",))
    cpnet_common = (
        "test/memory16_mock.c",
        "lib/emulation/cpnet.c", "lib/emulation/bdos.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c",
        "lib/emulation/fcb.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    cpnet_sources = ("test/cpnet_mock_test.c", "lib/bus/memstream.c", *cpnet_common)
    run_rev6_mock("cpnet", cpnet_sources, ("-Werror=return-type",))
    run_rev6_mock("cpnet-rtc-trace", cpnet_sources,
                  ("-DUSE_RTC", "-DDEBUG_BDOS=1", "-Werror=return-type"))
    run_rev6_mock("cpnet-read-clock", cpnet_sources,
                  ("-DUSE_RTC", "-DFEAT_BDOS_FAT_CLOCK_SET=0"))
    run_rev6_mock("cpnet-cpm22", cpnet_sources,
                  ("-DFEAT_CPNET_FAT_CPM3=0", "-Werror=return-type"))
    run_rev6_mock("cpnet-fat-image", (
        "test/cpnet_fat_image_test.c", "lib/fatfs/ff.c", "lib/bus/memstream.c",
        "lib/emulation/floppy.c", "lib/emulation/diskimg.c", *cpnet_common,
    ), ("-Werror=return-type",))
    fat_sources = (
        "test/fat_mock_test.c", "test/memory16_mock.c", "lib/emulation/fat.c", "test/acia_stub.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    fat_flags = ("-Werror=return-type",)
    run_rev6_mock("fat", fat_sources, fat_flags)
    run_rev6_mock("fat-no-bdos", fat_sources, (*fat_flags, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("fat-native",
                  (*fat_sources, "lib/emulation/diskimg.c"), (*fat_flags, *native_flags))
    run_rev6_mock("ihex", (
        "test/ihex_mock_test.c", "lib/util/ihex.c", "lib/util/strutil.c",
    ), ("-Dfprintf_P=fprintf",))
    run_rev6_mock("rtc-ds1302", (
        "test/rtc_ds1302_mock_test.c", "lib/peripherals/rtc_ds1302.c", "lib/peripherals/rtc.c",
    ), ("-DDS1302_RTC",))
    run_rev6_mock("rtc-ds1306", (
        "test/rtc_ds1306_mock_test.c", "lib/peripherals/rtc_ds1306.c", "lib/peripherals/rtc.c", "src/hardware.c",
    ), ("-DDS1306_RTC", "-DUSE_RTC"))
    run_rev6_mock("tms-multicolor", (
        "test/tms_multicolor_mock_test.c", "lib/peripherals/tms9918.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    ), test_args=(firmware.parent / "guest/assets/FONT.BIN",))
    run_rev6_mock("disasm", (
        "test/disasm_mock_test.c", "lib/util/disasm.c", "lib/util/strutil.c",
    ), ("-Werror=return-type", "-Werror=unsequenced"))
    run_rev6_mock("strutil", (
        "test/strutil_mock_test.c", "lib/util/strutil.c",
    ), ("-Werror=return-type",))
