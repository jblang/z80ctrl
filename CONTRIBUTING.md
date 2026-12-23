# Contributing to z80ctrl

You can help by reporting a problem or submitting a fix. For setup and
hardware questions, use [retro-comp].

## Report a problem

If you can reproduce the problem, search [GitHub issues] and open one if you
don't find it. Include the following where applicable.

- Board and memory revision, or host operating system and compiler.
- Firmware and guest versions, parent and RomWBW Git revisions, local build
  flags, or the downloaded package's `manifest.json` if present. See
  [CI and release packaging] for the build record and file hashes.
- Monitor `survey` and `about features` output, the shortest command sequence
  that reproduces the problem, and the expected and actual result.
- Relevant console output, failing test logs and disposable test inputs.

## Submit a change

1. Fork the repository, [set up a checkout] and create a branch.
2. Use the [source map] to find the code and follow the [coding conventions].
   Update the relevant guides and tests. If you change the interface between
   the firmware and guest programs, change both together.
3. Run the [checks for affected paths].
4. Open a [pull request] against `master`. Include the results and any checks
   you couldn't run.

For changes in RomWBW, follow the [release procedure][CI and release packaging]
so a reviewer can fetch the pinned fork commit.

[retro-comp]: https://groups.google.com/g/retro-comp
[GitHub issues]: https://github.com/jblang/z80ctrl/issues
[CI and release packaging]: docs/developer/ci-and-releases.md
[set up a checkout]: docs/developer/README.md#set-up-a-fresh-checkout
[source map]: docs/developer/firmware-architecture.md#source-map
[coding conventions]: docs/developer/coding-style.md
[checks for affected paths]: docs/developer/verifying-changes.md#required-checks
[pull request]: https://github.com/jblang/z80ctrl/pulls
