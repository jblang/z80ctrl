# A hapless human’s guide to surviving without AI

Run these from the repository root. For a new checkout, [install the tools]
first. Start with **[what changed]** and **[the usual checks]**. Pick the
other rows you need.
The commands assume Linux, Python 3.11+ and [PlatformIO] on PATH. For a
VS Code install, try `source ~/.platformio/penv/bin/activate`. On Windows
use `host-win` for `host`. The serial test runner needs Linux.

## What changed?

```sh
git status --short --branch
git log -5 --oneline
git diff
git diff --cached
git submodule status
```

The first status column is staged, the second is unstaged. Review new
files marked `??` separately. A `+` before RomWBW means its checkout
differs from the index. Inspect `git -C guest/RomWBW status` before
changing it. For a fresh clone, run `git submodule update --init guest/RomWBW`.

## The usual checks

```sh
python3 -B docs/review.py check
```

This builds Rev 6, runs host checks and local integration, then checks
links, style and Git whitespace. It stops at the first failure. Rerun
that step below. A successful run ends with Git status. Read the
[change checklist] for extra checks that apply to your work.

| I want to… | Run |
| --- | --- |
| [Build the AVR firmware][PlatformIO] | `pio run -e rev6` |
| [Run unit tests] | `pio run -e host -t check` |
| Run host checks with sanitizers installed | `pio run -e host -t sanitize` |
| [Run the monitor on my computer] | `pio run -e host -t interactive` |
| [Exercise the monitor and guests][integration] | `pio run -e host -t integration` |
| [Investigate a failure] | `Z80CTRL_SUITE=monitor Z80CTRL_KEEP=1 pio run -e host -t integration` |
| [Build guest programs] | `pio run -e host -t guest` |
| [Compare both assemblers] with SjASMPlus on PATH | `pio run -e host -t guest-compare` |
| [Stage card files] in `guest/build/sd-card` | `pio run -e host -t sd-card` |
| [Build the RomWBW ROM and disk] | `pio run -e host -t romwbw` |
| [Compare staged CP/NET clients with the fork build] | `python3 -B docs/review.py clients guest/build/sd-card scratch/clients` |
| [Test everything including RomWBW][integration] | `pio run -e host -t integration-all` |
| [Check documentation links] | `python3 -B docs/check_links.py` |
| [Audit Doxygen] | `pio run -e host -t audit-doxygen` |
| [Build the site] after staging new pages and CSVs | `pio run -e host -t pages` |
| [Preview it locally][Build the site] | `python3 -m http.server 8000 --bind 127.0.0.1 --directory firmware/.pio/build/host/pages` |
| Test CI and review scripts | `python3 -B -m unittest discover -s .github/ci` |
| See the review script’s commands | `python3 -B docs/review.py --help` |
| [Review a plan] | `python3 -B docs/review.py plan docs/developer/plans/firmware-features/control-interface.md` |

## Build and try a package

Install the [RomWBW build tools] first. Use a new output directory each
time. This [package check] builds the ZIP, extracts it and runs the full
host suite plus a second RomWBW replay with seed 42. The fork must be
clean and match the Git index. Keep the ZIP local until the fork commit
is reachable and you have checked the build record.

```sh
python3 -B docs/review.py package scratch/release
card="$PWD/scratch/release/extracted/sd_card"
Z80CTRL_CARD="$card" Z80CTRL_CPM2="$card/SIMH/CPM2.DSK" pio run -e host -t board-rehearse
```

Find the ZIP and `build.json` in `scratch/release/`. For a downloaded
ZIP, [verify the manifest] after extraction, then [point the runner at
its card][package check].

## Try it on the board

**These commands write to hardware.** Use a [prepared disposable card],
close the serial terminal and start at the root monitor prompt with
disks and shares clear. The [smoke test] writes guest RAM and test
disks and may adjust the RTC. Choose one row.

