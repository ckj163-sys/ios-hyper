# Handoff 3, from the tester's side (2026-12-14, Xiaomi 17 Pro Max `popsicle`, HyperOS `OS3.0.318.0.WPBCNXM`)

Everything below is from this one phone. The repository is at `fcf234a` with five local patches (§2).
**iOS 27 now boots and runs from the 128 GB DSU, in Simplified Chinese, at 60 Hz.**

---

## 1. What works now, on this phone

| | |
|---|---|
| Build | full tree builds (kernel 20 787 584 B, Turnip, AdrenoMetal/metal2vulkan, HakiosMetal, 53 hakios dylibs, FFmpeg) |
| Menu | loader menu comes up, Volume/Power work, iOS boots from slot b |
| DSU | 128 GB, `installed` + `disabled`; iOS reads its system from it, writes `/private/var` past block 2042368 |
| iOS | lock screen / setup, touch, haptics, notification sound, backlight, Metal (Adreno 840 through metal2vulkan/Turnip) |
| Language | UI in Simplified/Traditional Chinese after the image rebuild (§4) |
| Presentation | `fb_hz=60` — the panel left as the loader left it (see §5; `fb_hz=120` is the default and breaks the screen) |

## 2. The five local patches (all outside the port's logic; no upstream behaviour changed on purpose)

1. **`arch/arm64/boot/src/dsu_extents.c`** — `DSU_MAX_EXTENTS` 4096 → 65536. **This is what stopped iOS from booting** (§3).
2. **`darwin/tools/mkimage26.py`** — `LOCTABLE_KEEP` and `english_lprojs()`'s `keep` gained `zh_CN`, `zh_TW`, `zh_HK` (§4).
3. **`drivers/board/backlight.c`** — `panel_hz_120`/`panel_hz_60` replaced with this unit's `p2 42 0d 0b` sequences, a 17 ms pause between commands, and a second `dpu_probe()` after the switch (§5). **Not in the running image** (it runs `fb_hz=60`, which sends no command at all), kept for whoever picks §5 up.
4. **`tools/ios-hyper/phone/install-system.sh`** — `df -B1 /data` → `df /data` (×1024): this phone's toybox `df` has no `-B1`.
5. **`tools/ios-hyper/phone/dsu-update.sh`** (new, untested) — replaces the system image inside an existing DSU in place, so a system-image change does not need `gsi_tool wipe` + a 128 GB rewrite. Starts with a self-test that writes the first block back unchanged.

## 3. BUG (fixed here): a 128 GB DSU is never found — `DSU_MAX_EXTENTS` is sized for 64 GB

**Symptom:** iOS chosen in the menu → Apple logo → the phone resets. The kernel log (once we could read it, see §7) showed:

```
dsu: no lp_metadata with a system_gsi in the metadata partition
resident image at pa 8c8000000 size 1240000: it is the root (md0), the payload ramdisk is md1
$ exec /sbin/launchd.darwin
/sbin/launchd.darwin: No such file or directory
[   52.165250]: CPU halted                      <- an orderly halt, not a panic
```

i.e. no DSU → root falls back to the 19 MB resident image → no `launchd` → clean shutdown.

**Why:** `dsu_parse()` refuses `n > DSU_MAX_EXTENTS` (4096). On this phone the `lp_metadata` is perfectly fine — a 4096-aligned copy sits at **offset 0x1834000 of the metadata partition**, with `system_gsi` **128 000 000 000 bytes in 8355 extents** (16 MiB each; 8734 extents in the table). Android's libfiemap gives a *64 GB* DSU 4000 extents, which is why this never showed on your phone.

**Fix here:** `#define DSU_MAX_EXTENTS 65536` (1 MB of BSS; 256 GB needs ~16710). After that:

```
dsu: lp_metadata at 1834000 of metadata: system_gsi 128000000000 bytes in 8355 extents, the first at sector 48f6000
ufs: dsu: the DSU image as partition 166, 31250000 blocks of 4096 in 8355 extents
ufs: dsu: it is this phone's darwin: writable from block 2042368 (ufs_write=1: yes)
```

and launchd starts. **A 128 GB or 256 GB install cannot work with 4096 extents** — the guide offers both.

## 4. BUG (fixed here): the image carries English only, so the language picker does nothing

