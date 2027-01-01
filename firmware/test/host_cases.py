"""Host unit test variants for PlatformIO."""


def register_cases(run_mock, firmware):
    run_mock("bus-reset", (
        "test/bus_reset_mock_test.c", "lib/bus/bus.c",
    ))
    image_sources = (
        "lib/emulation/simh/image.c",
        "lib/emulation/simh/sector.c", "lib/emulation/simh/hdsk.c",
    )
    memory_transfer_sources = (
        "test/memory_transfer_mock_test.c", "lib/util/term.c", "lib/bus/memory.c", "lib/bus/memstream.c",
        "lib/emulation/simh/floppy.c", *image_sources,
        "lib/util/ffwrap.c", "lib/util/strutil.c", "lib/util/xmodem.c", "src/memory.c", "src/file.c",
    )
    run_mock("memory-transfer", memory_transfer_sources)
    run_mock("memory-transfer-minimal", memory_transfer_sources,
             ("-DFEAT_DIR_SORT=0", "-DFEAT_RECURSIVE=0", "-DFEAT_SCRIPT_FLOW=0"))
    run_mock("memory-transfer-extras", memory_transfer_sources,
             ("-DFEAT_FORCE_DELETE=1", "-DFEAT_VOL_LABEL=1"))
    acia_core = (
        "lib/emulation/simh/acia.c", "lib/emulation/simh/tape.c",
    )
    fat_core = (
        "lib/emulation/fat/fat.c", "lib/emulation/fat/file.c",
        "lib/emulation/fat/directory.c", "lib/emulation/fat/path.c",
    )
    bdos_core = (
        "lib/emulation/bdos/bdos.c", "lib/emulation/bdos/cache.c",
        "lib/emulation/bdos/drive.c", "lib/emulation/bdos/error.c",
        "lib/emulation/bdos/fcb.c", "lib/emulation/bdos/launch.c",
        "lib/emulation/bdos/metadata.c", "lib/emulation/bdos/mutate.c",
        "lib/emulation/bdos/path.c", "lib/emulation/bdos/record.c",
        "lib/emulation/bdos/search.c",
        "lib/emulation/calendar.c", "lib/util/searchpath.c",
    )
    cli_sources = (
        "test/cli_mock_test.c", "lib/util/term.c", "test/memory16_mock.c", "src/cli.c", "src/cpm.c", "src/memory.c",
        "lib/bus/memstream.c", "lib/emulation/dma.c", *bdos_core, *fat_core, "test/acia_stub.c",
        "lib/util/ffwrap.c", "lib/util/ihex.c", "lib/util/strutil.c",
    )
    no_rtc = ("-DFEAT_RTC=0",)
    mock_rtc = ("-DFEAT_RTC=1", "-DFEAT_RTC_DS1302=0")
    run_mock("cli", cli_sources, no_rtc)
    run_mock("cli-no-hdsk", cli_sources, (*no_rtc, "-DFEAT_SIMH_HDSK=0"))
    run_mock("cli-xymodem", cli_sources, (*no_rtc, "-DFEAT_XYMODEM=1"))
    cpnet_only = ("-DFEAT_BDOS_FAT=0",)
    no_cpm = (*cpnet_only, "-DFEAT_CPNET_FAT=0")
    run_mock("cli-cpnet-only", cli_sources, (*no_rtc, *cpnet_only))
    run_mock("cli-bdos-only", cli_sources, (*no_rtc, "-DFEAT_CPNET_FAT=0"))
    run_mock("cli-reduced", cli_sources,
                  (*no_rtc, "-DFEAT_DISASM=0", "-DFEAT_DIR_SORT=0", "-DFEAT_RECURSIVE=0",
                   "-DFEAT_SCRIPT_FLOW=0", "-DFEAT_INTEL_HEX=0", "-DFEAT_XYMODEM=0", "-DFEAT_ZMODEM=0",
                   "-DFEAT_HELP_DESCRIPTIONS=0", "-DFEAT_TMS9918=0",
                   "-DFEAT_SEARCH_PATH=0", "-DFEAT_NATIVE_FAT=0"))
    run_mock("cli-monitor-extras", cli_sources,
                  (*no_rtc, "-DFEAT_FORCE_DELETE=1", "-DFEAT_VOL_LABEL=1"))
    run_mock("cli-no-cpm", cli_sources, (*no_rtc, *no_cpm))
    run_mock("cli-no-altair", cli_sources, (*no_rtc, "-DFEAT_SIMH_FLOPPY=0"))
    run_mock("cli-no-pseudo", cli_sources, (*no_rtc, "-DFEAT_SIMH_PSEUDO=0"))
    no_simh = ("-DFEAT_SIMH_PSEUDO=0", "-DFEAT_SIMH_HDSK=0")
    no_hard_disk = ("-DFEAT_SIMH_HDSK=0", "-DFEAT_BLOCK_DISK=0")
    native_flags = ("-DFEAT_SIMH_PSEUDO=0", *no_hard_disk, "-DFEAT_SIMH_FLOPPY=0", *no_cpm)
    run_mock("cli-no-fastseek", cli_sources, (*no_rtc, "-DFEAT_FASTSEEK=0"))
    run_mock("cli-no-disks", cli_sources, (*no_rtc, *no_hard_disk, "-DFEAT_SIMH_FLOPPY=0"))
    run_mock("cli-native", cli_sources, (*no_rtc, *native_flags))
    run_mock("cli-trace", cli_sources,
                  (*no_rtc, "-DFEAT_DEBUG_BDOS=1"))
    io_sources = ("test/io_mock_test.c", "lib/bus/io.c", "lib/bus/z80.c", "lib/util/strutil.c")
    io_flags = ("-Werror=incompatible-function-pointer-types", "-Werror=return-type")
    run_mock("io", io_sources, io_flags)
    run_mock("z80-rev34", ("test/z80_rev34_mock_test.c", "lib/bus/z80.c", "lib/util/strutil.c"),
                  ("-Werror=return-type",), board_rev=4)
    run_mock("io-no-simh", io_sources, (*io_flags, *no_simh))
    run_mock("io-no-cpm", io_sources, (*io_flags, *no_cpm))
    run_mock("io-no-altair", io_sources, (*io_flags, "-DFEAT_SIMH_FLOPPY=0"))
    run_mock("io-no-video", io_sources, (*io_flags, "-DFEAT_TMS9918=0"))
    run_mock("io-no-rtc", io_sources, (*io_flags, *no_rtc))
    run_mock("io-00-3f", io_sources, (*io_flags, "-DIOWAIT_RANGE=IOWAIT_00_3F"))
    run_mock("io-c0-ff", io_sources, (*io_flags, "-DIOWAIT_RANGE=IOWAIT_C0_FF"))
    run_mock("msxkey", ("test/msxkey_mock_test.c", "lib/emulation/msxkey.c"))
    acia_sources = ("test/acia_mock_test.c", *acia_core, "lib/util/strutil.c")
    run_mock("acia", acia_sources, ("-Werror=return-type",))
    run_mock("acia-no-simh", acia_sources, ("-Werror=return-type", "-DFEAT_SIMH_PSEUDO=0"))
    run_mock("simh", ("test/simh_mock_test.c", "lib/emulation/simh/simh.c",
                          "lib/emulation/simh/files.c", "lib/emulation/simh/timing.c"),
                  ("-Werror=return-type", "-DF_CPU=20000000UL"))
    hdsk_sources = ("test/simh_hdsk_mock_test.c", *image_sources)
    run_mock("simh-hdsk", hdsk_sources)
    run_mock("simh-hdsk-no-fastseek", hdsk_sources, ("-DFEAT_FASTSEEK=0",))
    run_mock("simh-hdsk-block-only", hdsk_sources, ("-DFEAT_SIMH_HDSK=0",))
    run_mock("simh-clock", ("test/simh_clock_mock_test.c", "lib/emulation/simh/clock.c",
                                "lib/emulation/calendar.c", "lib/peripherals/rtc.c"),
                  mock_rtc)
    control_sources = (
        "test/iox_mock.c", "lib/iox/mcp23s17.c",
        "test/control_mock_test.c", "lib/emulation/control.c", "lib/emulation/iox.c",
        "lib/emulation/calendar.c", "lib/peripherals/rtc.c",
        "lib/emulation/simh/timing.c",
        *acia_core, "lib/bus/io.c", "lib/util/strutil.c",
    )
    control_flags = ("-Werror=return-type", "-DF_CPU=20000000UL", "-DFEAT_SIMH_PSEUDO=0", *no_hard_disk)
    run_mock("control", control_sources, (*control_flags, *no_rtc))
    run_mock("control-rtc", control_sources, (*control_flags, *mock_rtc))
    run_mock("control-block-only", control_sources, ("-Werror=return-type", "-DF_CPU=20000000UL", *no_simh, *mock_rtc))
    spi_masks = "-DIOX_SPI_MASKS=0xf0,0,0x20,0,0x40,0,0x80"
    run_mock("control-spi-masks", control_sources, (*control_flags, *no_rtc, spi_masks))
    run_mock("control-spi", control_sources,
                  (*control_flags, *no_rtc, "-DIOX_SPI_MASKS=0,0,0,0,0,0,0xf0"))
    run_mock("control-simh-00-3f", control_sources,
                  ("-Werror=return-type", "-DF_CPU=20000000UL", *mock_rtc, "-DIOWAIT_RANGE=IOWAIT_00_3F"))
    floppy_sources = (
        "test/floppy_mock_test.c", "lib/emulation/simh/floppy.c", *image_sources,
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    boot_asset = (firmware.parent / "guest/assets/SIMHBOOT.BIN",)
    run_mock("floppy", floppy_sources, test_args=boot_asset)
    run_mock("floppy-only", floppy_sources, no_hard_disk, test_args=boot_asset)
    run_mock("floppy-no-fastseek", floppy_sources, ("-DFEAT_FASTSEEK=0",), test_args=boot_asset)
    image_tests = (
        "test/simh_image_mock_test.c", "lib/emulation/simh/floppy.c", *image_sources,
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_mock("simh-image", image_tests)
    run_mock("simh-image-no-fastseek", image_tests, ("-DFEAT_FASTSEEK=0",))
    run_mock("simh-image-no-floppy", image_tests, ("-DFEAT_SIMH_FLOPPY=0",))
    dma_sources = ("test/dma_mock_test.c", "lib/bus/memstream.c", "lib/emulation/dma.c")
    dma_flags = ("-DF_CPU=20000000UL", "-Werror=return-type", *no_rtc)
    run_mock("dma", dma_sources, dma_flags)
    run_mock("dma-no-cpm", dma_sources, (*dma_flags, *no_cpm))
    run_mock("dma-native", dma_sources, (*dma_flags, *native_flags))
    xmodem_sources = (
        "test/xmodem_mock_test.c", "lib/util/xmodem.c", "lib/util/ffwrap.c",
    )
    run_mock("xmodem", xmodem_sources)
    run_mock("xmodem-128", xmodem_sources, ("-DXMODEM_TX_SIZE=128",))
    run_mock("zmodem", (
        "test/zmodem_mock_test.c", "lib/util/zmodem.c", "lib/util/xmodem.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    ))
    bdos_sources = (
        "test/bdos_mock_test.c", "test/memory16_mock.c", *bdos_core, *fat_core, "test/acia_stub.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_mock("bdos", bdos_sources, (*no_rtc, "-Werror=return-type"))
    run_mock("bdos-bdos-only", bdos_sources, (*no_rtc, "-DFEAT_CPNET_FAT=0"))
    run_mock("bdos-reduced", bdos_sources, (*no_rtc, "-DFEAT_SEARCH_PATH=0"))
    run_mock("bdos-trace", bdos_sources,
                  (*no_rtc, "-DFEAT_DEBUG_BDOS=1", "-Werror=return-type"))
    file_sources = (
        "test/bdos_files_mock_test.c", *bdos_core, *fat_core, "test/acia_stub.c",
        "lib/emulation/simh/floppy.c", *image_sources, "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_mock("bdos-files", file_sources, ("-Werror=return-type",))
    clock_sources = (
        "test/calendar_mock_test.c", "lib/emulation/calendar.c", "lib/peripherals/rtc.c",
    )
    run_mock("calendar", clock_sources, no_rtc)
    run_mock("calendar-rtc", clock_sources, mock_rtc)
    cpnet_common = (
        "test/memory16_mock.c",
        "lib/emulation/bdos/share.c", *bdos_core, *fat_core, "test/acia_stub.c", "lib/peripherals/rtc.c",
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    cpnet_sources = ("test/cpnet_mock_test.c", "lib/bus/memstream.c", *cpnet_common)
    run_mock("cpnet", cpnet_sources, (*no_rtc, "-Werror=return-type"))
    run_mock("cpnet-only", cpnet_sources, (*no_rtc, *cpnet_only))
    run_mock("cpnet-rtc-trace", cpnet_sources,
                  (*mock_rtc, "-DFEAT_DEBUG_BDOS=1", "-Werror=return-type"))
    run_mock("cpnet-read-clock", cpnet_sources, (*mock_rtc, *cpnet_only))
    run_mock("cpnet-fat-image", (
        "test/cpnet_fat_image_test.c", "lib/fatfs/ff.c", "lib/bus/memstream.c",
        "lib/emulation/simh/floppy.c", *image_sources, *cpnet_common,
    ), (*no_rtc, "-Werror=return-type"))
    run_mock("cpnet-fat-image-extras", (
        "test/cpnet_fat_image_test.c", "lib/fatfs/ff.c", "lib/bus/memstream.c",
        "lib/emulation/simh/floppy.c", *image_sources, *cpnet_common,
    ), (*no_rtc, "-DFEAT_FORCE_DELETE=1", "-DFEAT_VOL_LABEL=1", "-Werror=return-type"))
    fat_sources = (
        "test/fat_mock_test.c", "test/memory16_mock.c", *fat_core, "test/acia_stub.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    fat_flags = ("-Werror=return-type",)
    run_mock("fat", fat_sources, fat_flags)
    run_mock("fat-disabled", fat_sources, (*fat_flags, "-DFEAT_NATIVE_FAT=0"))
    run_mock("fat-no-cpm", fat_sources, (*fat_flags, *no_cpm))
    run_mock("fat-native",
                  (*fat_sources, *image_sources), (*fat_flags, *native_flags))
    run_mock("ihex", (
        "test/ihex_mock_test.c", "lib/util/term.c", "lib/util/ihex.c", "lib/util/strutil.c",
    ))
    run_mock("rtc-ds1302", (
        "test/rtc_ds1302_mock_test.c", "lib/peripherals/rtc_ds1302.c", "lib/peripherals/rtc.c",
    ))
    run_mock("rtc-ds1306", (
        "test/rtc_ds1306_mock_test.c", "lib/peripherals/rtc_ds1306.c", "lib/peripherals/rtc.c", "src/hardware.c",
    ), ("-DFEAT_RTC_DS1306=1",))
    run_mock("tms-multicolor", (
        "test/tms_multicolor_mock_test.c", "lib/peripherals/tms9918.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    ), test_args=(firmware.parent / "guest/assets/FONT.BIN",))
    run_mock("disasm", (
        "test/disasm_mock_test.c", "lib/util/term.c", "lib/util/disasm.c", "lib/util/strutil.c",
    ), ("-Werror=return-type", "-Werror=unsequenced"))
    run_mock("strutil", (
        "test/strutil_mock_test.c", "lib/util/strutil.c",
    ), ("-Werror=return-type",))
