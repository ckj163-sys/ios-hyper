# Settings: Cellular Data switch, About (IMEI / modem firmware), missing options

Device/build as in README. In this port there is no real CommCenter: `components/cellular/cellular.m` answers the
CoreTelephony queries with a stand-in (a "fake CommCenter" proxy). Settings pages that have no answer show nothing,
are read-only, or are missing.

## Cellular Data switch (Settings and Control Center) is display-only

Observed (China Mobile, data up):

* the switch can be toggled; after leaving and re-entering the pane it shows **on** again;
* the value shown comes from our getter (`_isCellularDataEnabled:` / `PSUICoreTelephonyDataCache isCellularDataEnabled`)
  which reads `kern.hakios.cellular_data` — i.e. the kernel's session state;
* a flip does not reach the kernel: the log shows no `data switch` line and no `mpss: wds: data off` line.

Local work (uncommitted, not in upstream):

* kernel: writable sysctl `kern.hakios.cellular_data_wanted`; on 0 it sends WDS `Stop Network Interface` (0x21) with
  the session handle and sets `cellular_data = 0`; on 1 the session is started again. Verified working from the
  Control Center path (`hakios-cell: SpringBoard[...]: data switch: kern.hakios.cellular_data_wanted = 0` and
  `mpss: wds: data off: the session is stopped` / `data allowed`).
* `cellular.m`: `_setCellularDataEnabled:specifier:`, the Control Center `_toggleState`, and a generic
  `PSListController setPreferenceValue:specifier:` interception (for keys containing `CellularData`) write the
  sysctl; the UI shows the *wanted* state so the switch does not bounce back while the kernel stops asynchronously.
* Remaining problem: the `PSUICellularDataSpecifier` hooks install only sometimes (`PSUICellularData...
  hooked` lines missing in some Preferences runs; the class is loaded later than the dylib init), and on iOS 27
  the Settings layout changed (`CELLULAR_DATA_OPTIONS_GROUP`, `MOBILE_DATA_SETTINGS`, ...) so the switch may be a
  different specifier. A hook-install retry loop (every 0.5 s for 20 s) and the generic PSListController
  interception were added locally but the user chose to stop on this for now.

## About page: IMEI / modem firmware missing

* Kernel reads the IMEI from the modem: QMI DMS `Get IDs` (0x25, TLV 0x11) → `kern.hakios.cellular_imei`
  (log: `mpss: dms: the IMEI was read (15 characters, not logged)`). Not logged (privacy).
* The About page does **not** ask the CommCenter proxy for mobile equipment info: a full Preferences run shows
  `getSubscriptionInfo:`, `sendRequest:completionHandler:`, `getActivationPolicyState:`,
  `dataUsageForLastPeriods:completion:`, ... but **no `getMobileEquipmentInfo...`**. The hook we added in the fake
  CommCenter for `getMobileEquipmentInfo:` / `getMobileEquipmentInfo:completion:` was never called.
* `AboutSettings.bundle/AboutSettings` contains the strings `CTMobileEquipmentInfo`, `mobileEquipmentInfo:` and
  `Reading IMEI from CTMobileEquipmentInfo`, so it likely reads a `CTMobileEquipmentInfo` object by another path
  (PSUI cache / private method), not via the proxy.
* What About does show now: carrier name and carrier bundle version come from our hooks (`About: carrierName: ...
  ours d8-e`, `About: carrierBundleVersion: ... ours 72.0.1`).
* Missing: IMEI, modem firmware version (`_CTServerConnectionCopyFirmwareVersion` is in AboutSettings' imports),
  ICCID/IMSI, etc.

## Other Settings gaps

* Many cellular pages/options are absent because the fake CommCenter does not answer (or answers nil): network
  selection, voice & data, 5G options (there is no Settings UI for a 5G switch; a kernel sysctl
  `kern.hakios.cellular_5g` was written locally, no UI), APN, carrier updates, etc.
* Notifications → "Tracking notifications": opening it crashes Settings (one item without an icon; likely a Find My
  accessory stack that is absent). Not fixed.
* Settings app list is broken.
* App Store downloads: login works but downloads fail (a user routine / pre-step missing; IPA installs from
  decrypted IPAs were used instead).

## Local (uncommitted) work that is not upstream

* `drivers/board/mpss.c`: `cellular_data_wanted` sysctl + WDS stop/start; IMEI read (DMS Get IDs) and sysctl.
* `components/cellular/cellular.m`: switch write-through (Settings + Control Center, PSListController fallback),
  wanted-state display, IMEI equipment-info answer (not reached by About yet), hook retry.
