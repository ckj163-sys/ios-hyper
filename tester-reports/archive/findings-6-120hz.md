# 120 Hz：三次尝试的结果（2026-12-14 11:20 CST）

## 结论先说

面板切换命令本身**是对的**，但一发出去接口就停（`0 frames in 1000 ms`），三次不同做法都没能让画面回来。
差的是 **DSI 控制器那一侧**：Android 切刷新率时不只是给面板发命令，还要重配 INTF 的 TE / autorefresh
（`sde_connector` 的模式切换路径），port 里没有这一段。

## 已确认的事实

1. **两个 timing 节点几乎完全相同**（本机 `p2 42 0d 0b`）：

   | 属性 | 120 Hz 节点 | 60 Hz 节点 |
   |---|---|---|
   | `qcom,mdss-dsi-panel-framerate` | `0x78` | `0x3c` |
   | `cell-index` | `0x00` | `0x01` |
   | `panel-clockrate` | `0x47680780` | 同 |
   | h/v porch、pulse、border、sync-skew | 全同 | 全同 |
   | DSC（slice 600、8bpp/10bpc、2 per pkt） | 全同 | 全同 |

2. **四个 `0d 0b` 面板变体**（DT 里 4 个副本）的 120 Hz / 60 Hz 切换命令**逐字节相同**，所以不存在“选错变体”的问题。
   本机面板：`/proc/cmdline` 的 `msm_drm.dsi_display0=qcom,mdss_dsi_p2_42_0d_0b_mp_prim_dsc_cmd`，
   `dmesg` 里 `[xiaomi p2 42 0d 0b prim mode dsc dsi panel]`。

3. 代码里原来那张 `panel_hz_120` 是 `p2 42 02 0a` 面板的序列（`f0 55 aa 52… 6d 00`），与本机不同。

## 三次尝试（都只改 boot_b，都可回退）

| # | 做法 | 结果 |
|---|---|---|
| 1 | 把 `panel_hz_120` / `panel_hz_60` 换成从本机 DT 取出的 `0d 0b` 序列 | 仍然黑屏、只剩 logo，界面不刷新 |
| 2 | 再给每条命令之间加 17 ms（模拟一帧的节奏，DT 里每条都有自己的 wait 标志） | 同上 |
| 3 | 放弃切换、`fb_hz=60` + `fb_threads=8`（8 核拷帧） | 仍能进系统，手感差别不大，机身更热 |

第 3 条说明：**卡的主因不是面板刷新率**，而是显示通路每帧靠 CPU 拷进面板内存（`MiniIOMobileFramebuffer.cpp`
的 `fb_double`/`drawRows` 就是干这个），多给几个核也只是把这条 CPU 路径摊开一点。

## 要修 120 Hz 需要什么

1. 切完面板命令后，把 INTF（`POPSICLE_INTF1 = 0x0998f000`，见 `backlight.c`）的 TE 检测与 autorefresh
   按新时序重新配置：`0x280 MDP_VSYNC_SEL`、`0x284`、`0x288 SYNC_CONFIG_VSYNC`（bit 20 = 面板 TE 驱动）、
   `0x2b4 AUTOREFRESH_CONFIG`；必要时先关 autorefresh、发命令、再开，并 flush 一帧。
2. 对照 Android 的行为：`mi_disp`/`sde_connector` 的模式切换里那段 `mdss_dsi_ctrl_setup` 与
   `sde_encoder` 的 TE 重配，是这套端口缺的部分。
3. 有了以上两段，再谈“面板是不是本来就 120 Hz”：如果 bootloader 交付时面板就是 120，那么 `fb_hz=60`
   只是“不发命令”，面板仍是 120，真正的瓶颈就是帧生产速度。

## 现在的状态

slot b 已回退到可用镜像（`fb_hz=60`，sha256 `73286f8f8cbf48b3ec4aa48c48749e92e33a0a8fa677fabec45cae13dd499516`），
系统镜像为带简中的 5.26 GB 版本，DSU 128 GB installed + disabled，iOS 数据未动。
