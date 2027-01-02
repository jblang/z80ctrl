# CI and release packaging

This page is for contributors checking what CI runs on a push or pull request,
and maintainers updating workflows or verifying releases. Automatic Linux CI
lives in the [firmware and docs workflow], while Windows and macOS checks live
in the manual [cross-platform workflow].

## Workflow and script map

| Path | Responsibility |
| --- | --- |
| [ci.yml](../../.github/workflows/ci.yml) | Automatic Linux push/PR checks, release ZIP assembly and testing, and `master` GitHub Pages deployment. |
| [native.yml](../../.github/workflows/native.yml) | Manual (`workflow_dispatch`) and reusable (`workflow_call`) Windows and macOS checks. |
| [changes.py](../../.github/ci/changes.py) and [test_changes.py](../../.github/ci/test_changes.py) | Maps changed Git paths to build, test, and publish outputs. |
| [plan.py](../../.github/ci/plan.py) and [test_plan.py](../../.github/ci/test_plan.py) | Selects tasks against the last successful `master` push, locates reusable artifacts, and builds the `--native` matrix. |
| [edits.py](../../.github/ci/edits.py) and [test_edits.py](../../.github/ci/test_edits.py) | Checks style on changed lines (`--base` in CI) and local agent task scopes (`--start`/`--task`). |
| [package.py](../../.github/ci/package.py) and [test_package.py](../../.github/ci/test_package.py) | Records firmware provenance (`firmware`), assembles `z80ctrl.zip` with `manifest.json` (`create`), and checks extracted files (`verify`). |
| [test_review.py](../../.github/ci/test_review.py) | Unit tests for `docs/review.py`. |

Linux jobs run on `ubuntu-24.04` and `ubuntu-26.04` with pinned tool versions:
Python `3.13`, PlatformIO `6.2.0`, Clang `22`, Doxygen `1.18.0`, and SjASMPlus
`1.21.1` (SHA-256 verified).

## How a push or pull request runs

Every push or pull request to `master` starts with the `plan` job:

1. Runs `python3 -B -m unittest discover -s .github/ci` unconditionally.
2. Runs `edits.py --base "$BASE"` on pull requests and pushes to existing
   branches (when `$BASE` already contains `.github/ci/edits.py`).
3. Runs [planner] (`plan.py`) to compare `HEAD` with the last **successful**
   push to `master`. Failed or superseded runs are skipped so later pushes
   still pick up their changes. The first run—or a force-push that makes the
   baseline unreachable—runs the full suite.

The planner reuses artifacts only when they are unexpired, come from a
successful `master` push (never pull requests or failed runs), and have
unchanged inputs since that run. It rebuilds missing or expired dependencies
as needed.

Selected Linux jobs then fan out in parallel:

- **`components` matrix.** Builds `firmware` (`rev6.hex`, `rev4.hex`, and
  `build.json`), staged `guest` files, and `romwbw` independently.
- **`checks`.** Installs Clang `22` and the AVR headers, then runs
  `pio run -e host -t check -t sanitize` with `Z80CTRL_REQUIRE_AVR_HEADERS=1`.
- **`compare`.** Builds SjASMPlus `1.21.1` and runs `guest-compare` across all
  13 guest binaries.
- **`audit`.** Runs `audit-doxygen` across all firmware profiles.
- **`docs`.** Runs `pio run -e host -t pages`, uploading the `documentation`
  artifact on pushes.
- **`package`.** Assembles or downloads `z80ctrl.zip`, runs
  `package.py verify`, then runs `integration-all` against the extracted
  `sd_card/` twice: default seed `0`, and `Z80CTRL_SUITE=romwbw` at
  `Z80CTRL_SEED=42`.

`ci.yml` sets `concurrency: cancel-in-progress: false` per ref so a new
`master` push will not cancel an in-flight artifact build or Pages deploy.

### Check edits

See the [agent workflow] for local scope and style checks. The [style checks]
cover wrapping and reference links in user guides, assembly indentation and
adaptation fences, and monitor handler names. They check added or replaced
lines in context. Review tone, terminology and examples against the
[documentation style guide] and check code against the [C and assembly
conventions].

You can [revise a published post] without adding a dated note. The docs build
still checks relative links, images and heading fragments. Only the local agent
workflow requires explicit permission to change a post.

## Change selection rules

