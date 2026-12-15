# iOS 27 boots on the Xiaomi 17 Pro Max — the two bugs that stopped it (2026-12-14 ~08:00 CST)

## It runs

Menu → iOS → the lock screen / setup comes up, touch works. The system was set up with the repository
as it stood at commit `fcf234a` plus the two local changes below.

## Bug 1 — the boot menu only ever found a 64 GB DSU (this is why iOS never got its system)

`arch/arm64/boot/src/dsu_extents.c` had `#define DSU_MAX_EXTENTS 4096`, and
`dsu_parse()` rejects a partition whose extent count is larger (`n > DSU_MAX_EXTENTS`). Android's
libfiemap gives a **128 GB** DSU **8355** extents (16 MiB each), so the parse failed, `dsu_find()` printed

```
dsu: no lp_metadata with a system_gsi in the metadata partition
```

and the loader fell back to the 19 MB resident image as the root (`rd=md0`), which has no
`/sbin/launchd` — the kernel printed `$ exec /sbin/launchd.darwin` / `No such file or directory` and then
halted cleanly at 52 s. The `lp_metadata` on the phone was fine all along: a 4096-aligned copy is at
offset 0x1834000 of the `metadata` partition, `system_gsi` 128 000 000 000 bytes in 8355 extents, 8734
extents in the table.

A 64 GB DSU is 4000 extents and fits under 4096 — that is why this never showed up on the maintainer's
phone. Fix: raise the limit (here to 65536, 1 MB of BSS; 256 GB needs ~16710).

## Bug 2 — the panel's 120 Hz switch stops the scan-out on this phone

`fb_hz` defaults to 120: the display driver sends the panel's 120 Hz timing switch at the start. In the
kernel log:

```
backlight: panel: interface (before 120 Hz): 120 frames in 1000 ms = 120 Hz
backlight: panel: to 120 Hz: 13 of 13 commands sent
backlight: panel: interface (after 120 Hz): 0 frames in 1000 ms = 0 Hz
```

After the switch the panel receives nothing: the screen keeps showing the last frame (the Apple logo the
loader drew) while SpringBoard is running — touch and haptics answer, the UI is simply never scanned out.

Setting **`fb_hz=60`** (which by the boot-args doc "leaves the panel as UEFI left it") makes the picture
come up. On this unit the phone is HyperOS `OS3.0.318.0.WPBCNXM`, one build older than the guide's
`319`, so the panel's timing-switch sequence may differ from the maintainer's phone.

## What the working configuration is

```
BOOT_ARGS_EXTRA=fb_hz=60
```

in `ios-hyper.conf`; `DSU_MAX_EXTENTS 65536` in `arch/arm64/boot/src/dsu_extents.c`; everything else as
the repository has it at `fcf234a`. Slot b holds the resulting `boot_b-avb.img`
(sha256 `8744e702…`), the DSU is 128 GB, installed + disabled, untouched since `install-system.sh`.

## Things still open (from the README's "not yet", now testable)

- 60 Hz only, and it looks it; the 120 Hz path is the bug above.
- App Store / iCloud need the `enrollment.snapshot` from an Apple-silicon Mac (guide step 8).
- The rest of the "What works" list has not been tried on this phone yet (calls, cameras, Face ID,
  Wi-Fi, Bluetooth, rear display, …).

## Files

- `logs/crash-log.txt` — the 25 s run's full log (4321 lines): the `dsu:` line at 52, launchd at 1593,
  the backlight/120 Hz lines at 322–437, backboardd's selector calls at 3915+.
- `dumps` — `metadata.img` (64 MB, read only) and `lp_metadata.bin` (214 056 bytes).