| Goal | Run |
| --- | --- |
| Test the installed firmware and guests | `pio run -e host -t board` |
| Flash the current build and test matching guests already installed | `python3 -B firmware/test/run_board.py run --upload` |
| [Back up and update guests] from the package above, flash and test | `python3 -B firmware/test/run_board.py update --card "$card" --upload` |
| [Recover an interrupted card update] with the card mounted on Linux | `python3 -B firmware/test/run_board.py recover --volume MOUNTPOINT` |

Look for `UART0 passed`. Read `report.json`, `events.log` and `uart.log`
in the printed directory. If cleanup failed, check for leftover fixtures
before retrying. For a card without a test profile, read the setup
instructions first. Setup replaces entire directories.

## How much did it cost?

Run the first command before editing and the second after. Both save
the ELF, HEX and build details. Compare signed byte deltas and confirm
the same compiler, flags and features. See [measurement rules].

```sh
python3 -B docs/review.py size scratch/before
python3 -B docs/review.py size scratch/after --against scratch/before
python3 -B firmware/scripts/module_sizes.py rev6 --symbols
```

For timing, [repeat the workload] and pass the printed run directories
from one setup to the summary command. Replace `RUN1 RUN2 RUN3` with
those paths. Use a new CSV filename. Keep the original reports.

```sh
python3 -B firmware/test/run_board.py run --repeat 3
python3 -B docs/review.py reports RUN1 RUN2 RUN3 --csv scratch/samples.csv
```

## Ready to commit?

Review the diff and [finish the plan] first. Stage selected changes with
`git add -p` and new files by name. For a changed submodule, commit
inside RomWBW first, then stage `guest/RomWBW` in the parent. Publish the
fork revision before the parent so others can fetch it.

```sh
git diff --cached --check
git diff --cached
git status --short
git commit
git status --short
```

Lost? Start with the [source map], [task index], [monitor commands],
[guest API], [wire format] or [open plans].

[what changed]: #what-changed
[install the tools]: README.md#set-up-a-fresh-checkout
[the usual checks]: #the-usual-checks
[PlatformIO]: firmware-build.md#build-rev-6
[change checklist]: ../agent-workflow.md#required-checks
[Run unit tests]: firmware-build.md#run-the-host-tests
[Run the monitor on my computer]: host-integration.md#start-the-monitor
[integration]: host-integration.md#run-the-integration-tests
[Investigate a failure]: host-integration.md#investigate-a-failure
[Build guest programs]: ../../guest/README.md#build-the-guest-software
[Compare both assemblers]: ../../guest/README.md#check-compatibility-with-sjasmplus
[Stage card files]: ../../guest/README.md#stage-an-sd-card
[Build the RomWBW ROM and disk]: romwbw-port.md#build-the-rom-and-disk-image
[Compare staged CP/NET clients with the fork build]: ../agent-workflow.md#test-uncommitted-romwbw-changes
[RomWBW build tools]: romwbw-port.md#build-the-rom-and-disk-image
[Check documentation links]: build-docs.md#check-documentation-changes
[Audit Doxygen]: build-docs.md#audit-conditional-code
[Build the site]: build-docs.md#preview-the-site-locally
[Review a plan]: ../agent-workflow.md#review-and-finish-a-plan
[package check]: host-integration.md#test-a-package-before-copying-it-to-a-card
[verify the manifest]: ci-and-releases.md#verify-a-guest-release
[prepared disposable card]: hardware-validation.md#prepare-the-card
[smoke test]: hardware-validation.md#smoke-test
[Back up and update guests]: hardware-validation.md#update-the-card
[Recover an interrupted card update]: hardware-validation.md#backups-and-recovery
[measurement rules]: ../agent-workflow.md#measure-flash-and-sram
[repeat the workload]: ../agent-workflow.md#compare-timings
[finish the plan]: plans/README.md#finish-and-archive
[source map]: firmware-architecture.md#source-map
[task index]: ../guides/task-index.md
[monitor commands]: ../reference/monitor-commands.md
[guest API]: ../reference/guest-assembly.md
[wire format]: ../reference/dma-and-byte-io.md
[open plans]: plans/README.md
