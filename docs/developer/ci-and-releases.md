# CI and release packaging

When you push to `master` or open a pull request to it, the [firmware and docs
workflow] works out which jobs to run. It compares your checkout with the last
successful push to the branch. That way, if the previous run failed or another
push overtook it, the next run still picks up those changes. The first run uses
the full suite, as does a change to the main workflow or its [selection logic].

On Linux, the Rev 6 firmware, staged guest files and RomWBW can all build in
parallel. Windows and macOS checks live in the separate [cross-platform
workflow] and run on manual dispatch (with optional platform and task filters)
rather than automatically on every push or pull request. The macOS RomWBW
checkout uses a path without spaces (`z80ctrl`) because some upstream Makefiles
expand paths without quoting them; the other cross-platform jobs use a checkout
with spaces in its path.

| Changed input | Work selected |
| --- | --- |
| Markdown guide | Check links and build the site, including the firmware reference. |
| Doxygen configuration | Audit the firmware profiles and build the site. |
| Firmware source or [AVR build flags](../../firmware/avr.ini) | Build Rev 6, run host and integration checks, audit and build the docs, and test the ZIP with existing guest and RomWBW artifacts. |
| Unit test such as `control_mock_test.c` or [test variants](../../firmware/test/host_cases.py) | Run Linux host checks and sanitizers. |
| Guest assembly | Compare all 13 binaries with SjASMPlus, stage the guests and test the updated ZIP. |
| Integration harness or its [sources and flags](../../firmware/test/integration/build.py) | Retest the existing ZIP. |
| [Package manifest and ZIP script](../../.github/ci/package.py) | Rebuild the firmware component with its build record, assemble the ZIP and test it. |

Keep AVR flags in `firmware/avr.ini`. Changes to either `platformio.ini` or the
[host configuration] affect all host targets, including guest assembly and
RomWBW builds.

The [planner] reuses artifacts from successful `master` pushes only when their
inputs still match. It rebuilds missing or expired dependencies as needed. When
adding build inputs, update the selection rules and run
`python3 -B -m unittest discover -s .github/ci`.

## Check edits

Before selecting build jobs, CI runs the [edit checker] against the pull
request base or the previous tip of an existing branch. See the [agent
workflow] for local scope and style checks.

The [style checks] cover wrapping and reference links in user guides, assembly
indentation and adaptation fences, and monitor handler names. They check added
or replaced lines in context. Review tone, terminology and examples against the
[documentation style guide] and check code against the [C and assembly
conventions].

You can [revise a published post] without adding a dated note. The docs build
still checks relative links, images and heading fragments. Only the local agent
workflow requires explicit permission to change a post.

## Publish to GitHub Pages

When the site or [Rev 6 package] changes, Pages assembly needs both the
documentation and the tested ZIP. On a guide-only edit it can reuse the
previous ZIP. On a guest assembly edit it can reuse the firmware, RomWBW and
the built documentation.

```mermaid
flowchart TD
    accTitle: Artifacts and checks for a master push to GitHub Pages
    fw["Rev 6 firmware.hex"] --> zip["z80ctrl-rev6.zip"]
    guest["Staged guest files"] --> zip
    rom["RomWBW ROM and combo disk"] --> zip
    zip --> test["Extract ZIP and test sd_card/"]
    test -->|Tested ZIP| pages["Assemble Pages site"]
    docs["Built documentation"] --> pages
    pages --> deploy["Deploy Pages"]
    checks["Host tests and sanitizers,<br/>guest comparison, Doxygen audit"] -.->|When selected| deploy
```

The package test verifies the extracted files against the manifest, then
boots clients from the extracted card files. Pages puts that same ZIP in
`downloads/`. Pull requests never deploy.

To enable deployment in the repository, set **Settings → Pages → Build and
deployment → Source** to **GitHub Actions**. Under **Settings → Environments
→ github-pages**, allow `master` under **Deployment branches and tags**.

## Identify a package

Keep the top-level `manifest.json` with the downloaded ZIP. Use these
fields to identify the build and check the files.

- `checkout_revision` and `romwbw_revision`, the parent assembly revision
  and the RomWBW pin.
- `firmware_build`, the firmware-producing revision, AVR compiler,
  PlatformIO version and installed packages, Rev 6 build configuration,
  and firmware HEX digest.
- `ci_run_id` and `ci_run_attempt`, plus `component_runs` identifying the
  Actions runs that supplied firmware, guests and RomWBW. A reused firmware
  record can have an earlier parent revision because its build inputs
  stayed the same. A guide-only deployment can reuse the entire ZIP.
- `sha256`, the SHA-256 digests of every firmware and card payload file.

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
| `SIMH/CPM2.DSK`, `APP.DSK`, `I.DSK`, `APPLEIICPM.DSK` and `128SSSD.IMD` | Matching files in `guest/assets/` from Peter Schorn’s [CP/M 2.2 archive] |
| `SIMH/CPM3.DSK` | `guest/assets/CPM3.DSK` ([regenerate the disk](guest-build.md#regenerate-the-packaged-cpm-3-disk)) |
| `SIMH/HD.DSK` | An empty 8 MiB disk filled with `E5h` by the staging target |
| `ZSDOS/SOURCE/ZSDOS.ASM` and `LICENSE.TXT` | `guest/zsdos.asm` and `guest/RomWBW/Source/ZSDOS/license.txt` |
| `romwbw/romwbw.rom` and `hd0.img` | `RCZ80_z80ctrl_ram.rom` and `hd1k_combo.img` in `guest/RomWBW/Binary/` |

For a [requester change], rebuild incrementally after changing SNIOS. Compare
user 0's `SNIOS.SPR` on slice 0 and `NDOS3.COM` on slice 3 with the rebuilt
clients and the matching [user 4 libraries]. Test the [extracted package] with
`integration-all`. The two share cases read a file through the clients
installed on the disk.

[CP/M 2.2 archive]: https://schorn.ch/cpm/zip/cpm2.zip
[firmware and docs workflow]: ../../.github/workflows/ci.yml
[selection logic]: ../../.github/ci/changes.py
[cross-platform workflow]: ../../.github/workflows/native.yml
[host configuration]: ../../firmware/host.ini
[planner]: ../../.github/ci/plan.py
[edit checker]: ../../.github/ci/edits.py
[agent workflow]: agent-workflow.md#limit-a-task-to-specific-files
[style checks]: ../check_style.py
[documentation style guide]: style-guide.md
[C and assembly conventions]: coding-style.md
[revise a published post]: build-docs.md#publish-a-blog-post
[Rev 6 package]: ../../README.md#latest-development-build
[package check]: verifying-changes.md#test-the-package-and-board
[requester change]: romwbw-port.md#verify-a-change
[user 4 libraries]: romwbw-port.md#cpnet-client-archives
[extracted package]:
  host-integration.md#test-a-package-before-copying-it-to-a-card
