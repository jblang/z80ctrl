"""Build and check the stock and conditional firmware Doxygen references."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re
import shlex
import subprocess
import sys
import tempfile
from urllib.parse import unquote, urlsplit
import xml.etree.ElementTree as ET

config = Path("firmware/Doxyfile").read_text()
stock = shlex.split(re.search(r"^PREDEFINED[ \t]*=[ \t]*(.+)", config.replace(chr(92) + "\n", " "), re.M).group(1))
profiles = {
    "rev6": (set(), {}, 22),
    "rev4": (set(), {"BOARD_REV": "4"}, 22),
    "ds1306": ({"DS1302_RTC"}, {"DS1306_RTC": "1"}, 22),
    "optional": ({"BANK_PORT"}, {"BANK_BASE": "0x78", "BENCHMARK": "1", "SST_FLASH": "1",
                                "DEBUG_BDOS": "1", "FEAT_XYMODEM": "1", "FEAT_TIMER_IRQ": "1"}, 23),
    "minimal": ({"BANK_PORT", "USE_RTC", "DS1302_RTC", "TMS_BASE", "SN76489_PORT", "MSX_KEY_BASE"}, {"FEAT_ROMWBW": "0", "FEAT_SIMH_FLOPPY": "0", "FEAT_BDOS_FAT": "0", "FEAT_CPNET_FAT": "0", "FEAT_CPNET_FAT_CPM3": "0"}, 14),
    "avr128db64": ({"__AVR_ATmega1284P__"}, {"__AVR_AVR128DB64__": "1"}, None),
}
groups = {
    "firmware/src": "monitor", "firmware/include": "monitor",
    "firmware/lib/bus": "bus", "firmware/lib/emulation": "guest",
    "firmware/lib/util": "utilities", "firmware/lib/avr": "peripherals",
    "firmware/lib/peripherals": "peripherals", "firmware/lib/iox": "peripherals",
    "firmware/lib/fatfs": "peripherals",
}
vendor = {"ff.c", "ff.h", "ffsystem.c", "ffunicode.c"}
full_sources = {src.as_posix() for root in groups for src in Path(root).glob("*")
                if src.suffix in {".c", ".h"} and src.name not in vendor}
avr_sources = {src for src in full_sources if src.startswith("firmware/lib/avr/")
               or Path(src).stem == "chipsel"}
debug_ids = re.findall(r'^\s*X\((\w+),', Path("firmware/lib/bus/z80.h").read_text(), re.M) + ["DEBUGCNT"]
io_rows = '''
#define IO_INT(id, name, width, read_fn, write_fn) id
#define IO_EXT(id, name, width, observe_fn, write_fn) id
#include "io_devices.h"
'''

def define_key(word):
    return word.partition("=")[0].partition("(")[0]

def quoted(word):
    return f'"{word}"' if "(" in word or " " in word else word

def content(element):
    return " ".join("".join(element.itertext()).split())

def check(profile, options, out, doxygen):
    remove, replace, count = options
    definitions = [word for word in stock if define_key(word) not in remove | replace.keys()]
    definitions += [f"{key}={value}" for key, value in replace.items()]
    folder = out / profile
    folder.mkdir()
    log = folder / "preprocessor.log"
    warn = folder / "warnings.log"
    atomic = "firmware/lib/avr/avr_atomic.h"
    harvard = "firmware/lib/util/harvard.h"
    if profile == "host":
        inputs = {atomic, harvard}
        definitions = []
    else:
        inputs = avr_sources if count is None else full_sources
    settings = config + (
        f'\nOUTPUT_DIRECTORY = "{folder.as_posix()}"\nWARN_LOGFILE = "{warn.as_posix()}"\n'
        f'PREDEFINED = {" ".join(map(quoted, definitions))}\n'
    )
    if count is None:
        group = folder / "audit-groups.dox"
        group.write_text("/** @defgroup peripherals AVR and peripherals */\n"
                         "/** @defgroup utilities Utilities */\n")
        settings += f'INPUT = {" ".join(sorted(inputs))} "{group.as_posix()}"\n'
    with log.open("w") as trace:
        subprocess.run([doxygen, "-d", "preprocessor", "-"], input=settings, text=True,
                       stdout=trace, stderr=subprocess.STDOUT, check=True)
    warnings = warn.read_text().strip() if warn.exists() else ""
    assert not warnings, f"see {warn}"
    xml = folder / "xml"
    index = ET.parse(xml / "index.xml")
    html = folder / "html"
    files = {}
    for entry in index.findall(".//compound[@kind='file']"):
        file_id = entry.attrib["refid"]
        module = ET.parse(xml / f"{file_id}.xml").find("compounddef")
        location = module.find("location").attrib["file"]
        files[location] = (file_id, module)
    expected_files = inputs | {
        "firmware/doxygen-main.dox" if count is not None else group.relative_to(Path.cwd()).as_posix()
    }
    assert files.keys() == expected_files, (profile, expected_files - files.keys(), files.keys() - expected_files)
    for source in inputs:
        assert content(files[source][1].find("briefdescription")), source

    def member(source, name):
        module = files[source][1]
        entry = module.find(f".//memberdef/[name='{name}']")
        if entry is not None:
            return entry
        reference = module.find(f".//member/[name='{name}']")
        if reference is None:
            return None
        refid = reference.get("refid")
        compound = refid.rsplit("_1", 1)[0]
        return ET.parse(xml / f"{compound}.xml").find(f".//memberdef[@id='{refid}']")

    trace = log.read_text()

    def preprocessed(source):
        return trace.split(f"/{source} (size:", 1)[1].split("\n---------\n", 2)[1]

    def implementation(source, name):
        entry = member(source, name)
        assert entry is not None, (profile, source, name)
        loc = entry.find("location").attrib
        assert loc.get("bodyfile") == source and int(loc["bodystart"]) > 0, (profile, source, name, loc)
        return int(loc["bodystart"])

    spi = "firmware/lib/avr/avr_spi.c"
    uart = "firmware/lib/avr/avr_uart.c"
    timer = "firmware/lib/avr/avr_timer.c"
    if profile == "host":
        implementation(atomic, "avr_atomic_enter")
        block = member(atomic, "AVR_ATOMIC_BLOCK")
        assert all(name in content(block.find("detaileddescription"))
                   for name in ("avr_saved_sreg_", "avr_done_"))
        macros = re.findall(r"^#define (\w+)", Path(harvard).read_text().split("#else", 1)[1], re.M)
        for name in macros:
            entry = member(harvard, name)
            assert entry is not None and content(entry.find("briefdescription")), name
        print(f"{profile}: atomic helpers and {len(macros)} program-memory definitions")
        return

    if count is None:
        assert "SPI_INST.CTRLA" in member(spi, "SPI_MASTER").findtext("initializer")
        assert content(member("firmware/lib/avr/avr_gpio.h", "GPIO_LATCH_READ").find("initializer")) == "(GPIO_VPORT_P(P).OUT)"
        assert "GPIO_SET(D, GPIO_PIN7 | GPIO_PIN6)" in preprocessed("firmware/lib/peripherals/chipsel.c")
        implementation("firmware/lib/peripherals/chipsel.c", "cs_activate")
        implementation(timer, "TCA0_OVF_vect")
        for name in ("USART2_RXC_vect", "USART1_RXC_vect", "USART2_DRE_vect", "USART1_DRE_vect"):
            implementation(uart, name)
        print(f"{profile}: {len(inputs)} firmware files, SPI0, GPIO latch, chip select, UART and timer, {len(warnings.splitlines())} warnings")
        return

    ids = subprocess.check_output(
        ["gcc", "-E", "-P", "-U__GNUC__", "-x", "c", "-I", "firmware/lib/bus",
         *[f"-D{word}" for word in definitions], "-"], input=io_rows, text=True
    ).split() + ["DEV_INVALID"]
    assert len(ids) == count, (profile, ids)

    ihex = "firmware/lib/util/ihex.c"
    ihex_ids = re.findall(r"^\s*X\((IHEX_\w+),", Path(ihex).read_text(), re.M) + ["IHEX_RC_COUNT"]
    for source, expected in (("firmware/lib/bus/z80.h", debug_ids),
                             ("firmware/lib/bus/io.h", ids), (ihex, ihex_ids)):
        file_id, module = files[source]
        enum, = [enum for enum in module.findall(".//memberdef[@kind='enum']")
                 if enum.findtext("enumvalue/name") == expected[0]]
        values = enum.findall("enumvalue")
        assert [value.findtext("name") for value in values] == expected, (profile, source)
        index_file, = index.findall(f".//compound[@refid='{file_id}']")
        index_names = [entry.findtext("name") for entry in index_file.findall("member[@kind='enumvalue']")]
        assert [name for name in index_names if name in expected] == expected, (profile, source, index_names)
        page = (html / f"{file_id}.html").read_text()
        for value in values:
            name = value.findtext("name")
            description = content(value.find("detaileddescription"))
            assert description and description in page, (profile, name, description)

    assert "SPCR = (1 << MSTR)" == member(spi, "SPI_MASTER").findtext("initializer")
    implementation(timer, "TIMER0_COMPA_vect")
    for name in ("USART0_RX_vect", "USART1_RX_vect", "USART0_UDRE_vect", "USART1_UDRE_vect"):
        implementation(uart, name)
    for port in range(4):
        for kind in ("ctl", "dat"):
            for direction in ("read", "write"):
                implementation("firmware/lib/emulation/acia.c", f"acia_{kind}{port}_{direction}")
    for source, functions in (
        ("firmware/lib/fatfs/diskio.c", ("disk_write", "disk_ioctl")),
        ("firmware/lib/peripherals/mmc.c", ("mmc_disk_write", "mmc_disk_ioctl")),
        ("firmware/lib/bus/memory.c", ("mem_write_page", "mem_write_page_P")),
        ("firmware/src/cli.c", ("cli_dispatch",)),
        ("firmware/lib/bus/io.c", ("iorq_dispatch",)),
        ("firmware/lib/emulation/dma.c", ("dma_command", "execute")),
    ):
        for name in functions:
            implementation(source, name)
    assert "case ISDIO_READ:" in preprocessed("firmware/lib/peripherals/mmc.c")
    assert "#include util/atomic.h:" in trace and "#include avr/pgmspace.h:" in trace
    assert "avr_atomic_enter" not in preprocessed("firmware/lib/avr/avr_atomic.h")
    assert "pgm_get_far_address" not in preprocessed("firmware/lib/util/harvard.h")
    assert "#include bus_rev" + ("34" if profile == "rev4" else "56") + ".h:" in trace
    rev34 = profile == "rev4"
    wait_header = "firmware/lib/bus/bus_rev34.h" if rev34 else "firmware/lib/bus/bus_rev56.h"
    wait_expression = "(GET_IORQ || !GET_BUSRQ)" if rev34 else "(CTRL1_READ & WAIT)"
    assert content(member(wait_header, "GET_WAIT").find("initializer")) == wait_expression
    mmc = preprocessed("firmware/lib/peripherals/mmc.c")
    for operation in ("iox0_set(SD_GPPU, SDCD);", "iox0_clear(SD_IODIR, SDEN);"):
        assert (operation in mmc) == rev34, operation
    xmodem = preprocessed("firmware/lib/util/xmodem.c")
    assert "const int bufsz = 1024;" in xmodem and "const int bufsz = 128;" not in xmodem
    cli = preprocessed("firmware/src/cli.c")
    handler_list = cli.split("static cli_handler_t const cli_functions[]", 1)[1].split("};", 1)[0]
    for handler in ("cli_about", "cli_dump", "cli_rz", "cli_sz"):
        assert f"{handler}," in handler_list, (profile, handler)
    for handler in ("cli_bench", "cli_erase", "cli_flash", "cli_bdosdbg", "cli_rx", "cli_sx"):
        assert (f"{handler}," in handler_list) == (profile == "optional"), (profile, handler)
    for handler in ("cli_boot", "cli_romwbw", "cli_mount", "cli_unmount", "cli_date", "cli_base", "cli_tmsreg", "cli_share", "cli_unshare", "cli_path", "cli_cpmuser"):
        assert (f"{handler}," in handler_list) == (profile != "minimal"), (profile, handler)

    setter = member("firmware/lib/emulation/cpmfs.h", "cpmfs_set_byte_count")
    assert (setter is not None) == (profile != "minimal"), profile
    rtc = "firmware/lib/peripherals/rtc.h"
    expected_rtc = "firmware/lib/peripherals/rtc_ds1306.c" if profile == "ds1306" else "firmware/lib/peripherals/rtc_ds1302.c"
    shared_rtc = "firmware/lib/peripherals/rtc.c"
    for name in ("rtc_get", "rtc_set"):
        assert member(rtc, name).find("location").get("bodyfile") == (None if profile == "minimal" else shared_rtc)
    for name in ("rtc_nvram_read", "rtc_nvram_write"):
        assert member(rtc, name).find("location").get("bodyfile") == (None if profile == "minimal" else expected_rtc)
    dma = preprocessed("firmware/lib/emulation/dma.c")
    assert ("bdos_execute(" in dma) == (profile != "minimal")
    assert ("rtc_get(" in dma) == (profile != "minimal")
    for source, name, body, enabled in (
        ("firmware/lib/bus/memory.h", "mem_bank", "firmware/lib/bus/memory.c", profile == "optional"),
        ("firmware/lib/bus/memory.h", "mem_bank_addr", "firmware/lib/bus/memory.c", profile != "minimal"),
        ("firmware/lib/peripherals/tms9918.h", "tms_save_reg", "firmware/lib/peripherals/tms9918.c", profile != "minimal"),
    ):
        entry = member(source, name)
        assert (entry is not None and entry.find("location").get("bodyfile") == body) == enabled, name
    if profile == "optional":
        implementation("firmware/lib/peripherals/sst39sf0x0.c", "sst_write")
        assert "0x78 + bank" in preprocessed("firmware/lib/bus/memory.c").split("void mem_bank(", 1)[1].split("}", 1)[0]

    if profile == "rev6":
        search = "".join(path.read_text() for path in (html / "search").glob("all_*.js"))
        for name in ("get_haltmask", "mem_stream_from_file", "acia_status"):
            assert f"['{name}'" in search, name

        group_inputs = {group: [] for group in groups.values()}
        for source in inputs:
            group_inputs[groups[Path(source).parent.as_posix()]].append(files[source][0])
        home = (html / "index.html").read_text()
        for group, file_ids in group_inputs.items():
            group_path = f"group__{group}.html"
            assert f'href="{group_path}"' in home
            page = (html / group_path).read_text()
            for file_id in file_ids:
                assert f'href="{file_id}.html"' in page, (group, file_id)
                file_page = (html / f"{file_id}.html").read_text()
                assert f'href="{file_id}_source.html"' in file_page, file_id
        for page_name in ("index.html", "group__monitor.html", "group__bus.html", "group__guest.html"):
            page = (html / page_name).read_text()
            for link in re.findall(r'href="([^"]*)"', page):
                if link.startswith("../"):
                    path, _, anchor = link.partition("#")
                    assert Path(path).name.endswith(".md"), link
                    # Use the default HTML path for the relative repository links.
                    assert (Path("firmware/.doxygen/html") / path).resolve().is_file(), link
                elif link and not urlsplit(link).scheme and ".html" in link:
                    path, _, anchor = link.partition("#")
                    target = html / unquote(path)
                    assert target.is_file(), (page_name, link)
                    if anchor:
                        assert f'id="{anchor}"' in target.read_text(), (page_name, link)
    print(f"{profile}: {len(inputs)} firmware files, {len(debug_ids)} debugger IDs, {count} device IDs, {len(warnings.splitlines())} warnings")

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--doxygen", default="doxygen", help="Doxygen executable (tested with 1.18.0)")
    args = parser.parse_args()
    output = Path("firmware/.doxygen")
    output.mkdir(exist_ok=True)
    root = Path(tempfile.mkdtemp(prefix="audit-", dir=output))
    print(f"Audit output in {root}", flush=True)
    runs = profiles | {"host": (set(), {}, None)}

    with ThreadPoolExecutor() as executor:
        results = {name: executor.submit(check, name, options, root, args.doxygen)
                   for name, options in runs.items()}
        failed = []
        for name, result in results.items():
            try:
                result.result()
            except Exception as error:
                print(f"{name}: {type(error).__name__}: {error}", file=sys.stderr)
                failed.append(name)
        if failed:
            sys.exit("Failed profiles: " + ", ".join(failed))


if __name__ == "__main__":
    main()
