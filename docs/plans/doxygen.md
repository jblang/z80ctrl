# Firmware Doxygen reference

Complete the generated API reference for the first-party firmware. The
pilot uses Doxygen 1.18.0 and the classic Rev 6 preprocessor settings.
It produces HTML and XML. Undocumented symbols and inactive board-specific
code still need review.

1. From the repository root, run `doxygen firmware/Doxyfile`. Inspect the
   warnings and open `firmware/.doxygen/html/index.html`. Check that the
   monitor, bus, guest services, and peripheral groups lead to their
   source. Keep vendored FatFs sources, mocks, and build products out of
   the input.
2. Inspect the rendered entries for `get_haltmask()`,
   `mem_stream_from_file()`, and `channel_mailbox_t`. Audit the other
   modules using the generated symbol list and warnings. Document public
   interfaces in their owning headers. Explain private callbacks, helpers,
   and ISRs at their definitions where their contracts matter. Check
   packed field layouts, return values, buffer ownership, and required
   bus and interrupt state against the implementation.
3. Check coverage of the AVR128DB64 backend, Rev 3/4 bus code, alternate
   RTCs, and optional commands under the applicable preprocessor settings.
   Inspect representative rendered entries from each configuration.
4. Verify the generated navigation and source links from a clean build.
   Put the tested command, Doxygen version, output path, and configuration
   coverage in the [developer guide](../guides/developer.md).
