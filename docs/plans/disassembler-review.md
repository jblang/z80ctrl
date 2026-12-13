# Disassembler follow-up

Fix indexed-displacement formatting first. Review the rest of the decoder
separately.

## Reproduced on the host

At `828a0df`, a direct call to `disasm_ctx()` consumed the correct number
of bytes in each case.

| Input (hex) | Current output | Expected output |
| --- | --- | --- |
| `DD 7E FF` | `ld a, (ix)` | `ld a, (ix-1)` |
| `FD CB 80 46` | `bit 0, (iy)` | `bit 0, (iy-128)` |
| `DD E9` | `jp (ix)` | `jp (ix)` |

In [disasm.c](../../firmware/lib/util/disasm.c), `operand()` emits an IX/IY
displacement only when `offset >= 0`. `disasm_ctx()` initializes `offset` to `-1` for
an omitted displacement, so a fix must distinguish absence from a real
negative offset. Preserve bare indirect operands such as `jp (ix)`.

The existing [host test](../../firmware/test/disasm_mock_test.c) covers
`bit 0, (ix+5)` and repeated prefixes, but has no negative-offset case.

## Next steps

- Turn the examples above into host regressions for ordinary and DD/FD-CB forms.
- Represent displacement presence separately from its signed value, then
  update formatting and the corresponding docstring.
- Add focused cases for IX and IY offsets `-128`, `-1`, `0`, and `127`, plus
  bare indirect jumps. Check output, byte consumption, and termination.
- During the broader review, examine prefix handling, operand substitution,
  and buffer bounds. These areas have not received a fresh correctness audit.

Validate the eventual fix with `pio run -e rev6` and
`pio run -e host -t check` from the repository root.
