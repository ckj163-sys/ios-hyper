# Brief for the agents fixing Douyin and Bilibili (2026-12-15)

Device: Xiaomi 17 Pro Max (`popsicle`), HakiOS/ios-hyper on iOS 27 (DSU), repo `a05035a` + small-root build
with `STORE_COUNTRY=143465`. System image unchanged (`5b06dd25…`), `BOOT_ARGS_EXTRA=fb_threads=7`.
Both apps are installed from decrypted IPAs (not App Store); both show **audio working, video frozen on the
first frame**.

## What the logs already show

Full run log of a test (13 686 lines): `F:\ios-hyper\handoff7\crash-log-full-13686.txt` (redacted;
captured after the test with the five-finger hold, read from slot b at 93 MiB).
Handoff: `F:\ios-hyper\logs\HANDOFF-7-video-apps.md`.

### Bilibili (`bili-universal`)

Decode is fine — `videocodecd` decoded the whole clip, no drops, no failures:

```
hakios: video: videocodecd[267]: start avc1 1280x720 record 50 bytes: open 0 (4 threads)
hakios: video: videocodecd[267]: first decode: 14634 bytes, flags 0x0
MiniIOSurface: opened by videocodecd[267], type 0
kIOSurfaceMethodSetCoreVideoBridgedKeys failed: e00002c7
hakios: video: videocodecd[267]: 420v 1280x720: pool 0x1014a10f0 (attributes 0)
hakios: video: videocodecd[267]: first picture 1280x720 yuv420p
hakios: video: videocodecd[267]: 600 frames: 600 shown, 0 dropped, 0 failed, 33.59 ms each
…
hakios: video: videocodecd[267]: end: 2733 frames, 2733 shown, 0 dropped, 0 failed
```

So the app receives decoded frames (2733 @ 30 fps) but the picture does not advance → present/render path
in the app, not decode. No Metal pipeline refusal for bili; only
`native-metal: no device answer: the device has no answer for gpuCoreCount / maxVertexAmplificationCount`.
First thing worth checking: the app's layer path (AVPlayerLayer / AVSampleBufferDisplayLayer /
CVMetalTextureCache from an IOSurface), and the `kIOSurfaceMethodSetCoreVideoBridgedKeys` failure above.
The same run's System Check (GPU Check app) showed **`coreimage.eagl` FAIL** (OpenGL-backed CIContext
returns wrong colours) and **`scenekit.gles2.snapshot` FAIL** (black snapshot) while CIFilter/SceneKit
Metal paths pass — possibly related OpenGL-layer problems.

### Douyin (`Aweme`, `com.ss.iphone.ugc.Aweme`)

Melvin's note: **"Metal hasn't been granted to the process"** → likely the instant fix. In the log:

```
HakiosMetal[Aweme 414]: metal2vulkan: … native-metal: render pipeline refused:
  render pipeline: Unsupported(Unsupported { feature: HandleAsPointer, needs: NotRepresentable,
  location: Some(Function { func: "pro_lookup_512x512_plane_count_2" … "frag_common_shader_target_1_plane" …
HakiosMetal[Aweme 414]: metal2vulkan: last stderr: ERROR: Unrecognized attribute string flag '?' in attribute
  string "TB,?,N" for property isCommerceCamera
```

(26 refusals in Aweme, 41 in `backboardd`, all `HandleAsPointer`). Aweme was in the foreground
00:30:51–00:33:20; a second decode session at 00:33:13 shows only
`end: 37 frames, 37 shown, 0 dropped, 0 failed` — decoding stopped early.

The same run: no GPU hang (`hang blame` absent), thermal 80.3 °C at step 7/9. Device log at 93 MiB is
written on five-finger hold (1.5 s) or iOS Shut Down → read from HyperOS with
`adb exec-out su -c 'dd if=/dev/block/by-name/boot_b bs=1048576 skip=93 count=2'`.

## Control

On the same boot, Safari plays a plain 720p H.264/AAC MP4 (served over HTTP) **normally** — so the
system decode + display path works; the issue is specific to these apps (and to Douyin's Metal path).
