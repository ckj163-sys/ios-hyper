# Handoff 4 — full-run log is back, and what it says about calls / SMS / data (2026-12-14 21:20 CST)

Build: repo `9c8fb3d` + the two commits of PR #1 (`nas.c` UTF-16 operator name, `install-system.sh` `df`).
`boot_b` sha256 `4ec3f7949e35ae2d6cdbf62f0cc492993e976f31dd33970a8ce0cf22f9349528`;
`BOOT_ARGS_EXTRA=fb_hz=60 fb_threads=7`; system `system27.apfs` 5.52 GB sha256 `5b06dd25…`
(`LANGUAGES="en zh"`, Chinese keyboard OK); DSU 128 GB installed + disabled.

## 1. Shut Down and the log — both work now

- iOS's own Shut Down now really switches the phone off (tester confirmed). Power-on → menu → HyperOS works.
- Because the halt returns to the loader (reason 3, `kernel_power_off`), **the run's whole log is written to
  slot b at 93 MiB before the power-off**. This run produced **13 770 lines / 1.5 MB** of kernel log
  (`kernel returned: log at 8c3eb0800, 1535342 bytes`), ending with
  `the kernel halted (iOS's Shut Down)` and `[  111.356165]: CPU halted`.

How to get it (from HyperOS):

```sh
adb exec-out su -c 'dd if=/dev/block/by-name/boot_b bs=1048576 skip=93 count=2 2>/dev/null' | strings > crash-log.txt
```

So the loop is now: use iOS → Shut Down in Settings → power on → menu → HyperOS → read 93 MiB.

## 2. GPU hang during normal use

At 20:46:01, on the home screen:

```
dgpu: 5: THE 3D CORE TAKES COMMANDS
dgpu: gpu: RECOVERY 1: THE 3D CORE TAKES COMMANDS AGAIN (status 00000001; submissions up to 86 / 86 given up as done)
HakiosGPU: hang blame v1: the core hung on backboardd[40]'s submission 76; another hang of its within 60 s ends it
```

backboardd's submission 76 hung; the core was reset and 10 submissions given up as done. Likely related to
the "Dynamic Island + torch → a frame every 10 s" report and to the general sluggishness (the hang,
not just the 60 Hz copy). No other hangs in this 111 s run.

## 3. Calls / SMS / data — the modem is registered and data is UP; the failure is above that

The full log is much more informative than the earlier snapshot:

```
nas: serving system: registration 1 (0 none, 1 registered, ...), CS 2, PS 1 (1 attached, 2 detached), network 0, 1 radios, the first 12
mpss: nas: REGISTERED WITH A NETWORK (460-0); signal -128 dBm (?): 1 bars
nas: the modem names network 460-00: SIM "CMCC", long "CHINA MOBILE", short "CMCC"
mpss: nas: registered; the data session is given up to 40 s to come up
mpss: wds: THE DATA SESSION IS STARTED (handle 0x30272680); its settings asked for
mpss: wds: THE DATA SESSION'S SETTINGS: address 10.200.96.35, gateway 10.200.96.36, netmask 255.255.255.248, DNS 202.99.192.66 202.99.192.68, MTU 1400
cell: the data session is UP: 10.200.96.35 (… en1 is told /24 and router 10.200.96.1), DNS 202.99.192.66 202.99.192.68
cell: DHCP request answered with an acknowledgement: 10.200.96.35/255.255.255.0, router 10.200.96.1, DNS 202.99.192.66 202.99.192.68, MTU 1400
```

So: LTE registered (460-00, China Mobile), PS attached, default data session up, DHCP completes, `en1` gets
10.200.96.35. The IMS PDN also came up:

```
mpss: ims-wds: …
mpss: ims: the IMS connection: APN "CMNET", IPv6 2409:890e:9370:3d7:cf1c:87ff:fee0:3d5a, MTU 1500
mpss: imss: IMS settings sent as HyperOS before registering (26/27 = 5, 23 = 0, VoLTE 1 video 0 VoWiFi 1)
```

**But:**

```
nas: serving system: … CS 2 (detached), PS 1 (attached)
mpss: imsa: IMS IS NOT REGISTERED (0), registration error code 0
mpss: imsa: IMS SERVICES: SMS technology ? (2); voice technology WLAN (1)
```

- **Voice**: no CS domain (CS detached) and IMS not registered → there is **no voice path at all**
  (no VoLTE, no CS fallback). The dialer opens and dials, the call never gets audio because it cannot
  be set up. (`callservicesd` / `InCallService` both load `libhakios-calls`; routes are registered:
  `hakios.speaker`, `hakios.receiver` — so the audio side looks ready.)
- **SMS**: CS detached and IMS SMS not usable (`SMS technology ? (2)`) — same reason, sending fails.
- **Mobile data**: at the kernel level the session is UP and DHCP completes — so the "data doesn't work /
  the switch turns itself back on / hotspot grey" symptoms are above the modem: the iOS side does not
  see the data connection as available.

Other observations:

- `mpss: nas: REGISTERED WITH A NETWORK, network ` — the operator name in the kernel log is still empty
  (the `Current PLMN` name arrives later); the status-bar name comes from the CARRIER BUNDLE path and
  is correct after the `nas.c` fix (`中国移动 LTE`).
- `IMSA: IMS IS NOT REGISTERED (0)` repeats at 20:45 and later; IMS PDN is up but the IMS registration
  itself never succeeds.
- Earlier smaller runs (before the full log) showed `mpss: nas: REGISTERED WITH A NETWORK … 1 bars` plus
  `NAS NOT THERE` in one run; the current full log has no `NAS NOT THERE`.

## 4. Other notes

- 120 Hz: maintainer says there are **two display manufacturers** — matches the tester's finding
  (`xiaomi p2 42 02 0a` vs `xiaomi p2 42 0d 0b`; see `findings-4-120hz.md` for both timing-switch
  command sets from the phone's DT).
- `fb_threads=7` (from 4) gives a noticeably smoother 60 Hz UI; the 8th core is the loader's (developer:
  it stays on while iOS runs, likely the idle-heat source).
- `wifid … XPC: connection recovery timed out` once at 21:07:29.
- PR #1 (`nas.c` + `install-system.sh`) is open; the `check` workflow is awaiting maintainer approval.
