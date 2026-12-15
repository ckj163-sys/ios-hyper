# Handoff 7 — Douyin / Bilibili: audio plays, video frozen on the first frame (2026-12-15 00:45 CST)

Build: `main` at `652f51f` + `BOOT_ARGS_EXTRA=fb_threads=7` (no `fb_hz`; 120 Hz default now); `boot_b` sha256
`de59416b…`; system image `5b06dd25…` (en+zh); DSU 128 GB. Log captured with the five-finger hold at
00:35 (13 686 lines, full run). Apps: Douyin (`Aweme`, `com.ss.iphone.ugc.Aweme`) and Bilibili
(`bili-universal`, `tv.danmaku.bilianime`), installed from decrypted IPAs.

## Symptom

Both apps play **audio normally**, the video shows the **first frame and never advances**. The phone was
not laggy during the test (it's still the earlier 120 Hz build; the low-battery throttling was over).

## What the log shows

**The decoder works.** `videocodecd` (with `libhakios-videodec` injected: `hakios: video: mediaplaybackd[460]:
registered avc1 0, hvc1 0`, `videocodecd[267]: create avc1: 0`) decoded the video cleanly:

```
hakios: video: videocodecd[267]: start avc1 1280x720 record 50 bytes: open 0 (4 threads)
hakios: video: videocodecd[267]: first decode: 14634 bytes, flags 0x0
MiniIOSurface: opened by videocodecd[267], type 0
kIOSurfaceMethodSetCoreVideoBridgedKeys failed: e00002c7
hakios: video: videocodecd[267]: 420v 1280x720: pool 0x1014a10f0 (attributes 0)
hakios: video: videocodecd[267]: first picture 1280x720 yuv420p
…
hakios: video: videocodecd[267]: 600 frames: 600 shown, 0 dropped, 0 failed, 33.59 ms each
hakios: video: videocodecd[267]: 1200 frames: 1200 shown, 0 dropped, 0 failed, 33.13 ms each
hakios: video: videocodecd[267]: 1800 frames: 1800 shown, 0 dropped, 0 failed, 33.16 ms each
hakios: video: videocodecd[267]: 2400 frames: 2400 shown, 0 dropped, 0 failed, 37.52 ms each
hakios: video: videocodecd[267]: end: 2733 frames, 2733 shown, 0 dropped, 0 failed
```

That 1280x720 session ran 00:31:38 → 00:33:13, right after Bilibili came to the front (Bilibili started
at 00:31:37). **2733 frames decoded, 0 dropped, 0 failed, ~33 ms each (30 fps)** — so for Bilibili the
decode is fine and the frozen first frame is in the **presentation path** (what videocodecd gives the app,
the app's AVPlayerLayer / AVSampleBufferDisplayLayer, or the IOSurface → display path).

Note the one error right after the decoder opened its surface:
`kIOSurfaceMethodSetCoreVideoBridgedKeys failed: e00002c7`. (And `bili-universal: native-metal: no device
answer: the device has no answer for gpuCoreCount / maxVertexAmplificationCount` earlier — those are only
queries, the app kept running.)

**Douyin (`Aweme`) is different: its Metal pipelines are refused.** 26 refusals:

```
HakiosMetal[Aweme 414]: metal2vulkan: c0/0 d0 p10 x8 R0 D0 F0 M0 C0 B0 native-metal: render pipeline refused:
  render pipeline: Unsupported(Unsupported { feature: HandleAsPointer, needs: NotRepresentable,
  location: Some(Function { func: "pro_lookup_512x512_plane_count_2" | … "frag_common_shader_target_1_plane" …
HakiosMetal[Aweme 414]: metal2vulkan: last stderr: ERROR: Unrecognized attribute string flag '?' in attribute
  string "TB,?,N" for property isCommerceCamera
```

(also 41 refusals in `backboardd`, same `HandleAsPointer` feature.) Aweme was in the foreground
00:30:51–00:33:20; a second decode session appeared at 00:33:13 (`create avc1` / `start avc1 1280x720` /
`end: 37 frames, 37 shown, 0 dropped, 0 failed`) — so Douyin's video did decode 37 frames, then stopped.

**Other lines from the same run:** the phone was not thermally stuck at the time (`thermal: the guard:
803 tenths C: step 7 of 9`); no GPU hang (`hang blame` absent); no jetsam. At 00:33:20 runningboardd
SIGKILLed a large batch of processes (`SpringBoard`, widget extensions, `bili-universal`, `Aweme`, …) —
that is the five-finger return path, not a crash.

## Control: Safari plays video fine

A 20 s 720p H.264/AAC MP4 (`testsrc2` + sine) was served over HTTP and opened in Safari on the same
boot: **video plays and audio plays normally**. So the system decode + display path (VideoToolbox →
WebKit → display) works; the failure is specific to the two apps.

That leaves two candidates:

- Bilibili: its own presentation layer (decoded frames come back 2733/0/0 from `videocodecd`, so the
  app receives frames but does not advance the picture). Possibly its video layer path (AVPlayerLayer /
  AVSampleBufferDisplayLayer / CVMetalTextureCache from an IOSurface) — note
  `kIOSurfaceMethodSetCoreVideoBridgedKeys failed: e00002c7` at decoder init.
- Douyin: `HandleAsPointer` pipeline refusals (26×) and the `isCommerceCamera` attribute-string error.

## Question for the maintainer

- Why does a decoded video stay on its first frame in Bilibili when `videocodecd` shows 600/1200/…/2733
  frames shown with no drops or failures, while Safari on the same boot plays H.264/AAC fine?
- Does the `HandleAsPointer` pipeline refusal (26× in Aweme, 41× in backboardd) matter for video playback
  on Metal, or is `isCommerceCamera` only a camera/beauty path?

Full log: `crash-log-full-13686.txt` (13 686 lines, ~1.4 MB, `identity=` / serial / ECID redacted).
