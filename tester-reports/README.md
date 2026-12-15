# HakiOS / ios-hyper tester reports — Xiaomi 17 Pro Max (popsicle)

Device: Xiaomi 17 Pro Max (`popsicle`), Snapdragon 8 Elite Gen 5, HyperOS `OS3.0.318.0.WPBCNXM` (Android 16),
unlocked bootloader, KernelSU root. iOS 27 (`24A437`) from a DSU (system image `5b06dd25…`, 5 GiB, LANGUAGES en+zh),
booted from `boot_b` by the XNULOADER menu.

Baseline: upstream `main` **824fac3** (`ramfs: mark a new node under the mount lock`), which also merged PR #3
(cellular on a China Mobile SIM). Boot args: `fb_threads=7 modem_ipa_filters_off=1`.

Reports in this folder:

| file | subject |
|---|---|
| `cellular.md` | SIM / IMS / data / 5G issues (China Mobile and China Unicom) |
| `camera-video-metal.md` | camera capture works, video rendering and encoding fail (Douyin, QQ) |
| `settings-about.md` | Cellular Data switch is display-only; About misses IMEI / modem firmware; Settings gaps |
| `ramfs-panic.md` | `corrupt list around element` panic in ramfs — verification that 824fac3 fixes it |
| `other-issues.md` | crash loops (suggestd, locationd, ThumbnailsBlastDoor), App Store downloads, etc. |

Notes on scope: this phone is the *only* test device. Reports describe behavior observed on this phone; "fixed" means
verified on it. The SIM-card issues were partly fixed by PR #3 (now merged upstream, with the review's changes);
the remaining cellular problems are about the **modem data-profile database** and **China Unicom**.

Reproduction: logs are taken with the five-finger hold (1.5 s) → loader menu → HyperOS → the last IOSHLOG2 region
is read through `su` (log keeps the first 256 KiB + the last 1 MiB; the middle is dropped).
