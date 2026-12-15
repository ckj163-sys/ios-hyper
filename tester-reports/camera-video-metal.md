# Camera / video: capture works, rendering and encoding fail

Device/build as in README (main 824fac3).

## Camera capture works

Both cameras deliver frames:

```
hakios: camera: the device made: two streams, the back camera and the front one
cam8: ==== the front OV50M: CSIPHY 4 D-PHY 4 lanes, 4096 x 3072 ====
hakios: camera: PrimaryScaler: the first picture given (1920x1080 420f)
```

In a **Douyin video call, the other phone can see the iOS side's front and back camera video** — so capture,
encoding and sending of that stream work. On the iOS side **nothing is rendered**: neither the local preview nor the
remote phone's video (so the preview/remote path, i.e. Metal, is what fails, not the camera).

## Douyin / Bilibili: video render pipelines are refused by the Metal layer (metal2vulkan)

* Earlier runs: 16 render pipeline creations refused with `Unsupported(HandleAsPointer, needs NotRepresentable, ...)`.
* Device feature queries have no answer (the apps test them before creating pipelines):

```
native-metal: no device answer: the device has no answer for gpuCoreCount
native-metal: no device answer: the device has no answer for maxVertexAmplificationCount
native-metal: no device answer: the device has no answer for maxComputeThreadgroupMemory
native-metal: no device answer: the device has no answer for isLargeMRTSupported
native-metal: no device answer: the device has no answer for supportsComputeCompressedTextureWrite
native-metal: no device answer: the device has no answer for supportsConditionalLoadStore
```

* Also seen repeatedly:

```
metal2vulkan: no-copy buffer refused: no-copy buffer: Unsupported(Unsupported { feature: HostMemory, needs: NotRepresentable ... })
metal2vulkan: the driver refused an import: ERROR_INVALID_EXTERNAL_HANDLE (error)
metal2vulkan: host memory refused at .../metal2vulkan-runtime/src/host_memory.rs:571
metal2vulkan: binary archive refused: BinaryArchive(InvalidFile { path: "/System/Library/Frameworks/QuartzCore.framework/default.metallib" ... })
```

* Bilibili: `2733` decoded frames, 0 dropped, 30 fps, but the video is shown frozen on the first frame (audio plays) —
  decode works, presentation/render does not.

## QQ: camera start → shader compile failures → H.264 encoder / scaler driver missing → QQ exits

Timeline from one run (QQ pid 683):

```
23:37:48.277 QQ: Failed to compile vertex shader
23:37:48.277 QQ: Failed to compile fragment shader
23:37:48.303 hakios: camera: the device made: two streams, the back camera and the front one
...
23:38:00.470 HakiosMetal[QQ 683]: stderr: [CreateH264Encoder:487] ERROR: ...
23:38:00.470 HakiosMetal[QQ 683]: stderr: IOServiceMatching failed for: AppleM2ScalerCSCDriver
23:38:00.544 WiFi monitor: com.tencent.mqq exited          (no hakios: crash / signal line)
```

So QQ's camera start fails in the video pipeline: Metal shader compilation fails, the H.264 encoder cannot be
created, and the `AppleM2ScalerCSCDriver` IOService (color-space conversion / scaler) is missing. Douyin's send path
works, so (some) encoding exists for it; inside QQ it does not.

Also seen (`kIOSurfaceMethodSetCoreVideoBridgedKeys failed: e00002c7`).

## Other observed errors

* `ERROR: Unrecognized attribute string flag '?' in attribute string "T@"NSString",?,R,C" for property debugDescription`
  (seen in QQ's stderr several times; looks like ObjC property-attribute parsing).
* `objc[...]: Weak reference loaded from ... contains ... which is not in the weak references table` (QQ).

## Reproduction

1. Douyin → video call with another phone: the other phone sees the iOS camera, the iOS side shows no video at all.
2. QQ → start a video/camera feature: QQ exits after ~12 s; the log has the stderr lines above.
3. Take the log with the five-finger hold right after the event.

These are Metal-layer / video-encoder gaps, not the camera driver.
