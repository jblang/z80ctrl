# Documentation builds

This page is for anyone editing the docs or the site that publishes them. It
covers checking links, previewing the site, adding pages, publishing blog
posts and generating the firmware reference. For organization and wording,
follow the [documentation style guide].

## Check documentation changes

Run `pio run -e host -t check-links` from the repository root. This check
also runs before `pages`. For a standalone check with only Python and Git,
run `python3 docs/check_links.py`. Both commands check relative links,
images and heading fragments in Markdown files and extensionless READMEs.
Check external links separately.
Verify changed examples with the equipment and inputs they specify.

## Preview the site locally

Run these commands from the repository root. Put Doxygen 1.18.0 on your PATH
and install the [documentation dependencies] in the Python environment that
runs PlatformIO. Use Python 3.11.5 or newer. Replace `python` below with the
Python executable listed by `pio system info`.

```sh
python -m pip install -r docs/requirements.txt
pio run -e host -t pages
python -m http.server 8000 --bind 127.0.0.1 --directory firmware/.pio/build/host/pages
```

On Windows, use `host-win` in both the build command and the server path. Open
[the local preview] to use search. Press Ctrl+C to stop the server. Rerun the
Pages target after an edit, then refresh the browser. The [deployment workflow]
adds the release ZIP when it publishes the site.

## Add pages to the site

Use the [style guide] to decide where a new page belongs. The [Pages build]
stages tracked Markdown, extensionless READMEs, assets and a fresh Doxygen
reference. It runs MkDocs NG in strict mode and points source links to the Git
revision being built. Include new pages and assets in the Git index or [preview
them before staging]. Edit [`docs/mkdocs.yml`] to add a page to the menus.
Search also indexes Markdown pages outside the menus, except for article
drafts. When adding or completing a plan, update its entry in the Development
sidebar along with the [open] and [completed] plan indexes.

To include a guide in Getting Started, use its source path with
`docs/getting-started/` in place of `docs/` in that menu. The build renders
the same Markdown with the Getting Started sidebar. Keep the guide's
ordinary path in Guides for direct links and search results.

### Preview new pages before staging

The standalone link check sees untracked pages too. Run it and the
[task scope check] before staging. If you need a strict site build before
the user has authorized staging, create a temporary Git index for the
preview. Use the same Python and Doxygen as for a normal Pages build.

In a POSIX shell from the repository root, replace `NEWPAGE` with the
actual new page path and list any new assets and pages to include.

```sh
(
    set -e
    mkdir -p scratch
    preview=$(mktemp -d "$PWD/scratch/pages-XXXXXX")
    cp "$(git rev-parse --git-path index)" "$preview/index"
    mkdir "$preview/objects"
    objects=$(git rev-parse --path-format=absolute --git-path objects)
    export GIT_INDEX_FILE="$preview/index"
    export GIT_OBJECT_DIRECTORY="$preview/objects"
    export GIT_ALTERNATE_OBJECT_DIRECTORIES="$objects"
    git -c core.splitIndex=false add -N -- NEWPAGE
    python -B docs/build_pages.py "$preview/site"
    printf 'Preview in %s/site\n' "$preview"
)
```

Open `site/index.html` under the preview directory. This copies the real
index and records only the new path names in the copy. Temporary Git
objects also stay in the preview directory. The builder reads file
contents from the working tree. If a tracked path was deleted or moved
away, run `git update-index --remove -- OLDPATH` in the subshell before
building to remove its missing old path from the copy. A plan check can
use the same subshell. The subshell keeps the preview settings local, so
run the edit checker outside it with the real index. If the temporary
index or build tools are unavailable, report the strict build as pending
and repeat the build when the new files are staged.

## Publish a blog post

Write and revise the article in `docs/drafts/`. Tracked drafts stay out
of the blog archive, sidebar and site search. Anyone with the direct URL
can still read a draft once the site rebuilds.

When the article is ready to publish, make these changes together.

1. Move the draft to `docs/blog/YYYY-MM-DD-title.md`. Use the actual
   publication date in the filename and byline. A future date won't delay
   publication.
2. Add the date and linked title to the [blog archive], newest first. Update
   links to the old draft and check images and links from the new location. The
   build generates the sidebar from filenames.
