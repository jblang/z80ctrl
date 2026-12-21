"""Rev 6 unit test variants for PlatformIO."""


def register_cases(run_rev6_mock, firmware):
    run_rev6_mock("bus-reset", (
        "test/bus_reset_mock_test.c", "lib/bus/bus.c",
    ))
    image_sources = ("lib/emulation/diskimg.c", "lib/emulation/simh_hdsk.c")
    run_rev6_mock("memory-transfer", (
        "test/memory_transfer_mock_test.c", "lib/util/term.c", "lib/bus/memory.c", "lib/bus/memstream.c",
        "lib/emulation/floppy.c", *image_sources,
        "lib/util/ffwrap.c", "lib/util/strutil.c", "lib/util/xmodem.c", "src/memory.c", "src/file.c",
    ))
    cli_sources = (
        "test/cli_mock_test.c", "lib/util/term.c", "test/memory16_mock.c", "src/cli.c", "src/cpm.c", "src/memory.c",
        "lib/bus/memstream.c", "lib/emulation/bdos.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/cpmclock.c",
        "lib/emulation/fcb.c", "lib/util/ffwrap.c", "lib/util/ihex.c", "lib/util/strutil.c",
    )
    no_rtc = ("-DFEAT_RTC=0",)
    mock_rtc = ("-DFEAT_RTC=1", "-DFEAT_RTC_DS1302=0")
    run_rev6_mock("cli", cli_sources, no_rtc)
    run_rev6_mock("cli-no-hdsk", cli_sources, (*no_rtc, "-DFEAT_SIMH_HDSK=0"))
    run_rev6_mock("cli-xymodem", cli_sources, (*no_rtc, "-DFEAT_XYMODEM=1"))
    cpnet_only = ("-DFEAT_BDOS_FAT=0", "-DFEAT_CPNET_FAT=1")
    run_rev6_mock("cli-cpnet-only", cli_sources, (*no_rtc, *cpnet_only))
    run_rev6_mock("cli-bdos-only", cli_sources, (*no_rtc, "-DFEAT_CPNET_FAT=0"))
    run_rev6_mock("cli-reduced", cli_sources,
                  (*no_rtc, "-DFEAT_DISASM=0", "-DFEAT_INTEL_HEX=0", "-DFEAT_XYMODEM=0", "-DFEAT_ZMODEM=0",
                   "-DFEAT_HELP_DESCRIPTIONS=0", "-DFEAT_TMS9918=0",
                   "-DFEAT_BDOS_FAT_PATH=0", "-DFEAT_BDOS_FAT_INITIAL_USER=0"))
    run_rev6_mock("cli-no-bdos", cli_sources, (*no_rtc, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("cli-no-altair", cli_sources, (*no_rtc, "-DFEAT_SIMH_FLOPPY=0"))
    no_simh = ("-DFEAT_SIMH=0", "-DFEAT_SIMH_HDSK=0")
    native_flags = (*no_simh, "-DFEAT_ROMWBW=0", "-DFEAT_SIMH_FLOPPY=0", "-DFEAT_BDOS_FAT=0")
    run_rev6_mock("cli-no-romwbw", cli_sources, (*no_rtc, "-DFEAT_ROMWBW=0"))
    run_rev6_mock("cli-native", cli_sources, (*no_rtc, *native_flags))
    run_rev6_mock("cli-trace", cli_sources,
                  (*no_rtc, "-DFEAT_DEBUG_BDOS=1"))
    io_sources = ("test/io_mock_test.c", "lib/bus/io.c", "lib/bus/z80.c", "lib/util/strutil.c",
                  "lib/emulation/simh_irq.c")
    io_flags = ("-Werror=incompatible-function-pointer-types", "-Werror=return-type")
    run_rev6_mock("io", io_sources, io_flags)
    run_rev6_mock("io-no-simh", io_sources, (*io_flags, *no_simh))
    run_rev6_mock("io-no-bdos", io_sources, (*io_flags, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("io-no-altair", io_sources, (*io_flags, "-DFEAT_SIMH_FLOPPY=0"))
    run_rev6_mock("io-no-video", io_sources, (*io_flags, "-DFEAT_TMS9918=0"))
    run_rev6_mock("io-no-rtc", io_sources, (*io_flags, *no_rtc))
    run_rev6_mock("io-timer-irq", io_sources, (*io_flags, "-DFEAT_TIMER_IRQ=1"))
    acia_sources = ("test/acia_mock_test.c", "lib/emulation/acia.c", "lib/util/strutil.c")
    run_rev6_mock("acia", acia_sources, ("-Werror=return-type",))
    run_rev6_mock("acia-no-simh", acia_sources, ("-Werror=return-type", "-DFEAT_SIMH=0"))
    run_rev6_mock("simh", ("test/simh_mock_test.c", "lib/emulation/simh.c",
                          "lib/emulation/simh_irq.c"),
                  ("-Werror=return-type", "-DF_CPU=20000000UL"))
    run_rev6_mock("simh-irq", ("test/simh_irq_mock_test.c", "lib/emulation/simh_irq.c"))
    hdsk_sources = ("test/simh_hdsk_mock_test.c", *image_sources)
    run_rev6_mock("simh-hdsk", hdsk_sources)
    run_rev6_mock("simh-hdsk-no-romwbw", hdsk_sources, ("-DFEAT_ROMWBW=0",))
    run_rev6_mock("simh-hdsk-romwbw-only", hdsk_sources, ("-DFEAT_SIMH_HDSK_ALTAIR=0",))
    run_rev6_mock("simh-clock", ("test/simh_clock_mock_test.c", "lib/emulation/simh_clock.c",
                                "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c"),
                  mock_rtc)
    control_sources = (
        "test/iox_mock.c", "lib/iox/mcp23s17.c",
        "test/control_mock_test.c", "lib/emulation/control.c",
        "lib/emulation/acia.c", "lib/bus/io.c", "lib/util/strutil.c",
    )
    control_flags = ("-Werror=return-type", *no_simh)
    run_rev6_mock("control", control_sources, (*control_flags, *no_rtc))
    spi_masks = "-DIOX_SPI_MASKS=0xf0,0x20,0x20,0,0x40,0,0x80"
    run_rev6_mock("control-rtc", (*control_sources, "lib/peripherals/rtc.c"),
                  (*control_flags, *mock_rtc, spi_masks))
    run_rev6_mock("control-spi", control_sources,
                  (*control_flags, *no_rtc, "-DIOX_SPI_MASKS=0,0,0,0,0,0,0xf0"))
    run_rev6_mock("floppy", (
        "test/floppy_mock_test.c", "lib/emulation/floppy.c", *image_sources,
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    ), test_args=(firmware.parent / "guest/assets/SIMHBOOT.BIN",))
    dma_sources = (
        "test/dma_mock_test.c", "test/memory16_mock.c", "lib/emulation/dma.c",
        "lib/emulation/floppy.c", *image_sources,
        "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    dma_flags = ("-DF_CPU=20000000UL", "-Werror=return-type")
    run_rev6_mock("dma", dma_sources, (*dma_flags, *no_rtc))
    run_rev6_mock("dma-spi", (
        *dma_sources, "test/iox_mock.c", "lib/iox/mcp23s17.c", "lib/emulation/control.c",
    ), (*dma_flags, *no_rtc, spi_masks))
    run_rev6_mock("dma-no-bdos", dma_sources, (*dma_flags, *no_rtc, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("dma-no-altair", dma_sources, (*dma_flags, *no_rtc, "-DFEAT_SIMH_FLOPPY=0"))
    run_rev6_mock("dma-no-romwbw", dma_sources, (*dma_flags, *no_rtc, "-DFEAT_ROMWBW=0"))
    run_rev6_mock("dma-native", dma_sources, (*dma_flags, *no_rtc, *native_flags))
    run_rev6_mock("dma-rtc", (
        *dma_sources, "lib/peripherals/mmc.c", "lib/peripherals/rtc.c",
    ), (*dma_flags, *mock_rtc))
    run_rev6_mock("dma-timer-irq", dma_sources, (*dma_flags, *no_rtc, "-DFEAT_TIMER_IRQ=1"))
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
    run_rev6_mock("bdos", bdos_sources, (*no_rtc, "-Werror=return-type"))
    run_rev6_mock("bdos-bdos-only", bdos_sources, (*no_rtc, "-DFEAT_CPNET_FAT=0"))
    run_rev6_mock("bdos-reduced", bdos_sources,
                  (*no_rtc, "-DFEAT_BDOS_FAT_PATH=0", "-DFEAT_BDOS_FAT_SUBMIT_SCAN=0",
                   "-DFEAT_BDOS_FAT_FILE_STAMP_WRITE=0", "-DFEAT_BDOS_FAT_CLOCK_SET=0"))
    run_rev6_mock("bdos-trace", bdos_sources,
                  (*no_rtc, "-DFEAT_DEBUG_BDOS=1", "-Werror=return-type"))
    cpmfs_sources = (
        "test/cpmfs_mock_test.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/fcb.c",
        "lib/emulation/floppy.c", *image_sources, "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    run_rev6_mock("cpmfs", cpmfs_sources, ("-Werror=return-type",))
    run_rev6_mock("cpmfs-exact-mutations", cpmfs_sources,
                  ("-DFEAT_BDOS_FAT_WILDCARD_MUTATIONS=0",))
    clock_sources = (
        "test/cpmclock_mock_test.c", "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c",
    )
    run_rev6_mock("cpmclock", clock_sources, no_rtc)
    run_rev6_mock("cpmclock-rtc", clock_sources, mock_rtc)
    cpnet_common = (
        "test/memory16_mock.c",
        "lib/emulation/cpnet.c", "lib/emulation/bdos.c", "lib/emulation/cpmfs.c", "lib/emulation/fat.c", "test/acia_stub.c", "lib/emulation/cpmclock.c", "lib/peripherals/rtc.c",
        "lib/emulation/fcb.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    cpnet_sources = ("test/cpnet_mock_test.c", "lib/bus/memstream.c", *cpnet_common)
    run_rev6_mock("cpnet", cpnet_sources, (*no_rtc, "-Werror=return-type"))
    run_rev6_mock("cpnet-only", cpnet_sources, (*no_rtc, *cpnet_only))
    run_rev6_mock("cpnet-rtc-trace", cpnet_sources,
                  (*mock_rtc, "-DFEAT_DEBUG_BDOS=1", "-Werror=return-type"))
    run_rev6_mock("cpnet-read-clock", cpnet_sources,
                  (*mock_rtc, "-DFEAT_BDOS_FAT_CLOCK_SET=0"))
    run_rev6_mock("cpnet-cpm22", cpnet_sources,
                  (*no_rtc, "-DFEAT_CPNET_FAT_CPM3=0", "-Werror=return-type"))
    run_rev6_mock("cpnet-fat-image", (
        "test/cpnet_fat_image_test.c", "lib/fatfs/ff.c", "lib/bus/memstream.c",
        "lib/emulation/floppy.c", *image_sources, *cpnet_common,
    ), (*no_rtc, "-Werror=return-type"))
    fat_sources = (
        "test/fat_mock_test.c", "test/memory16_mock.c", "lib/emulation/fat.c", "test/acia_stub.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    )
    fat_flags = ("-Werror=return-type",)
    run_rev6_mock("fat", fat_sources, fat_flags)
    run_rev6_mock("fat-no-bdos", fat_sources, (*fat_flags, "-DFEAT_BDOS_FAT=0"))
    run_rev6_mock("fat-native",
                  (*fat_sources, *image_sources), (*fat_flags, *native_flags))
    run_rev6_mock("ihex", (
        "test/ihex_mock_test.c", "lib/util/term.c", "lib/util/ihex.c", "lib/util/strutil.c",
    ))
    run_rev6_mock("rtc-ds1302", (
        "test/rtc_ds1302_mock_test.c", "lib/peripherals/rtc_ds1302.c", "lib/peripherals/rtc.c",
    ))
    run_rev6_mock("rtc-ds1306", (
        "test/rtc_ds1306_mock_test.c", "lib/peripherals/rtc_ds1306.c", "lib/peripherals/rtc.c", "src/hardware.c",
    ), ("-DFEAT_RTC_DS1306=1",))
    run_rev6_mock("tms-multicolor", (
        "test/tms_multicolor_mock_test.c", "lib/peripherals/tms9918.c",
        "lib/bus/memstream.c", "lib/util/ffwrap.c", "lib/util/strutil.c",
    ), test_args=(firmware.parent / "guest/assets/FONT.BIN",))
    run_rev6_mock("disasm", (
        "test/disasm_mock_test.c", "lib/util/term.c", "lib/util/disasm.c", "lib/util/strutil.c",
    ), ("-Werror=return-type", "-Werror=unsequenced"))
    run_rev6_mock("strutil", (
        "test/strutil_mock_test.c", "lib/util/strutil.c",
    ), ("-Werror=return-type",))
