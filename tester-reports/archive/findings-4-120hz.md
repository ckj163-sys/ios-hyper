# The 120 Hz bug: what it is not, and what is left (2026-12-14 08:30 CST)

## Summary

`fb_hz=120` (the default) stops the scan-out on this phone: after the panel's timing-switch commands the
interface reports `0 frames in 1000 ms = 0 Hz` and the screen keeps the last frame while SpringBoard runs.
`fb_hz=60` works and is what the phone runs now.

**Replacing the panel tables with this unit's own sequences does not fix it**, so the panel command
sequence is not the whole story — the switch also needs the DSI/MDP timing reprogrammed (a real display
mode change), which is display-driver work.

## What was tried, and the evidence

1. **This unit's panel is the other variant.** The code's tables were taken from
   `xiaomi p2 42 02 0a prim cmd mode dsc dsi panel`. This phone has
   `xiaomi p2 42 0d 0b prim cmd mode dsc dsi panel`:

   ```
   /proc/cmdline: msm_drm.dsi_display0=qcom,mdss_dsi_p2_42_0d_0b_mp_prim_dsc_cmd
   dmesg:         [xiaomi p2 42 0d 0b prim cmd mode dsc dsi panel] send DSI_CMD_SET_MI_TIMING_SWITCH_PWM cmds, rc=0
   ```

   The phone's own `dtbo_a` (33 MB, DTBO with big-endian header fields, one 1.46 MB FDT, 26 513 lines of
   dts) has both panels. For `0d 0b` the 120 Hz switch is `timing@wqhd_normal_120hz_index_00`:

   ```
   02 6c 00 | 03 75 00 00 | 04 71 00 00 00 | 03 f0 aa 16 | 02 d0 00 | 02 65 01 | 02 d1 00 |
   02 d2 01 | 02 76 00 | 02 77 00 | 03 f0 aa 10 | 02 cf 17 | 03 f0 aa 00
   ```

   and 60 Hz (`timing@wqhd_normal_60hz_index_01`):

   ```
   02 6c 00 | 03 75 c0 00 | 04 71 01 00 01 | 03 f0 aa 16 | 02 d0 00 | 02 65 01 | 02 d1 00 |
   02 d2 01 | 02 65 02 | 04 d2 0a 53 0f | 02 76 01 | 02 77 03 | 03 f0 aa 10 | 02 cf 09 | 03 f0 aa 00
   ```

   The table in `drivers/board/backlight.c` (`panel_hz_120`) is exactly the `02 0a` panel's
   `120hz_index_01` — right for that panel, wrong for this one.

2. **Sent this unit's own sequence instead** (`panel_hz_120` / `panel_hz_60` replaced with the two arrays
   above, loader rebuilt, `fb_hz=120`): still no scan-out — the same "logo stays, SpringBoard alive, touch
   and haptics answer" state. Reverted to `fb_hz=60`, which works.

3. Why the commands alone cannot be enough: in the phone's DT the two timing nodes differ in more than
   the switch command — `qcom,mdss-dsi-panel-framerate` is `0x3c` (60) vs `0x78` (120), and the vertical
   timing/porches differ, so Android performs a full display-mode change (DSI link timings + MDP
   configuration) when it switches. Here only the panel's registers are touched; the interface keeps its
   old timing and the panel stops producing frames.

## What a fix would need

In `drivers/board/backlight.c`, `panel_switch()` is only a command sender. A working 120 Hz needs, after
the panel commands:

- the DSI controller's timing registers reprogrammed for the 120 Hz mode (the numbers are in the DT's
  `timing@wqhd_normal_120hz_index_01`/`_00` node: `qcom,mdss-dsi-h-front-porch`, `-h-back-porch`,
  `-h-pulse-width`, `-h-sync-skew`, `-v-front-porch`, `-v-back-porch`, `-v-pulse-width`, and the
  `-panel-framerate`), and
- the interface's vsync/autorefresh (`intf1` +0x280..0x2b4) re-armed, and a frame flushed, before frames
  are expected again.

That is a mode-change path the port does not have yet; it is not a table swap. Until then `fb_hz=60` is
the setting that works on this unit.

## What is fixed and in use

- `DSU_MAX_EXTENTS 65536` (was 4096): the 128 GB DSU has 8355 extents, the parse refused it and iOS fell
  back to the resident image — the phone now boots iOS 27 from the DSU.
- `fb_hz=60` in `ios-hyper.conf`.
- Slot b holds `boot_b-avb.img` sha256 `73286f8f8cbf48b3ec4aa48c48749e92e33a0a8fa677fabec45cae13dd499516`
  (the working one). The DSU is untouched, 128 GB, installed + disabled.

## Files

- `dsu-diag/dtbo_a.img` (64…33 MB read-only dump), `dsu-diag/dt_0.dtb`, `dsu-diag/dt_0.dts`
- `logs/crash-log.txt` — the 25 s run: `dsu:` at 52, backlight at 322-437, backboardd at 3915+
- `logs/findings-3.md` — the two boot fixes
