# Test report from the tester's phone (2026-12-14, 20:10 CST)

Device: Xiaomi 17 Pro Max (`popsicle`), HyperOS `OS3.0.318.0.WPBCNXM`, bootloader unlocked, KernelSU root.
Build: repo `f863ea9`; loader `boot_b-avb.img` sha256 `fd999e61…` (kernel with the `nas.c` UTF-16LE fix);
system image `system27.apfs` 5.52 GB, sha256 `5b06dd25…`, `LANGUAGES="en zh"`; DSU 128 GB, installed +
disabled; `BOOT_ARGS_EXTRA=fb_hz=60 fb_threads=7`. Panel `p2 42 0d 0b`.

## Verified working (tester, on this phone)

| Area | Notes |
|---|---|
| Boot / menu / DSU | loader menu, slot b, iOS boots from the DSU |
| Display | panel, brightness slider, auto-brightness (light sensor), rotation |
| Touch | multitouch |
| Haptics / vibration | |
| Face ID | enrolment + unlock |
| Passcode | |
| Audio | speakers, volume keys, microphone, **Chinese input works** |
| Network | Wi-Fi, Bluetooth |
| GPS | Maps / Weather |
| Sensors | light, gyroscope, accelerometer, compass (magnetometer), raise-to-wake |
| Camera (stills) | front + three rear, zoom changes lens; photo lands in Photos |
| Rear display | charging / now playing / clock etc., Control Center button |
| Status bar, Dynamic Island | |
| Flashlight | |
| Power / volume buttons | |
| Battery charging | |
| Jailbreak | Sileo |
| UI language | Simplified Chinese; Chinese keyboard works |

## Failing (with the exact symptom seen)

| Area | Symptom |
|---|---|
| **Baseband** | Settings → General → About shows only Carrier (China Mobile) and the version — **no IMEI / modem firmware**; `*#06#` is dialled instead of showing the IMEI. Signal bars are shown. |
| **Calls** | The dialler opens and dials, **no audio either way**, the call does not connect. |
| **SMS** | Sending fails immediately ("cannot send" / 无法发送). Cannot receive either. |
| **Mobile data** | The cellular-data switch **turns itself back on** when turned off; with Wi-Fi off there is no data; **Personal Hotspot is greyed out**. |
| **Camera video** | Recording finishes, but playback fails in Camera; in Photos the item is missing ("only photos, no videos") and opening it says **"无法播放，暂不支持该格式"**. Still photos are fine. |
| **Camera** | Very slow; **autofocus does not work**. |
| **Files app** | Can create folders, but there is **no way to add/save a file**; after deleting, **Recently Deleted is not there**. Persistence across reboot not tested. |
| **Measure (测距仪)** | Crashes immediately on opening (back to the home screen). |
| **Dynamic Island + flashlight** | With the flashlight on, the Dynamic Island's **collapse animation drops the system to about one frame per 10+ seconds** (not a hard hang: touch/audio may still be alive, but it does not recover within 10+ minutes — only a hard reset). **Torch-specific**: the timer's island expand/collapse is fine. |

## Fixed locally during testing

- **Status-bar carrier name** was `-N?V?y?R LTE` instead of `中国移动 LTE`: the kernel's QMI "Current PLMN"
  name is UTF-16LE, and `drivers/board/nas.c` treated it as ASCII (`?` for non-printable bytes). A
  `plmn_utf16()` UTF-16LE→UTF-8 decode in `nas.c` (kernel rebuilt, boot_b only) fixes it. See
  `findings-7-carrier-and-threads.md`.
- **`fb_threads=7`** (from the default 4) makes the 60 Hz UI noticeably smoother to the tester; the
  developer noted only 7 of the 8 cores can be brought up by the system.

## Not tested / blocked

- **Games (Metal / OpenGL)**: skipped by the tester — the phone is too slow at 60 Hz and 120 Hz is not
  achieved. (No App Store downloads without the enrollment snapshot; a decrypted IPA was not tried.)
- **Proximity sensor**: seems unusable (blocked by calls not working anyway).
- **Barometer / altimeter / pedometer / NFC**: not tested (README's "Not yet" lists altimeter, pedometer, NFC).
- **USB to computer while iOS runs, AirDrop, Touch ID, dual SIM**: not tested (README "Not yet").
- **iCloud / App Store downloads**: needs an Apple-silicon Mac (enrollment / USB bridge).
- **Idle heat**: the phone is hot even doing nothing; no userspace logs obtainable (see the separate
  "how to get logs from a running iOS" question). Not investigated further.

## Already known to the maintainers (per the tester)

120 Hz not reached (the `fb_hz=120` switch stops scan-out), the vertical seam in the middle of the
screen, "shut down" in iOS is not a real power-off (main panel dead, rear display alive, SoC running),
proximity sensor unusable, and the idle heat / possible crash loop.

## Note on the system image

`system27.apfs` was built from `f863ea9` with `LANGUAGES="en zh"` (upstream default), so it includes the
Chinese `.loctable` strings, the Chinese `.lproj` directories, `LinguisticData/RequiredAssets_zh` keyboard
dictionary and tokenizer. The system image went onto the DSU through `install-system.sh` + a manual
`gsi_tool disable` (the script was cut short by gsid's one-shot boot again).
