# After 9c8fb3d: Shut Down works, and the run's whole log comes back (2026-12-14 21:10 CST)

## Verified

- **iOS Shut Down now really switches the phone off** (tester: "确实真的关机了"); power-on → menu → HyperOS works.
- **Log retrieval while iOS runs, now possible**: shutdown returns to the loader (reason 3, `kernel_power_off`), the loader
  flushes the run's log to slot b at 93 MiB (`IOSHLOG2`). Read from HyperOS with the usual
  `dd if=/dev/block/by-name/boot_b bs=1048576 skip=93 count=2`. This run's log: **13 770 lines**, 1.5 MB kernel log
  (`kernel returned: log at 8c3eb0800, 1535342 bytes`), ends with `the kernel halted (iOS's Shut Down)` and
  `[  111.356165]: CPU halted`.

Image on the phone: kernel + loader from `9c8fb3d` rebased with the PR's two commits; `boot_b` sha256
`4ec3f7949e35ae2d6cdbf62f0cc492993e976f31dd33970a8ce0cf22f9349528`; `BOOT_ARGS_EXTRA=fb_hz=60 fb_threads=7`.

## What the log shows

- **GPU hang on backboardd** (20:46:01): `HakiosGPU: hang blame v1: the core hung on backboardd[40]'s submission 76;
  another hang of its within 60 s ends it` → `dgpu: gpu: RECOVERY 1: THE 3D CORE TAKES COMMANDS AGAIN ... submissions up
  to 86 / 86 0 given up as done`. Likely related to the Dynamic Island + torch slowdown and the general stutter.
- **Modem is registered**: `mpss: nas: REGISTERED WITH A NETWORK (460-0); signal -128 dBm (?): 1 bars` — so the
  failures in calls/SMS/data happen after registration, not for lack of it.
- `wifid ... XPC: connection recovery timed out` once.
- `thermal: the guard: the prime cores (0x60) back` — the thermal guard was active at 87 s.

## Still relevant

The 120 Hz work: the maintainer says there are **two display manufacturers** — which matches the tester's finding
(`xiaomi p2 42 02 0a` vs `xiaomi p2 42 0d 0b`), and our report (`findings-4-120hz.md`) has the two variants' own
timing-switch sequences from the phone's DT.
