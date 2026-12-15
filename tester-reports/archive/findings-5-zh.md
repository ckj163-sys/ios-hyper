# 简体中文界面：已解决（2026-12-14 10:50 CST）

## 原因

镜像构建时被主动裁成了英文：`darwin/tools/mkimage26.py`

```python
LOCTABLE_KEEP = ('en', 'Base', 'English', 'en_US', 'en_GB')
```

`--prune` 会把每个 `.loctable`（iOS 16 起字符串都在这里）里非英文的键删掉，`english_lprojs()`
也只重建英文的 `.lproj` 空目录——所以系统里根本没有中文字符串，设置里加了语言也只能回退英文。

## 改动

`mkimage26.py` 两处白名单加入 `zh_CN` / `zh_TW` / `zh_HK`：

- `LOCTABLE_KEEP`（保留字串表的键）
- `english_lprojs()` 的 `keep`（重建 `.lproj` 目录，CoreFoundation 靠它知道语言存在）

然后 `STEP=system ./ios-hyper-build.sh` 重编镜像。

## 结果

- 新镜像 5.26 GB（原 5.25 GB），数据区从 8.37 GB 开始，放得下；
- `zh_CN.lproj` 2737 个、`zh_TW` 2741 个，`.loctable` 键里有 `zh_CN/zh_HK/zh_TW`；
- sha256 `ddd963af643f7373191afa40bbf53b79563bff93b8134f25b7ee585f179e38fd`；
- 写入方式：`gsi_tool wipe` → `install-system.sh … 128` → 手动 `gsi_tool disable`
  （安装脚本又在 `write system 100%` 后被 gsid 的一次性启动打断，最后两步没跑到；DSU 本身是好的）。

设置 → 通用 → 语言与地区 → 简体中文，切换生效。

## 注意

这次是**整盘重写**（wipe + 128 GB），iOS 里的数据清空了。以后改系统镜像若还要 wipe 很浪费，
值得把 loader 的 `oem dsu patch`（按 4 KB 偏移分块写入、读回校验）配一个主机端脚本，
之后镜像更新就是 5–10 分钟且保留数据。
