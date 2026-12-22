# FatFs R0.16 with patch 2

Use the [official patches](https://elm-chan.org/fsw/ff/patches.html) in
order. The archive supplies `ff.c`, `ff.h` and the `ffconf.h` template.
Both patches apply to `ff.c`. The license is in [ff.c](ff.c) and
[ff.h](ff.h).

| Download | SHA-256 |
| --- | --- |
| [ff16.zip](https://elm-chan.org/fsw/ff/arc/ff16.zip) | `99f7dc1f7e095356e4a9e3dbe29959090d8b948afe2bbc5441e52fdf4b85449e` |
| [ff16p1.diff](https://elm-chan.org/fsw/ff/patch/ff16p1.diff) | `7996ddc3135f3d534a8153f7d75d587030e5c8551b003c3b7ee823ffb7fc64bf` |
| [ff16p2.diff](https://elm-chan.org/fsw/ff/patch/ff16p2.diff) | `5cd39f1fc299f0f1dec9fa1ce544dc0bc048b2f6eb3b8161476ed20f9cf1e290` |

## Review the local changes

Download all three files into an empty temporary directory outside the
checkout. Verify their hashes and run these commands there. The two
`sed` edits direct Git to the same filename for both patches.

```sh
set -e
unzip -p ff16.zip source/ff.c | tr -d '\r' > ff.c
for n in 1 2
do
    sed -e '1c--- ff.c' -e '2c+++ ff.c' "ff16p$n.diff" | git apply -p0 --whitespace=nowarn -
done
sha256sum ff.c
unzip -p ff16.zip source/ff.h > ff.h
unzip -p ff16.zip source/ffconf.h > ffconf.h
python3 - <<'PY'
from pathlib import Path
for name in ("ff.c", "ff.h", "ffconf.h"):
    path = Path(name)
    lines = path.read_text().splitlines()
    path.write_text("\n".join(line.expandtabs(4).rstrip() for line in lines).rstrip() + "\n")
PY
```

Before tab expansion, the patched LF version of `ff.c` should have SHA-256
`3c30280ffe2d0fb19a5241d9ed9f20a2c3911c2861652ebf6ad57f74fb369250`.
Compare each resulting file with the copy here using `diff -u`. The
remaining differences implement these project requirements.

- `f_getcwd` reserves space for the terminating NUL when building a FAT
  path. A buffer that fits only the pathname returns `FR_NOT_ENOUGH_CORE`.
- `f_getshortname` looks up an open image name through the shared sector
  window without changing the file position. Directory listings use the
  same short-name decoder.
- `f_sync` keeps the file marked as modified until the flush succeeds.
  Ordinary writes preserve the last access date. Replacing a FAT file
  clears the old creation fraction and access date.
- [ffconf.h](ffconf.h) sets `FF_USE_FASTSEEK` from `FEAT_FASTSEEK` in
  [emulation_config.h](../emulation/emulation_config.h). It defaults to
  on when either disk controller is enabled. All users of `FIL` must see
  the same setting. The configuration and API revision IDs must both
  be `80386`.

Keep the project [disk adapter](diskio.c) and [control codes](diskio.h)
together. The optional `ffsystem.c` and `ffunicode.c` sources did not
change upstream between R0.15 patch 1 and R0.16.
