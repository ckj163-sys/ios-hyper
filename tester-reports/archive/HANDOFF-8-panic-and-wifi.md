# Handoff 8 — kernel panic during use, and intermittent Wi-Fi (2026-12-15 01:10 CST)

Build on the phone: `main` `ef33be6` (+ `0dcda67` loader doze, `652f51f` 120 Hz, `8b8fd00`, `a829893`,
`9c8fb3d`); `boot_b` sha256 `b885b29d…`; `BOOT_ARGS_EXTRA=fb_threads=7` (no `fb_hz`); system image
`5b06dd25…`; DSU 128 GB. Log at 93 MiB: **10 762 lines**, ends with the panic.

## 1. Kernel panic → loader fastboot

```
== PANIC: vm_map.c:16012 Assertion failed: !src_map->mapped_in_other_pmaps at pc 0xfffffff0074a6c44, lr 0xfffffff0074a60cc (saved state: 0xfffffff9d853b3c0)
psci: cpu 1 ends the system: the return to the boot loader is the boot processor's to make
```

- happened at **01:06:11** (kernel time ≈ 920 s into the run);
- the assert is in XNU's `vm_map_copy_extract()` quick-copy branch (`osfmk/vm/vm_map.c:16012`): a map that
  is `mapped_in_other_pmaps` was hit through the quick-copy path; standard XNU code, not obviously in the
  port's patch set (`kernel/patches` only touches vm_map around `arm_fast_fault` in 0002);
- right before it: `Aweme` (Douyin) active with TCP connections to `192.168.1.8:7890` (the tester's PC),
  `wifid` busy, thermal 78.4 °C / guard 3, `MiniIOMobileFramebuffer` 410 frames in 5007 ms (81 a/s);
- after it the phone was in the loader's fastboot (`xnuloader`), not the menu.

## 2. Intermittent Wi-Fi (tester: "stops working, recovers by itself after sitting for a while")

What the log holds:

- at 01:04:08 the tester manually associated to `CMCC-g64q-5G` (error 0):
  `__associate Manual Association Requestion from user` → `_performAssociation: error: (0)` →
  `__WiFiManagerDidAssociateCallback ... err 0`;
- two link-change events only: `Received link change event - linkDown (0)` at 01:04:08.874 (right at
  association) and `Posting link change event after forcing current network cache update`;
  no repeated link-down/up in the captured run;
- the kernel's `apple80211` summary at the end:
  ```
  get 1 (SSID) 62 times, answered 11 times; the last refusal: 6
  get 103 (CURRENT_NETWORK) 208 times, answered 35 times; the last refusal: 6
  get 16 (RSSI) 8 times, answered 1 times; the last refusal: 6
  get 4 (CHANNEL) 24 times, answered 8 times; the last refusal: 6
  get 5 (POWERSAVE) 7 times, answered 0 times; the last refusal: 102 (not built)
  get 14 (PHY_MODE) 18 times, answered 0 times; the last refusal: 102 (not built)
  get 8 (RATE) / get 57 (MCS) / get 17 (NOISE) ... 102 (not built)
  ```
  (6 = ENXIO, i.e. no such device / not associated; 102 = EOPNOTSUPP = not implemented in the port's
  apple80211 bridge.)

Not conclusive — the Wi-Fi drop itself didn't leave a clear event in this log (the panic cut the log at
01:06:11). Tester says it recovers after idling. Known not-yet items in the bridge are power-save, rate,
MCS, PHY mode, noise, etc.

## Ask

- Is the `vm_map.c:16012` panic a known issue, and is it related to the port's VM patches?
- What does the maintainer want logged for the Wi-Fi drop next time (`ath12k` / `apple80211` debug
  boot-args?), so that a run with the drop can be captured and sent?

Full log: `crash-log-full-10762.txt` (10 762 lines, ~1.1 MB; `identity=` / serial / ECID redacted).
