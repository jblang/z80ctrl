# CI and release packaging

When you push to `platformio` or open a pull request to it, the
[firmware and docs workflow](../../.github/workflows/ci.yml) works out
which jobs to run. It compares your checkout with the last successful
push to the branch. That way, if the previous run failed or another
push overtook it, the next run still picks up those changes. The
first run uses the full suite, as does a change to the main workflow
or its [selection logic](../../.github/ci/changes.py).

On Linux, the Rev 6 firmware, staged guest files and RomWBW can all
build in parallel. Windows and macOS also build and boot RomWBW with
their own tools. The macOS RomWBW checkout uses a path without spaces
because some upstream Makefiles expand paths without quoting them. The
other cross-platform jobs use a checkout with spaces in its path.

| Changed input | Work selected |
| --- | --- |
| Markdown guide | Check links and build the site, including the firmware reference. |
| Doxygen configuration | Audit the firmware profiles and build the site. |
| Firmware source or [AVR build flags](../../firmware/avr.ini) | Build Rev 6, run host and integration checks, audit and build the docs, and test the ZIP with existing guest and RomWBW artifacts. |
| Unit test such as `dma_mock_test.c` or [test variants](../../firmware/test/host_cases.py) | Run host checks on all three platforms and Linux sanitizers. |
| Guest assembly | Compare all 13 binaries with SjASMPlus, stage the guests, run native checks and test the updated ZIP. |
| Integration harness or its [sources and flags](../../firmware/test/integration/build.py) | Run the affected native tests and retest the existing ZIP. |

Keep AVR flags in `firmware/avr.ini`. Changes to either `platformio.ini`
or the [host configuration](../../firmware/host.ini) affect all host
targets, including guest assembly and RomWBW builds.

The [planner](../../.github/ci/plan.py) reuses artifacts from successful
`platformio` pushes only when their inputs still match. It rebuilds missing
or expired dependencies as needed. When adding build inputs, update the
selection rules and run `python3 -B -m unittest discover -s .github/ci`.

## Check edits

Before selecting build jobs, CI runs the [edit checker](../../.github/ci/edits.py)
against the pull request base or the previous tip of an existing branch.
See the [agent workflow](agent-workflow.md#limit-a-task-to-specific-files)
for local scope and style checks.

The [style checks](../check_style.py) cover wrapping and reference links in
user guides, assembly indentation and adaptation fences, and monitor handler
names. They check added or replaced lines in context. Review tone, terminology
and examples against the [documentation style guide](style-guide.md) and
check code against the [C and assembly conventions](coding-style.md).

After the date in a post's filename, the checker rejects deletion, renaming
and changes to the article. For a broken link, replace the destination and
add a paragraph such as `*Updated: 2026-12-15 Fixed the moved CP/NET link.*`
after the last paragraph or update and before any reference definitions.
The checker tests local targets in the resulting checkout. Verify external
links separately. CI uses the Chicago calendar date.

## Publish to GitHub Pages

When the site or [Rev 6 package](../../README.md#latest-development-build) changes, Pages
assembly needs both the documentation and the tested ZIP. On a guide-only
edit it can reuse the previous ZIP. On a guest assembly edit it can reuse
the firmware, RomWBW and the built documentation.

```mermaid
flowchart TD
    accTitle: Artifacts and checks for a platformio push to GitHub Pages
    fw["Rev 6 firmware.hex"] --> zip["z80ctrl-rev6.zip"]
    guest["Staged guest files"] --> zip
    rom["RomWBW ROM and combo disk"] --> zip
    zip --> test["Extract ZIP and test sd_card/"]
    test -->|Tested ZIP| pages["Assemble Pages site"]
    docs["Built documentation"] --> pages
    pages --> deploy["Deploy Pages"]
    checks["Host tests and sanitizers,<br/>guest comparison, Doxygen audit"] -.->|When selected| deploy
```

The package test boots clients from the extracted card files. Pages puts
that same ZIP in `downloads/`. Windows and macOS checks run independently.
A failure on either platform still fails the workflow but does not block
publication. Pull requests never deploy.

To enable deployment in the repository, set **Settings → Pages → Build and
deployment → Source** to **GitHub Actions**. Under **Settings → Environments
→ github-pages**, allow `platformio` under **Deployment branches and tags**.

## Verify a guest release

Start with a fresh recursive checkout of the release revision. Check that
the RomWBW pin can be fetched and matches the revision in the extracted
card's `romwbw/source.txt`. Compare the following files with the build
outputs before booting a writable copy.

| In the ZIP under `sd_card/` | Compare with |
| --- | --- |
| `zsdos.bin` | `guest/build/platformio/zsdos.bin` |
| `ZSDOS/SOURCE/ZSDOS.ASM` and `LICENSE.TXT` | `guest/zsdos.asm` and `guest/RomWBW/Source/ZSDOS/license.txt` |
| `romwbw/romwbw.rom` and `hd0.img` | `RCZ80_z80ctrl_ram.rom` and `hd1k_combo.img` in `guest/RomWBW/Binary/` |

For a [requester change](romwbw-port.md#verify-a-change), rebuild
incrementally after changing SNIOS. Compare user 0's `SNIOS.SPR` on slice 0
and `NDOS3.COM` on slice 3 with the rebuilt clients and the matching
[user 4 libraries](romwbw-port.md#cpnet-client-archives). Test the
[extracted package](host-integration.md#test-a-package-before-copying-it-to-a-card)
with `integration-all`. The two share cases read a file through the clients
installed on the disk.
