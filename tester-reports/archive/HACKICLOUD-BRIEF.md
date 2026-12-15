# 给黑苹果那边 DeepSeek 的交接：用 HackiCloud 让 HakiOS(iOS) 登录 iCloud

写给：黑苹果（Intel Hackintosh，macOS 13+）上的那个 DeepSeek 助手。
手机这边的情况我先交代清楚，你只需要看“你要做什么”那一节。

## 背景（手机这边）

- 手机：Xiaomi 17 Pro Max（codename `popsicle`），Snapdragon 8 Elite Gen 5，解锁 BL，KernelSU root。
- 系统：HyperOS `OS3.0.318.0.WPBCNXM`（Android 16）启停，iOS 27 由 DSU（128 GB）启动，用的是 melvincarroz/ios-hyper 移植（代码里叫 HakiOS）。
- 当前 iOS 构建：repo `70ca800` + `0b9019e`（空闲核 retention）、`ef33be6`（CPU 频率）、`0dcda67`（loader 核休眠）、`652f51f`（120 Hz 修复）等；
  `boot_b` sha256 `d45c194831ea573f3477da43fd821948bd60c751980ffa87cb080a426854d47b`；
  系统镜像 `system27.apfs` sha256 `5b06dd25…`（en+zh，中文键盘正常）；DSU 128 GB installed + disabled；
  `BOOT_ARGS_EXTRA=fb_threads=7`（`fb_hz` 默认 120）。
- 手机侧 ADB 从一台 Windows/WSL 机器操作（有 root），启动菜单是 slot b 的 loader：音量键选 iOS / HyperOS。
- 手机目前状态：在 HyperOS（Android）下；要进 iOS 时用菜单选 iOS。
- 已经确认可用的：中文界面/输入法、Wi-Fi、蓝牙、GPS、传感器、Face ID、相机拍照、扬声器、麦克风、背屏、关机（真正关机）、五指长按取日志等。
- 已知未解决的：蜂窝语音/短信/数据（中国移动：CS detached、IMS 未注册）、相机录像播放、抖音/B站视频第一帧、测距仪闪退、120 Hz 之外的发热、App Store 等。
- 我们要解决的就一个：**让 iOS 的“设置 → Apple ID / iCloud”能正常登录**（开发者 melvincarroz 建议用 HackiCloud）。

## 你那边是什么

- Intel 黑苹果，macOS 13+，Apple 账号能在这台 Mac 上正常用（Mac App Store / 系统设置能登录）。
- HackiCloud 的 README 说得很清楚：**原生执行在 Intel + macOS 26.6 上测过**（Apple Silicon 只编过没跑过）。所以黑苹果是可以的。

## HackiCloud 是什么（一句话）

Mac 上跑一个本地 USB bridge，用 Mac 自己已经登录的 Apple 账号做原生 AuthKit 认证，手机通过 USB（服务端口 19802，usbmux 通道）调用；不走公网；**Apple ID 密码和验证码只在手机上输入**。

## 关键风险/兼容性（先看这个，别急着刷）

HackiCloud 的 `patch-boot` 目前只支持 **Poco X6 Pro/duchamp** 的 boot 布局（Android boot header v4、legacy LZ4、内嵌 `redwood` APFS bootstrap、md0/md1、可选 VTBL），并且要求：

- 手机 kernel 里已经有 `/dev/hakios-usbmux`；
- loader 里带 `usb=2`；
- 手机有 `/var/jb` 和 `jb_control`。

我查过 ios-hyper 仓库（`70ca800`）：**没有 `hakios-usbmux`、没有 `usb=2`、没有 port 19802** 的代码。这意味着：
1. 拿我们现在的 `boot_b` 去 `patch-boot`，很可能是被拒绝（“不支持这种布局”）；
2. 如果被拒绝，**需要等开发者 melvincarroz 给 popsicle 的 HackiCloud 适配**（或更新仓库），不要硬刷、不要改 boot 布局；
3. 可以先做的是：Mac 上把 HackiCloud 构建好、`doctor --native-check` 跑通、把 boot 镜像传过来让我试 `patch-boot`，把它的报错发给开发者看。

## 你要做什么（按顺序）

1. **确认 Mac 环境**：macOS ≥13、Python ≥3.9、Xcode 或 Command Line Tools（要能 `xcrun --sdk iphoneos --show-sdk-path`，即需要 iPhoneOS SDK）、`brew install lz4`；系统里已经登录 Apple ID，App Store 能正常用。
2. **克隆并阅读**：
   ```sh
   git clone https://github.com/SuperProgramer64/HackiCloud
   cd HackiCloud
   ```
   至少看 `README.md`、`docs/BOOT-USB.md`、`docs/VALIDATION.md`（还有西班牙语 `docs/REQUISITOS.md`）。
3. **构建 + 本机自检**（不会读密码/不发起登录）：
   ```sh
   ./hackicloud.sh build --ios-sdk "$(xcrun --sdk iphoneos --show-sdk-path)"
   ./hackicloud.sh doctor --native-check
   ```
4. **拿手机的 boot 镜像**：我这边有 `boot_b`（100 MB，sha256 `d45c1948…`），也可以从手机读。先跑：
   ```sh
   ./hackicloud.sh patch-boot --image <boot_b.img>
   ```
   看它是否接受这个布局；会输出 `*-HackiCloud-USB.img` + JSON 报告；**无论成功失败，把输出/报错发回来**。
5. **如果 patch 成功**：
   - 把生成的镜像给我（我刷进 slot b，或我用 `dd` 写到 boot_b）；
   - 重启进这个 boot（`usb=2`），USB 连 Mac；
   - Mac 上 `./hackicloud.sh usb-host` 保持运行（另一个终端）：
     ```sh
     ./hackicloud.sh install --reuse-existing    # 优先；手机已有 HakiOS bridge 时
     ./hackicloud.sh run --reuse-existing
     ```
     或新装流程（实验性）：`./hackicloud.sh install --dry-run` → `--restart-auth` → `run`；
   - 手机上：**设置 → 登录 Apple ID**，密码/验证码只在手机上输入；
   - 确认 Mac 与手机时间差 < 30 s（工具会在启动时同步）；
   - 可选：`./hackicloud.sh enable-catalog --storefront cn`（只是目录，不代表能下载 App）。
6. **报告**：doctor 结果、patch-boot 是否接受我们的 boot 布局 + 报错、usb-host/install/run 的日志、是否需要手机侧配合。**不要**把 Apple ID 密码、验证码、enrollment/snapshot 之类发到聊天里。

## 安全提醒

- 账号密码、验证码**只在手机“设置”里输入**，不发终端、不发聊天、不发文件。
- HackiCloud 的本地状态文件是私密的（权限 0600），不要外传。
- 这是开发中的工具，不是普通 iCloud 实现；先验证能否连上、再谈账号。

## 给开发者的同步

若 `patch-boot` 不支持 popsicle：让用户把报错原文转给 melvincarroz，问“HackiCloud 是否已有 popsicle/Xiaomi 17 Pro Max 的适配，或需要什么（内核 usbmux 设备 + loader usb=2 + /var/jb）”。这一步不刷机、无风险。

## 手机这边能随时配合

- 进 iOS/HyperOS、刷 boot_b、读 93 MiB 日志、五指长按取日志等，都可以让手机这边的 DeepSeek 做。
- 需要哪个镜像/文件（`boot_b`、完整日志、当前 `ios-hyper` 仓库状态）说一声，我这边给你路径或传文件。