`--prune` keeps only `('en', 'Base', 'English', 'en_US', 'en_GB')` in every `.loctable`, and
`english_lprojs()` only recreates English `.lproj` directories, so CoreFoundation does not even know a
Chinese localization exists: picking 简体中文 leaves the UI in English.

Adding `zh_CN`, `zh_TW`, `zh_HK` to both lists and rebuilding `system27.apfs` gives: 2737 `zh_CN.lproj`,
2741 `zh_TW.lproj`, loctables with `zh_CN/zh_HK/zh_TW`, image **5.26 GB** (was 5.25 GB; the data area
starts at 8.37 GB, so it still fits). UI is Chinese after the switch.

## 5. BUG (open): `fb_hz=120` stops the scan-out on this unit; the panel command table is not the cause

**Symptom:** with the default `fb_hz=120`, iOS boots (SpringBoard answers touches, haptics fire, the rear
display works) but the panel keeps the last frame — the Apple logo. The kernel log:

```
backlight: panel: interface (before 120 Hz): 120 frames in 1000 ms = 120 Hz
backlight: panel: to 120 Hz: 13 of 13 commands sent
backlight: panel: interface (after 120 Hz): 0 frames in 1000 ms = 0 Hz
```

INTF registers identical before and after: `vsync sel 0, check 0x9, sync vsync 0x180039 (TE on, count 57),
height 4294967280, thresh 0x40008, autorefresh 0x80000001`.

