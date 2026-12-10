# Disassembler follow-up

Future work is needed to review the Z80 disassembler. The Doxygen review
identified a likely indexed-displacement formatting defect. A broader code
review is deferred.

## Known observation

In [disasm.c](../../firmware/lib/util/disasm.c), `operand()` emits an IX/IY
displacement only when `offset >= 0`. Negative displacements therefore appear
to lose their suffix. `disasm_ctx()` also initializes `offset` to `-1` for
an omitted displacement, so a fix must distinguish absence from a real
negative offset. Preserve bare indirect operands such as `jp (ix)`.

The existing [host test](../../firmware/test/disasm_mock_test.c) covers
`bit 0, (ix+5)` and repeated prefixes, but has no negative-offset case.

## Later review

- Confirm the defect for ordinary indexed instructions and DD/FD-CB forms.
- Represent displacement presence separately from its signed value, then
  update formatting and the corresponding docstring.
- Add focused cases for IX and IY offsets `-128`, `-1`, `0`, and `127`, plus
  bare indirect jumps. Check output, byte consumption, and termination.
- During the broader review, examine prefix handling, operand substitution,
  and buffer bounds. These areas have not received a fresh correctness audit.

Validate the eventual fix with `pio run -e rev6` and
`python3 firmware/test/run_host_tests.py` from the repository root.