| Changed input | Work selected |
| --- | --- |
| Workflow or planner (`ci.yml`, `changes.py`, `plan.py`) | Full suite (all components, checks, docs, and package). |
| Markdown guide, asset, or docs scripts (`build_pages.py`, `mkdocs.yml`, `requirements.txt`, `check_links.py`) | Check links and build the site, including the firmware reference. |
| Doxygen configuration or `.dox` files (`docs/audit_doxygen.py` runs `audit` only) | Audit the firmware profiles and build the site. |
| Firmware source or [AVR build flags](../../firmware/avr.ini) | Build Rev 6 and Rev 4, run host tests and sanitizers, audit and build the docs, and test the ZIP (`integration-all` at seeds `0` and `42`) with reused guest and RomWBW artifacts. |
| Unit test (such as `control_mock_test.c`, [test variants](../../firmware/test/host_cases.py), or board test scripts) | Run Linux host checks and sanitizers. |
| Guest assembly, `guest_build.py`, or `host_tools.py` | Compare all 13 binaries with SjASMPlus, stage the guests, and test the updated ZIP. |
| `sd_catalog.py`, `sd_catalog.json`, `guest/sd_card/`, or `guest/assets/` | Stage the guests and test the updated ZIP (`SIMHBOOT.BIN` also triggers `checks` for the floppy mock). |
| `guest/RomWBW` submodule pin or `.gitmodules` | Rebuild **both** staged guests (for `ZSDOS/license.txt` and catalog tools) and RomWBW, then assemble and test the updated ZIP. |
| Integration harness or its [sources and flags](../../firmware/test/integration/build.py) | Retest the existing ZIP (`package.py verify` and `integration-all`). |
| [Package manifest and ZIP script](../../.github/ci/package.py) | Rebuild the firmware component with its build record, assemble the ZIP, and test it. |

Note that `firmware/test/fixtures/z80ops.asm` and
`firmware/test/integration/disasm.py` select `integration` only (not
`test_package`), and `package` sets `Z80CTRL_CARD` (which skips `disasm`).
Disassembler fixture checks therefore run locally or via manual `native.yml`
rather than automatically in `ci.yml`.

Keep AVR flags in `firmware/avr.ini`. Changes to `platformio.ini`,
`firmware/platformio.ini`, [host configuration],
[host.py](../../firmware/scripts/host.py), or
[targets.py](../../firmware/scripts/targets.py) affect all host targets,
including guest assembly and RomWBW builds. When adding build inputs, update
[selection logic] and run `python3 -B -m unittest discover -s .github/ci`.

## Cross-platform checks

Windows and macOS checks live in the [cross-platform workflow] (`native.yml`).
They run on manual `workflow_dispatch`—filtered by `os` (`all`,
`windows-latest`, `macos-latest`) and `task` (`all`, `firmware`, `checks`,
`guest`, `integration`, `romwbw`)—or via `workflow_call`, rather than
automatically on every push or pull request.

- **macOS specifics.** Skips the `firmware` task (covered on Linux and
  Windows). The macOS RomWBW checkout uses a path without spaces (`z80ctrl`)
  because some upstream Makefiles expand paths without quoting them; all other
  cross-platform jobs use `z80ctrl checkout`.
- **Guest task checks.** Beyond building guests and `mtools`, the `guest` job
  verifies incremental rebuilds (a no-op preserves all 13 mtimes; editing
  `guest/test/test_fixture.asm` rebuilds only `bdostest.com` and `cpntest.prg`; editing
  `guest/lib/z80ctrl.asm` rebuilds everything except `cpmtest.com` and `zsdos.bin`) and
  confirms that damaged `z80asm`/`mtools` archives fail with `SHA-256 mismatch`.

## Publish to GitHub Pages

When the site or [release package] changes, Pages assembly combines the built
documentation with a tested ZIP, reusing any component or package artifact
from `master` whose inputs have not changed.

```mermaid
flowchart LR
    accTitle: Artifacts and checks for a master push to GitHub Pages
    subgraph inputs["Components (built or reused from master)"]
        fw(["Rev 6 + Rev 4 HEX"])
        guest(["Staged guest files"])
        rom(["RomWBW ROM + combo disk"])
    end
    fw & guest & rom --> zip[("z80ctrl.zip")]
    zip --> test["Verify manifest &<br/>boot extracted sd_card/"]
    test -->|"Tested or reused ZIP"| pages["Assemble Pages<br/>(ZIP in downloads/)"]
    docs(["Built docs + Doxygen"]) --> pages
    pages --> deploy(["Deploy Pages<br/>(master only)"])
    checks["Selected checks:<br/>host + sanitizers, guest compare, Doxygen audit"] -.->|"Must pass"| deploy
```

The package test verifies the extracted files against the manifest, then
boots clients from the extracted card files. Pages puts that same ZIP in
`downloads/`. Pull requests never deploy.

To enable deployment in the repository, set **Settings → Pages → Build and
deployment → Source** to **GitHub Actions**. Under **Settings → Environments
→ github-pages**, allow `master` under **Deployment branches and tags**.

## Identify a package

Keep the top-level `manifest.json` (schema version `1`) with the downloaded
ZIP. Use these fields to identify the build and check the files.

- `schema_version`, currently `1`.
- `checkout_revision` and `romwbw_revision`, the parent assembly revision
  and the RomWBW pin.
