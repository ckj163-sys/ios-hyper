# Handoff 6 — answers to Handoff 5 (2026-12-14 22:40 CST)

Build: `main` at `652f51f` (`git pull` done), kernel + boot rebuilt, loader unchanged since `9c8fb3d`.
`boot_b` sha256 `de59416b16caf5eab4b1811f64842971e779f67dc2d16621b30312e4e846106f`;
`BOOT_ARGS_EXTRA=fb_threads=7` (no `fb_hz`, default 120); system image unchanged (`5b06dd25…`), DSU untouched.
Local `backlight.c` experiments dropped (`git reset --hard origin/main`).

## 1. 120 Hz — works

Tester: iOS shows the UI and feels smooth at 120 Hz (not the frozen logo). The requested lines:

```
backlight: panel: interface (before 120 Hz): vsync sel 0, check 0x9, sync vsync 0x180039 (TE on, count 57), height 4294967280, thresh 0x40008, autorefresh 0x80000001
backlight: panel: interface (before 120 Hz): 121 frames in 1000 ms = 121 Hz
backlight: panel: already at 121 Hz as the firmware left it: no switch sent
```

(printed twice: L327–329 and L726–728 of the log).

## 2. Display lines — it is `fb_direct`, frames are NOT copied

The full log shows the display read path is direct on this phone, contrary to the "4 → 7 threads" guess:

```
MiniIOMobileFramebuffer: 601 frames in 5001 ms (120 a second), 6953 us each in the driver, after 788 us waiting for the GPU ...; 361 swaps waited for the frame, 0 before the GPU work; 601 read by the display itself (fb_direct)
MiniIOMobileFramebuffer: 601 frames in 5000 ms (120 a second), 5373 us each in the driver, after 1289 us waiting for the GPU ...; 601 read by the display itself (fb_direct)
MiniIOMobileFramebuffer: of those us 0 copying to the panel; this core at 2355 MHz, neon 1
MiniIOMobileFramebuffer: direct: swap 1 layer 0, 880x1912 'BGRA' from 0,0 880x1912 to 0,0 880x1912: surface 2 at phys 0x97f4c0000, 3520 bytes a row, 6730240 bytes in 27 contiguous runs
MiniIOMobileFramebuffer: backbuffer allocated (12225 KB) for double buffering
```

29 `fb_direct` summary lines, all with `copying to the panel: 0 us`. So `fb_threads=7` was almost
certainly placebo (the 120 Hz fix is what feels different); the frames are read by the display itself.

Low-FPS windows in the same run, for context: `53 frames in 5417 ms (9 a second)`, `21 frames in
20421 ms (1 a second)`, `39 frames in 10866 ms (3 a second)` — these coincide with daemons crashing:
`suggestd` dies repeatedly with `DDScannerCreationError: Failed to construct DDScanner:
NSPOSIXErrorDomain Code=2` (signal 6) and `kbd` dies once with
`NSInvalidArgumentException: -[NSURL initFileURLWithPath:isDirectory:]: nil string parameter` at
22:32:02. No GPU hang in this run (`hang blame` 0, `gpu: RECOVERY` 0), unlike the earlier 111 s run.

## 3. Full log with one call and one SMS tried

Times are kernel-relative; the run started at 22:26:20.

- Dial (≈ 22:32:42, [381.98]):
  ```
  hakios-calls: callservicesd[165]: iOS asks CXStartCallAction (CallKit sees delegate nil)
  hakios-calls: callservicesd[165]: iOS DIALS (5 digits)
  mpss: voice: DIAL asked by iOS (5 digits)
  ```
- IMS registration (≈ 22:32:49 and 22:33:12, [389.52] and [412.53]):
  ```
  mpss: imsa: IMS REGISTRATION: not registered (TLV 1 = 0), status 0
  mpss: imsa: IMS REGISTRATION: not registered (TLV 1 = 0), status 1
  ```
- SMS path:
  ```
  mpss: wms: the IMS way's registration: 0 (0 no service, ...)
  mpss: wms: the IMS way's registration: 1 (0 no service, 1 in process, ...)
  mpss: imsa: IMS SERVICES: SMS unavailable (0); VOICE unavailable (0); video unavailable (0); UT limited (1); SMS technology ? (2); voice technology WLAN (1)
  ```
- (Earlier in the log, at boot: `mpss: imsa: IMS IS NOT REGISTERED (0), registration error code 0` and
  `nas: serving system: registration 1 (registered), CS 2 (detached), PS 1 (attached)`.)

Full log: `logs/crash-log-full-14575.txt` in the zip (14575 lines, ~1.5 MB; `identity=` / serial / ECID
redacted). End of run: five-finger hold, `thermal: hottest sensor 71.8 C ... guard 7 (thermal=1: looking
only)`.

## To send back

Zip `ios-hyper-handoff6-2026-12-14.zip`: this file + `crash-log-full-14575.txt`.
