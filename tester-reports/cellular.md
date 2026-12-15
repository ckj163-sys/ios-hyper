# Cellular reports (China Mobile / China Unicom)

Device/build as in README. Upstream `main` 824fac3; boot args `fb_threads=7 modem_ipa_filters_off=1`.

## What works now (China Mobile, 460-00)

* Registration (LTE), calls/SMS and mobile data work on the China Mobile SIM.
* The IMS APN fix from PR #3 (`open the IMS data connection to the APN the modem asks for`, rebased with the review's
  changes in 77e3134 — profile 3 is kept when it already names the APN; otherwise the APN by name) is in the build.
* Data session log: `mpss: wds: ... THE DATA SESSION IS STARTED (handle ...)`; the cell link reports `session up`.

## Remaining issue 1 — data-session start depends on the modem's data-profile database (which is global)

The modem's 3GPP data-profile list is **not per SIM**: it keeps the APNs of whichever SIM was last configured by
Android. After using the China Unicom SIM in HyperOS, the list on the modem was:

```
mpss: wds: the modem has 6 3GPP data profile(s)
mpss: wds: profile 1 (type 0): ""   (Get Profile Settings: APN "3GNET", PDP type 3)
mpss: wds: profile 2: APN "3GWAP"   profile 3: APN "WONET"
mpss: wds: profile 4: APN "IMS"     profile 5/6: APN "SOS"
```

With the China Mobile SIM then inserted in iOS, the normal data start (`IPv4`, the default profile, no APN/profile
TLV) is refused:

```
mpss: wds: about to start the data session (IPv4, the default profile)
mpss: wds: < answer 0x20 ... result 1, error 14 ... call end reason 3
mpss: wds: the data session is refused for now: result 1, error 14, call end reason 3 (will retry)
```

QMI protocol error 14 is `CallFailed`; the verbose call-end reason in the answer is `(3, 1042)` = Call Manager
`CM_ACL_FAILURE` (the ACL check is the profile's APN). The China Mobile IMS PDN request also stops being asked by
the modem in this state (same profile mismatch).

Workaround that works on the phone: boot HyperOS with the SIM inserted, let mobile data connect once (Android
configures the modem's profiles for that SIM), then reboot into iOS **without changing the SIM** — data and IMS work.

Suggested proper fix: the port should configure/select the data profile itself per SIM/PLMN (CMNET for 460-00,
3GNET for 460-01) or start with the appropriate profile index/APN, instead of relying on the profile database
Android left behind. (We did not verify the profile-index start cleanly yet — see issue 2.)

## Remaining issue 2 — China Unicom (460-01): data refused, IMS never starts

Registration and 5G are fine (`mpss: nas: REGISTERED WITH A NETWORK (460-1)`, NR signal); the data session is refused
even with the operator's APN:

```
mpss: wds: about to start the data session (IPv4, APN 3gnet)
mpss: wds: the data session is refused for now: result 1, error 14 ... (verbose (3,1042) CM_ACL_FAILURE)
```

* the Unicom SIM's only 3GPP profile is index 1, APN **"3GNET"** (upper case), PDP type 3 (IPv4v6);
* trying the APN by name in lower case (`3gnet`) was refused — the ACL seems to match the profile's APN string
  exactly (case included). A start with TLV 0x31 = profile 1 (the modem's own listed profile) was attempted but the
  test was contaminated by another branch in our local code (a boot-arg APN guess pre-empted it) — **not verified**;
* periodic `imss: IMS settings sent` (every 10 s, 12 times in a run) did **not** make the modem request the IMS PDN
  (`the modem asks for the data connection` count 0; `IMS REGISTRATION: REGISTERED` never appears) — unlike the
  China Mobile case, where the modem asks for the IMS PDN right after registration when its profiles are the SIM's.

Open questions: does the Unicom IMS stack need a different IMS-setting value set, or is it the profile database /
APN again? Is the correct fix to write the profile (WDS Modify/Create Profile) per SIM?

## Remaining issue 3 — 5G display / signal state (we reverted the local fixes at the user's request)

Against upstream main 824fac3 the 5G indicator drops to LTE after a few seconds: the NAS NR leg's strength TLV
(0x17) was present but the strength value was the invalid 0x8000 (-32768); code treated it as "NR lost" and cleared
the NR type. Local patch (not upstream): presence of TLV 0x17 sets NR up even with the invalid strength, repeated
misses clear it. Verified: with the patch NR stayed at -81 dBm / 4 bars; without it: `typeStr` switches between
5G and LTE.

Also observed: at boot the legacy LTE signal answer from radio 0 is garbage (`radio=0`, `-128 dBm`, 1 bar) and the
status bar briefly showed it; ignoring radio 0 fixed it in the local build. And when the SIM is removed, the status
bar keeps showing 5G/full bars — the kernel never clears the cellular state when the UIM says no card (not fixed).

## Existing fixes from PR #3 (for reference)

* **IMS APN by name**: the modem asked for the IMS PDN with APN "ims"; the code used profile 3, which on the
  China Mobile SIM is CMNET, so IMS came up on CMNET and never registered. Now the APN from the modem's request is
  stored (`static char ims_apn[64]`) and the start uses TLV 0x14 with it (profile 3 kept when it already names the
  APN, per the review change). Verified: IMS REGISTERED, calls/SMS work.
* **Late registration**: the boot `step_nas` waited 90 s for registration before sending the IMS settings; on weak
  signal registration arrived later. Now `nas_changed` sends the IMS settings (when the NAS is up and IMS is not
  registered) and looks up the imss/imsa clients again when they were missing (`call_probe_again`).
* **IPA filter crash on China Mobile** (`modem_ipa_filters_off=1`): the modem asserts
  `ipa_ipfltr.c:2837:IPA Assert: pkt_hdr != NULL failed` when adding the IPv6 ND filter rules; the boot arg skips
  them. Data/IMS then work, though the root cause is still open.