3. [Check the links] and commit the move, archive entry, assets and link
   changes together.

Once the commit reaches `master` by push or merge, the [Pages workflow]
rebuilds and deploys the site automatically after the required checks pass.
There is no separate publishing step.

To revise a published post, edit it in `docs/blog/`, check the links and push
the changes. If you ask a [coding agent] to make the edit, specify the post and
the changes you want.

## Generate the firmware reference

From the repository root, run `doxygen firmware/Doxyfile` with Doxygen
1.18.0 and open `firmware/.doxygen/html/index.html`. The reference uses the
stock Rev 6 preprocessor configuration and writes the symbol index to
`firmware/.doxygen/xml/index.xml`. Start with **Monitor** to follow a
command from startup to its handler, or **Z80 bus and memory** to follow
a /WAIT request into **Emulated devices**. File pages link to the source.

### Audit conditional code

From the repository root, run the [Doxygen audit] with Doxygen 1.18.0 on your
PATH. Use `host-win` in place of `host` on Windows for all documentation
targets.

```sh
pio run -e host -t audit-doxygen
```

Each run prints a new directory under `firmware/.doxygen/audit-*/`. The
subdirectories contain HTML, XML, a preprocessor trace in `preprocessor.log`,
and any Doxygen warnings in `warnings.log`. Open the stock home page to follow
repository guide links, which are relative to the default HTML output
directory.

| Audit directory | Configuration and checks |
| --- | --- |
| `rev6` | Stock ATmega1284P build with DS1302. Checks the Rev 5/6 WAIT expression, classic SPI, generated UART, timer and ACIA handlers, SD write and ioctl, and ZMODEM commands. Checks the five groups, source links, and search index. |
| `rev4` | Classic Rev 3/4 WAIT expression and I/O expander paths for SD card detection and power. |
| `avr128db64` | AVR library and chip select files only. Checks SPI0, GPIO latch access, chip selects, and the UART and timer interrupt vectors. |
| `ds1306` | Rev 6 with DS1306 in place of DS1302. Checks the RTC burst routines linked from the declarations, the `date` command and RTC access in the calendar adapter. |
| `optional` | Rev 6 with `FEAT_BENCHMARK`, `FEAT_SST_FLASH`, `FEAT_DEBUG_BDOS`, and `FEAT_XYMODEM`. Checks autodetected banking, optional commands, 1 KiB XMODEM transmit, timer interrupts and flash write. |
| `minimal` | Rev 6 with banking, RTC, video, sound, MSX keyboard, RomWBW, the SIMH pseudo-device, both disk controllers, standalone BDOS and CP/NET disabled. Checks that the corresponding commands and implementations are absent. |
| `host` | Host versions of the atomic and program-memory headers, with `__AVR__` undefined. |

All five full-firmware profiles check native FAT and ACIA handlers.
With emulation features enabled, the audit also checks BDOS dispatch,
FEh commands and their helpers, image mounts, 88-DISK and both HDSK
geometries. The stock profile checks links on each emulation file page.

These profiles compare the ordered debugger (`z80.h`) and
Intel HEX result (`ihex.c`) enum values against the source and check their
descriptions in HTML. They inspect Doxygen's preprocessor trace for conditional
paths (`iorq_dispatch`, `iorq_survey`, `mem_detect`, `mem_bank`, RTC/flash, and
CLI guards). Every profile checks its input-file inventory and reports
warnings.

[task scope check]: agent-workflow.md#limit-a-task-to-specific-files
[documentation style guide]: style-guide.md
[documentation dependencies]: ../requirements.txt
[the local preview]: http://127.0.0.1:8000/
[deployment workflow]: ci-and-releases.md#publish-to-github-pages
[style guide]: style-guide.md#choose-a-home-for-the-information
[Pages build]: ../build_pages.py
[preview them before staging]: #preview-new-pages-before-staging
[`docs/mkdocs.yml`]: ../mkdocs.yml
[open]: plans/README.md
[completed]: plans/complete/README.md
[blog archive]: ../blog/README.md
[Check the links]: #check-documentation-changes
[Pages workflow]: ci-and-releases.md#publish-to-github-pages
[coding agent]: agent-workflow.md#limit-a-task-to-specific-files
[Doxygen audit]: ../audit_doxygen.py
