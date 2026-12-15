# Other issues seen on the phone (not cellular/camera/Settings)

Device/build as in README (main 824fac3 unless stated).

## Repeated userspace crash loops (not the cause of reboots)

* **suggestd** — `DDScannerCreationError` / `NSPOSIXErrorDomain Code=22 "Invalid argument"` then signal 6, repeatedly
  (`*** Terminating app due to uncaught exception 'DDScannerCreationError' ...`; `hakios: crash suggestd[...]
  signal 6 pc ...`). It respawns and crashes again every few seconds/minutes.
* **locationd** — signal 11 with `pc 200` (repeated), and one signal 10:
  `hakios: crash locationd[151] signal 11 pc 200 lr 1b06f0710 ...`
* **ThumbnailsBlastDoorService** — `signal 5 pc 183656f54 ...`, `frame ... ThumbnailsBlastDoorService +0x1b8c`,
  repeated.

These are userspace crashes, not the reboot cause. (The reboot-to-menu was the ramfs panic, see `ramfs-panic.md`.)

## App Store / installation

* App Store sign-in works, but downloads fail; the installer path seems to miss a pre-step / user routine (the
  "iPad app" pre-step?). Apps were installed from decrypted IPAs (Douyin, Bilibili, QQ, ...) instead.
* No enrollment snapshot on the device; `LANGUAGES="en zh"`, `STORE_COUNTRY=143465`.

## Settings crash (details in settings-about.md)

* Settings → Notifications → "Tracking notifications" crashes Preferences (an iconless row; probably the Find My
  accessory stack missing). Settings app list is broken.

## Wi-Fi (earlier runs)

* Intermittent Wi-Fi (see the earlier handoff-8 report): the Wi-Fi link sometimes fails to come up / drops; the
  driver reports `apple80211: wifid sets ... REFUSED 102` for various properties and
  `MWS_*` set-property failures. Not fixed here.

## 5G / signal display (see cellular.md issue 3)

* Against upstream 824fac3 the 5G indicator falls back to LTE after a few seconds (NR strength 0x8000 treated as a
  lost NR leg); at boot a bogus LTE level from radio 0 shows `-128 dBm 1 bar`; removing the SIM leaves 5G/full bars
  stale (cellular state never cleared on UIM absent).
* No Settings UI for a 5G switch (local kernel sysctl `kern.hakios.cellular_5g` was added in experiments; reverted).

## Logging notes

The loader keeps the first 256 KiB + the last 1 MiB of the run and drops the middle
(`[... the log between the first 256 KB and the last 1 MB was dropped ...]`), so events can be missing; the
five-finger hold must be done right after the event (or the event repeated before the hold) for it to be in the
kept tail.