**What is not the cause** (all checked against this phone's own DT, `dtbo_a`):

- *wrong panel table*: the shipped table is the **`p2 42 02 0a`** panel's `120hz_index_01`. This phone is
  **`p2 42 0d 0b`** (`/proc/cmdline: msm_drm.dsi_display0=qcom,mdss_dsi_p2_42_0d_0b_mp_prim_dsc_cmd`,
  `dmesg: [xiaomi p2 42 0d 0b prim cmd mode dsc dsi panel]`). Its own 120 Hz sequence is
  `02 6c 00 | 03 75 00 00 | 04 71 00 00 00 | 03 f0 aa 16 | 02 d0 00 | 02 65 01 | 02 d1 00 | 02 d2 01 |
   02 76 00 | 02 77 00 | 03 f0 aa 10 | 02 cf 17 | 03 f0 aa 00`, 60 Hz is `… 03 75 c0 00 | 04 71 01 00 01 |
   … | 02 65 02 | 04 d2 0a 53 0f | 02 76 01 | 02 77 03 | … | 02 cf 09 | …`. Sending those instead: **still 0 frames**.
- *sending them too fast*: the DT gives every command its own wait flag; adding 17 ms between them: **still 0 frames**.
- *DT variant mismatch*: the DT has four `0d 0b` panel copies; all four have byte-identical switch commands.
- *timing difference*: the 60 and 120 Hz nodes of this panel are identical except
  `qcom,mdss-dsi-panel-framerate` (0x3c vs 0x78) and `cell-index` (1 vs 0) — same clockrate 0x47680780,
  same porches, same DSC (slice 600, 8bpp/10bpc, 2 per pkt).

**What we think is missing:** after the panel commands, the *DSI controller* side has to be re-armed for
the new TE period — the INTF's `0x280 MDP_VSYNC_SEL`, `0x284`, `0x288 SYNC_CONFIG_VSYNC` (bit 20 = the
panel's TE), `0x2b4 AUTOREFRESH_CONFIG` — the part Android does in `sde_connector`/`mdss_dsi_ctrl_setup`
on a mode change. `panel_switch()` only sends DCS commands today.

**Why we have no register dump to prove it:** with `fb_hz=120` the kernel **hard-hangs** — no return to the
loader, `oem stop` not honoured, the panel key dead. Two probe builds (`dpu_probe=1` with
`loader_return_after=20` and `=3`) left only the *jump-time* snapshot in the 93 MiB region: the kernel log
is written when the kernel comes back, and it never does. **A loader-side dump** (read the INTF/MDP
registers before the jump and write them into 93 MiB) would get around that, but which registers to read is
your call.

Also worth knowing: with `fb_hz=60` the port sends **no** command at all ("leaves the panel as UEFI left
it"), so the panel may well be running at 120 Hz already — in that case the perceived slowness is the
per-frame CPU copy (`MiniIOMobileFramebuffer.cpp`: `fb_double`, `drawRows`), not the panel. `fb_threads=8`
made no visible difference and made the phone hotter.

## 6. Symptoms not investigated (need your read)

- **A hairline vertical seam at x≈600**, with the content just either side of it offset by about a pixel.
  It is **not in screenshots** — so it is in the display path (two DSC slices / two pipes stitching), not
  in rendering. Same subsystem as §5.
- **"Shut down" in iOS is not a shutdown**: main panel goes dark and never comes back, the rear display
  stays lit, the SoC keeps running (a kernel/PMU power-off path that is not wired). Recovery is a 15 s
  power hold. The menu's own Shut Down is a real power-off (loader side).
- **Two SIMs, one recognised.** The modem comes up (`mpss`), but DSDS is not implemented as far as we can
  tell; one earlier run logged `NAS NOT THERE, not registered, 0 bars`.

## 7. `install-system.sh` is always cut short (twice here), and `gsi_tool disable` never runs

Both installs reach `create system 100 %` and `write system 100 %`, then `gsiservice` stops answering and
adb drops:

```
12-14 10:45:06 W ServiceManagerCppClient: Waited one second for gsiservice ...
error: no devices/emulators found                      (the script exits 255)
```

The phone has rebooted into gsid's one-shot boot; the DSU is fine (`installed`), but the script's own
`gsi_tool disable` and `gsi_tool status` never run — we ran `gsi_tool disable` by hand afterwards both
times. Worth handling in the script (it also means the `--prune`/language rebuild path always ends here).

## 8. Artifacts and how each was captured

| File | What |
|---|---|
| `logs/crash-log.txt` | 4 321 lines, 93 MiB region, the 25 s run: `dsu:` at 52, `BSD root: md0` at 1838, launchd at 1593, backlight 322-437, backboardd 3915+ |
| `logs/menu-log-2.txt` | the 92 MiB menu note of the same session |
| `logs/findings-*.md` | the four investigation notes (boot fix, 120 Hz, language, this one's source) |
| `dsu-diag/metadata.img` | 64 MB, the whole `metadata` partition (read only): the `lp_metadata` copy is at 0x1834000 |
| `dsu-diag/lp_metadata.bin` | 214 056 B, the file gsid wrote (`/metadata/gsi/dsu/dsu/lp_metadata`) |
| `dsu-diag/dtbo_a.img` | 33 MB, the phone's own DTBO. Header fields are **big-endian**, one 1.46 MB FDT at 0x40 |
| `dsu-diag/dt_0.dts` | that FDT decompiled, 26 513 lines — both panel families, all four `0d 0b` copies |

How the log was read from HyperOS (no `logdump` partition on this phone):

```sh
adb exec-out su -c 'dd if=/dev/block/by-name/boot_b bs=1048576 skip=93 count=2 2>/dev/null' | strings
```

and the menu note at `skip=92 count=1`. **A run must not be followed by another menu choice** before the
read, or the note is overwritten; forcing off and `fastboot set_active a` keeps it.

## 9. Environment notes (may save you a day on another WSL machine)

- `git clone` of the Makefile tree dies on `GnuTLS recv error (-9/-110)` at ~50 %; `http.sslVersion tlsv1.2`
  plus a proxy fixes it. `Mu-Silicium`'s submodules needed the same, and the openssl submodule's
  `gost-engine` needed a stale `rebase-merge` directory removed from `.git/modules/…`.
- `sapd`'s Go host build links with the theos `ld64` (hence `ld: unknown option: -plugin`) unless `ldid`
  is already on `PATH`; a symlink to theos' `ldid` fixes it.
- edk2's `nasm_ext_dep.yaml` points at Project Mu's Azure feed, where mono's NuGet fails on STS auth;
  fetching `mu_nasm.20016.1.1.nupkg` by hand and pointing `source` at a local folder works.
- `fastboot flash boot_b` from the **loader's** fastboot is refused while a kernel runs
  (`a kernel is running (oem stop ends it)`); the phone's own fastboot (Power+Volume Down from off) always
  takes it.
- `adb` is `adb.exe` under WSL: pass **Windows** paths to `adb push`, and strip CR from its output
  (`| tr -d '\r'`) wherever a script parses it.
