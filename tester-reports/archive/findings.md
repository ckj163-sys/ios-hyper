# What the three files say (tester side, 2026-12-14 06:40 CST)

## menu-log.txt — the boot menu's own log, captured from slot b at 92 MiB

Captured by choosing **iOS** in the menu, letting it crash, and then **not choosing anything** on the
return: the phone was forced to the bootloader (Power + Volume Down) and slot a was made active with
`fastboot set_active a`, so the loader never ran again and never overwrote its log. (Choosing *any* item
in the menu writes a fresh record and loses the previous one — that is what happened on the first two
attempts, which showed `HyperOS chosen` and `Restart` instead.)

The whole record, in order:

```
IOSHLOG1B
+--------------------------------------------------+
|  HakiOS                                          |
+--------------------------------------------------+
  Open XNU boot environment  /  POCO X5 Pro
XNULOADER v3  |  UEFI recovery
CurrentEL=1 MIDR=512f0021 MMFR0=2100122100001024 CNTFRQ=19200000 image=e8000000
display 1200 x 2608 at fc800000
platform popsicle
watchdog: left alone (the board's loader { no-watchdog; })
ios-hyper boot menu (boot_b): Volume Up pin not given
        ios-hyper
        Volume Up / Down : move   Power : confirm
        (HyperOS, iOS, Restart, Shut Down)
ios-hyper: key scan 2 char 0
ios-hyper: key scan 0 char d
ios-hyper: iOS chosen
autoboot: boot_b: ios-hyper 2026-12-14
largest free block 8c0000000 size 340000000
phys window 8c0000000 size 300000000, claim status 0
low DMA memory b362d000
autoboot: boot_b: resident 19136512 + payload 58114728 bytes in 207 ms
slot: primary GPT boot_b attributes 77000000000000 -> 77000000000000
slot: backup GPT boot_b attributes 77000000000000 -> 77000000000000
ios-hyper: iOS (Volume Up pin 0 lows of 0 reads)
```

**The finding: there is no `dsu:` line and no `ufs:` line at all** — neither

```
dsu: lp_metadata at ... system_gsi N bytes in K extents
```

nor

```
dsu: no lp_metadata with a system_gsi in the metadata partition
```

The menu goes from `iOS chosen` straight to `autoboot: boot_b` and the hand-over (`ios-hyper: iOS`).
Whatever looks for the iOS storage area either did not run on this build, or ran without a word.

That is consistent with the symptom: the kernel starts (GPU, touch, panel come up to the display
hand-over), then it has no system to mount and the phone resets.

## dsu-state.txt — what Android thinks of the iOS storage area

- `gsi_tool status` → installed / disabled, `[0] dsu`, `system_gsi`, `userdata_gsi`, AVB key `[NONE]`
- `/data/gsi/dsu/`: `system_gsi.img` (20 B), `system_gsi.img.0000` **128 000 000 000 bytes**,
  `userdata_gsi.img` (22 B), `userdata_gsi.img.0000` 1 073 741 824 bytes — all written 05:42
- `/metadata/gsi/dsu/`: `active`, `one_shot_boot`, `install_status`, and `dsu/` with `complete`,
  `install_dir`, **`lp_metadata` 214 056 bytes**, `metadata_encryption_dir`
- `ro.boot.slot_suffix = _a`, `ro.build.version.incremental = OS3.0.318.0.WPBCNXM`

So the record the menu is supposed to read (`/metadata/gsi/dsu/<slot>/lp_metadata` with a `system_gsi`
partition) is there and non-empty.

## install-log.txt — what install-system.sh reported

- push: 5 245 353 984 bytes at 40.6 MB/s in 123 s
- `create system` reached 100 %, `write system` reached 100 %
- then, at 05:48:45–05:48:48, `gsiservice` stopped answering (`ServiceManagerCppClient: Waited one
  second for gsiservice`), adb dropped (`error: no devices/emulators found`), and the script exited 255
  before its own `gsi_tool disable` / `gsi_tool status` lines could run — the phone had rebooted.
- After the reboot `gsi_tool status` reported **installed + disabled**, so the DSU itself is intact; the
  script's last two steps just never printed.

## Also worth knowing

- The phone is a Xiaomi 17 Pro Max on HyperOS `OS3.0.318.0.WPBCNXM` (one build older than the guide's
  `...319...`), KernelSU root, unlocked bootloader.
- Slot b currently holds the debug build (`-v debug=0x144 keepsyms=1`); `boot_b-avb.img` (standard) is on
  disk at `/home/dev/ios-hyper/build/ios-hyper/out/` and `F:\ios-hyper\out\`.
- Backups of slot b taken before the first write: `F:\ios-hyper\backup\phone-slotb\` (11 partitions,
  823 MB) and `/home/dev/ios-hyper-backup/`.