- `firmware_build`, the firmware-producing revision, AVR compiler,
  PlatformIO version and installed packages, Rev 6 and Rev 4 build
  configurations (`rev6_settings`, `rev4_settings`), and both firmware HEX
  digests (`rev6_hex_sha256`, `rev4_hex_sha256`).
- `ci_run_id` and `ci_run_attempt`, plus `component_runs` identifying the
  Actions runs that supplied firmware, guests and RomWBW. A reused firmware
  record can have an earlier parent revision because its build inputs
  stayed the same. A guide-only deployment can reuse the entire ZIP.
- `sha256`, the SHA-256 digests of every firmware and card payload file.
  Six non-empty files are always required: `firmware/rev6.hex`,
  `firmware/rev4.hex`, `sd_card/romwbw/source.txt`,
  `sd_card/romwbw/romwbw.rom`, `sd_card/romwbw/simh.rom`, and
  `sd_card/romwbw/hd0.img`.

[package.py](../../.github/ci/package.py) provides three subcommands:
`firmware` (writes `build.json`), `create` (assembles the ZIP and manifest),
and `verify` (checks extracted files against the manifest and RomWBW pin).

The local [package check] writes the same manifest inside its ZIP. Its `dirty`
flags indicate local changes in the assembly checkout and firmware build, and
the CI run fields are empty when built outside Actions. Keep the original patch
and the adjacent `build.json` to identify a dirty build precisely. A published
CI package requires clean checkouts.

When reporting a problem, include the manifest or its revisions, firmware
digest and run ID. You can also keep an older ZIP for rollback together with
the matching guest software and disk backup.

## Verify a guest release

Start with a fresh recursive checkout of the release revision. Check that
the RomWBW pin can be fetched and matches the revision in the extracted
card's `romwbw/source.txt`. For a ZIP with a manifest, verify every extracted
file before changing it. From the matching checkout, replace `EXTRACTED`
with the directory containing `manifest.json`.

```sh
python3 -B .github/ci/package.py verify EXTRACTED --current-revision
```

The current-revision option checks the parent assembly revision. CI can
retest an older ZIP against an updated integration harness when the package
inputs are unchanged. In that case omit the option. Compare the following
files with the build outputs before booting a writable copy.

| In the ZIP under `sd_card/` | Compare with |
| --- | --- |
| `zsdos.bin` | `guest/build/platformio/zsdos.bin` |
| `autoexec.z8c`, `tools/`, `dev/`, `docs/readme.txt` | Staged from `guest/sd_card/` and `guest/RomWBW` via `firmware/scripts/sd_catalog.json` |
| `docs/licenses.txt` | Generated from `firmware/scripts/sd_catalog.json` |
| `simh/cpm2.dsk` and `app.dsk` | Matching files in `guest/assets/` from Peter Schorn’s [CP/M 2.2 archive] |
| `simh/cpm3.dsk` | `guest/assets/CPM3.DSK` ([regenerate the disk](guest-build.md#regenerate-the-packaged-cpm-3-disk)) |
| `simh/i.dsk`–`l.dsk` | Four empty 8 MiB disks filled with `E5h` by the staging target |
| `docs/zsdos/zsdos.asm` and `license.txt` | `guest/zsdos.asm` and `guest/RomWBW/Source/ZSDOS/license.txt` |
| `romwbw/romwbw.rom`, `simh.rom`, and `hd0.img` | `RCZ80_z80ctrl_ram.rom`, `SBC_simh_z80ctrl.rom`, and `hd1k_combo.img` in `guest/RomWBW/Binary/` |

For a [requester change], rebuild incrementally after changing SNIOS. Compare
user 0's `SNIOS.SPR` on slice 0 and `NDOS3.COM` on slice 3 with the rebuilt
clients and the matching [user 4 libraries] (or run
`python3 -B docs/review.py clients`; see [test uncommitted RomWBW changes]).
Test the [extracted package] with `integration-all`. The two share cases read
a file through the clients installed on the disk.

[CP/M 2.2 archive]: https://schorn.ch/cpm/zip/cpm2.zip
[firmware and docs workflow]: ../../.github/workflows/ci.yml
[selection logic]: ../../.github/ci/changes.py
[cross-platform workflow]: ../../.github/workflows/native.yml
[host configuration]: ../../firmware/host.ini
[planner]: ../../.github/ci/plan.py
[agent workflow]: agent-workflow.md#limit-a-task-to-specific-files
[style checks]: ../check_style.py
[documentation style guide]: style-guide.md
[C and assembly conventions]: coding-style.md
[revise a published post]: build-docs.md#publish-a-blog-post
[release package]: ../../README.md#latest-development-build
[package check]: verifying-changes.md#test-the-package-and-board
[requester change]: romwbw-port.md#verify-a-change
[user 4 libraries]: romwbw-port.md#cpnet-client-archives
[test uncommitted RomWBW changes]:
  verifying-changes.md#test-uncommitted-romwbw-changes
[extracted package]:
  host-integration.md#test-a-package-before-copying-it-to-a-card
