# crash-log.txt — what it says (tester side, 2026-12-14 07:05 CST)

Captured with the new loader (commit fcf234a) written to slot b by `ios-hyper-setup.sh`, then: menu →
**iOS** (one Volume Down + Power) → it went dark and came back to the menu → **HyperOS** → in HyperOS:

```sh
adb exec-out su -c 'dd if=/dev/block/by-name/boot_b bs=1048576 skip=93 count=2 2>/dev/null' | strings
```

`IOSHLOG2` is at the start, 2 MiB read, 2189 lines. `identity=` and the serial/ECID line are redacted.

## The whole story is in four lines

```
52: dsu: no lp_metadata with a system_gsi in the metadata partition
35: resident image at pa 8c8000000 size 1240000: it is the root (md0), the payload ramdisk is md1
1444: $ exec /sbin/launchd.darwin
1445: /sbin/launchd.darwin: No such file or directory
```

and then, at 52 s, an **orderly halt**, not a panic:

```
2059: load_init_program: attempting to load /sbin/launchd
2179: [   52.165250]: CPU halted
      PMRD: sysPowerDownHandler message kIOMessageSystemWillPowerOff
```

So the loader never finds the iOS storage area, the root ends up being the small resident image
(`md0`, 0x1240000 = 19 136 512 bytes — our `flashboot.apfs`/resident), that image has no `/sbin/launchd`,
and the kernel shuts itself down cleanly. The black screen is the GPU being given back at the end of the
run (`dgpu: the run is about to end`), not a crash.

## What Android's record looks like from the other side (dsu-state.txt, same phone)

```
/metadata/gsi/dsu/active                 3 bytes
/metadata/gsi/dsu/one_shot_boot          1 byte
/metadata/gsi/dsu/install_status         8 bytes
/metadata/gsi/dsu/dsu/complete           2 bytes
/metadata/gsi/dsu/dsu/install_dir       14 bytes
/metadata/gsi/dsu/dsu/lp_metadata      214056 bytes      <-- present, not empty
/metadata/gsi/dsu/dsu/metadata_encryption_dir  42 bytes
/data/gsi/dsu/system_gsi.img.0000  128000000000 bytes
gsi_tool status: installed / disabled, system_gsi + userdata_gsi, AVB key [NONE]
```

Two things to note:

- the directory under `/metadata/gsi/dsu/` is named **`dsu`**, not a slot name (`a`/`b`);
- there is a **`metadata_encryption_dir`** beside `lp_metadata`.

## Something that may matter: how the install ended

`install-system.sh` printed `create system 100 %` and `write system 100 %`, then at 05:48:45
`gsiservice` stopped answering and adb dropped (`error: no devices/emulators found`), so the script
exited 255 **before its own `gsi_tool disable` and `gsi_tool status` ran**; the phone had rebooted by
itself (gsid's one-shot boot). `gsi_tool status` afterwards says `installed + disabled`, and the phone
has booted HyperOS normally several times since — but the `one_shot_boot`/`active` files are still from
that moment (05:54), so the DSU may never have completed the "disabled" transition the script intended.

## The rest of the log, briefly

- loader: `ufs: firmware table 0..9`, `ufs: unit 0..5`, `ufs: block service: 160 partitions and 6 units`
  — the UFS side itself comes up fine;
- `watchdog: untethered -- fed by the kernel's heartbeat`; `return slot patched ... checkpoint 0`;
- `cmdline: ... rd=md0 ... ufs=2 ufs_write=1 untethered=1 ... -v` (identity= removed);
- kernel: `board: popsicle ... buttons-pmic torch-pm8350c cpufreq-scmi bluetooth-wcn-uart touch-s3910
  gpu-gen8 modem-sm8850 rear-display camera-sm8850 haptic-cs40l26 wifi-peach`, SCMI domains, backlight,
  Metal plug-in, haptics, bt-uart, `BSD root: md0`, then the two `load_init_program` attempts and the halt;
- `kernel returned: log at 8c3eb0800, 114159 bytes` and two `== KERNEL LOG ==` blocks (written at the
  jump and again when the kernel came back).

## Files

- `crash-log-redacted.txt` — the whole 2 MiB as strings, 2189 lines, identity removed.
- `menu-log-2.txt` — the 92 MiB note of the same session (`HyperOS chosen`), for comparison.
