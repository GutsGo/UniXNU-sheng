# UniXNU-sheng 本地定制与上游合入防回归上下文

> **用途**：本文件记录小米平板 6S Pro 12.4 (`sheng`) 本地 fork 相对于上游 `UniXNU/UniXNU-sheng` 的全部自研改动、已预合入的上游 Open PR、跨仓补丁以及历史 Bug 防回归红线。  
> **每次合入 `upstream/main` 之前必须完整通读本文件**，逐项核对冲突点与不变量，避免把已修好的问题重新引回。

---

## 一、设备与数据身份铁律（绝对不可违反）

| 项目 | 固定值 | 说明 |
| --- | --- | --- |
| 设备 | Xiaomi Pad 6S Pro 12.4 (`sheng`, SM8550, 16GB/1TB) | fastboot serial `12cb354` |
| 系统 | 单系统 macOS 27.3 (`26C5035r`) | 用户 `alien` (UID `502`) |
| `unique-chip-id` | `dc63621c`（LE 字节 `1c6263dc`） | 构建环境变量 `UNIXNU_UNIQUE_CHIP_ID=dc63621c` |
| `data_volume_uuid` | `8CEBD766-7672-482B-B6CD-0C04A6BE4B12` | 必须出现在 `package.manifest.json` |
| 原版 `data.dbr` | `/Volumes/POWERDISK/unixnu_work/ci_release_dc63621c/seed/data.dbr` | SHA-256: `2e21e1af4c1564e0420fe7198db785e61fa485a6d5ba4be17197340633d1f525` |

### 四条不可触碰红线
1. **绝不**刷写或擦除 `userdata` 分区。
2. **绝不**在默认启动参数中写入 `data-reset=1`（只允许存在于 UEFI 菜单的二次确认项 `confirm_args`）。
3. **绝不**删除 macOS 内的 `/private/var/.unixnu-aks-keybag-v1`（一旦重建会导致钥匙串/Chrome 登录态与扩展丢失）。
4. **任何新镜像必须先 `fastboot boot` 实机验收通过**，再执行 `fastboot flash boot_a`。

---

## 二、当前分支与已验证基线

| 分支 / Commit | 状态 | 镜像位置 | 说明 |
| --- | --- | --- | --- |
| `feat/v112-smooth-dark-boot` @ `d4adaf8` | **当前已永久刷入 `boot_a`** | `/Volumes/POWERDISK/unixnu_work/release_d4adaf8/` | SHA-256 `ac4e27e7...4cf957`；在 `8e2641e`（Smooth-Dark 引导 + 4 层 DPU + 30–144Hz + True Tone + 深睡栈）基础上修复 30/48/50/90/144 Hz 息屏与深睡唤醒后 NT36532E 面板 FRC (`0xB2/0xB3`) 失步导致的 12 条等距紫白横纹花屏（LP + VFP 双保险恢复） |
| `feat/v112-smooth-dark-boot` @ `8e2641e` | 上一版 Smooth-Dark 归档 | `/Volumes/POWERDISK/unixnu_work/release_8e2641e/` | SHA-256 `f3f8fe68...8b6da8`；在 `f22a765` 基础上新增 OpenCore Smooth-Dark 两行分层引导界面（`macOS` + 官方超椭圆 `HyperOS` 主行大卡片，`Init Data` 高危暗红警示 + `Fastboot` 一键重启 + `Restart` + `Power Off` 次行小胶囊）与 `ShengUfs` 双系统 `unixnu` 分区优先支持 |
| `feat/v112-pro-display-pack` @ `f22a765` | 上一版 4 层 DPU 稳定归档 | `/Volumes/POWERDISK/unixnu_work/release_f22a765/` | SHA-256 `4124a709...7bf22`；合入 `#296/#371/#372/#377/#406/#407` + `GopFramebuffer#34~#37`，撤回 `#409` |
| `feat/v112-deep-sleep-stack` @ `17d36a1` | 上一版单层稳定归档（可随时回滚） | `/Volumes/POWERDISK/unixnu_work/release_17d36a1/` | 过夜实测 12h 息屏合盖仅掉电 9%（~0.28W），单层 DPU 稳定模式，含全套防卡键/深睡/Touch ID/vSMC |

- **本地构建根目录**：`/Volumes/POWERDISK/unixnu_work/local_build/`
- **一键增量构建脚本**：`/Volumes/POWERDISK/unixnu_work/local_build/run_local_build.sh <branch>`
- **注意**：本仓库工作树中 `drivers/Ath12kWifi` 偶有未暂存脏状态，提交代码时**严禁 `git add .` 或把 `drivers/Ath12kWifi` 指针意外提交**（Wi-Fi 改动统一走 `patches/`）。

---

## 三、本地自研定制与历史 Bug 防回归清单

合入 `upstream/main` 时，以下 9 类改动极易在 merge conflict 中被上游覆盖，**必须逐一核查保留**。

### 1. 灵动岛开关（只关常驻灵动岛，保留媒体胶囊）
- **改动位置**：`board.toml`（`MenuBarAgent,583d94,...` signed-text fixup，commit `9a58b05`）
- **历史坑点**：
  - 早期上游曾试图通过 ADT 注入 `oled-panel` / `has-dynamic-island` 属性，会破坏状态栏与布局。
  - **已确认用户偏好**：通过 `board.toml` 的 `MenuBarAgent` fixup 关闭常驻灵动岛，**保留播放视频/音频时的媒体胶囊（NowPlaying pill）**。
- **防回归检查**：
  - `payload.img` 必须包含 `MenuBarAgent,583d94`；
  - `payload.img` / ADT 中**禁止**出现 `oled-panel`、`has-dynamic-island`。

### 2. 22ms 极速亮屏唤醒（消除 600ms 盲等延迟）
- **改动位置**：`package/AppleARMBacklight.cpp`、`package/ShengDpu9Backend.cpp`、`package/display/GopFramebuffer.patch`（commit `126a5a4`、`98c6f7f`）
- **原理**：导出强符号 `_native_legacy_display_has_confirmed_cycle_frame`（由 DPU9 硬件帧锁存确认驱动），替代 `AppleARMBacklight.cpp` 里的弱 stub，唤醒开背光实测仅 `~22ms`。
- **历史坑点**：如果 `GopFramebuffer.patch` 或 `ShengDpu9Backend.cpp` 合并冲突时删掉了该符号导出，背光会静默回退到 weak stub 并触发 600ms 延迟。
- **防回归检查**：`nm kernel.macho` 中 `_native_legacy_display_has_confirmed_cycle_frame` 必须为强符号 `S`（非 `s`）。

### 3. 电源键防丢键与锁屏状态机
- **改动位置**：`package/ShengSleep.cpp`、`package/ShengButtons.cpp`（commit `3691cba`）
- **历史坑点**：锁屏界面短按电源键偶发不息屏、连按几次才反应。
- **防回归检查**：合入 `ShengSleep.cpp` / 按钮驱动时保留短按状态机与锁屏唤醒过渡逻辑，并跑通 `scripts/check-sheng-sleep-host.py`。

### 4. DPU 4 层 vs 单层稳定性权衡（Chrome 视频卡死 / Safari 弹幕卡顿）
- **改动位置**：`package/BootWatchdogPolicy.c`、`scripts/check-vmm-hide-policy-host.py`
- **历史坑点**：
  - 在没有 PR #406 防光标饿死调度器之前，开启 4 层 DPU + `vmm-hide` 隐藏 `WindowServer` 会导致 **Safari 播视频移动鼠标弹幕掉帧**，且 **Chrome 播 B 站/视频页转圈无响应**；退回 `dpu-layers=1` + 移出 `WindowServer`（commit `0d378ef`）可彻底治愈两者。
  - 当前 `feat/v112-pro-display-pack`（`de283dd`）已合入 PR #406/#407 并重新开启 4 层 + `,WindowServer` 供实测。
- **回退预案**：若实测中 Chrome 在 4 层下仍出现视频页卡死，只需在 `package/BootWatchdogPolicy.c` 加回 `dpu-layers=1` 并从 `vmm-hide` 移出 `,WindowServer`（同时更新 `scripts/check-vmm-hide-policy-host.py`），其余所有 PR（30–144Hz、900 nits、True Tone、`#409`、`#371`、`#296`）均完全不受影响。

### 5. 完整 SM8550 平台深睡电源栈（12h 仅掉电 9%）
- **改动位置**：
  - `package/BootWatchdogPolicy.c`：`platform-sleep=1 disp-standby=3`
  - `package/ShengAls.c` & `package/ShengAlsHidService.cpp`（commit `6a5c9ea`、`17d36a1`）：睡眠前通过 `sheng_als_sleep_quiesce` 真正停流 QSH ALS 传感器（将整晚 ADSP 唤醒从 124 万次压降至 16 万次），并在 `ShengAlsHidService`（含 PR #377 新增的 `onCctSample`）中检查 `native_als_hid_sleep_suppressed` 避免睡眠期间发 HID 唤醒事件。
  - `package/ShengSleep.cpp`（commit `6a5c9ea`）：提供 `_sheng_als_sleep_quiesce` / `_sheng_orient_sleep_quiesce` 的 `__attribute__((weak, visibility("hidden")))` 默认桩，确保单独构建或变体链接不报未定义符号。
  - `package/VideoProbe.cpp`（commit `17d36a1`）：VPU 空闲时通过 `QcomPMGR` 主动撤回 `MM1` 投票，避免常驻拉高媒体域功耗。
  - 4 个跨仓补丁（见第四节）。
- **历史坑点**：
  - **切勿盲目合入上游 PR #388**：PR #388 直接写 APPS RSC TCS2，与 PR #408 的 `QcomPMGR` 单一所有者模型冲突；`QcomPMGR` 已经在 Sleep TCS 中撤销 `xo.lvl`/`SN2`/`MM1`。
  - **合并 PR #377（True Tone）时注意**：必须保留 `ShengAls.c` 的 `sheng_als_sleep_quiesce` 以及 `ShengAlsHidService.cpp` 中 `onCctSample` 对 `native_als_hid_sleep_suppressed` 的门控检查（已在 `332375a` 完成融合）。

### 6. 小米官方磁吸键盘防卡键（日常偶发卡死某按键）
- **改动位置**：`package/ShengKeyboardCover.cpp`、`package/ShengSleep.cpp`（commit `fc9fd17`、`17d36a1`）
- **根因**：通过 `ShengTouchpadTiming` 定位到日常使用中 GENI I2C 偶发 `0x8003` (`GeniErrTimeout`)，原超时仅 13ms 且需连续失败 3 次才释放按键，导致丢掉 KeyUp 帧产生卡键。
- **修复内容**：
  - GENI I2C 读帧基础超时从 `10ms` 放宽至 `50ms`（69B 帧约 `53ms`）；
  - GPIO 62 中断帧排空上限从 `2` 提升至 `16`；
  - 单次 `readFrame()` 失败即刻调用 `releaseStuckKeys()`；
  - 息屏 / 唤醒 / 解锁边界（含 `ShengSleep` `WillSleep` 回调）自动清空残留按键。
- **防回归检查**：合入上游任何键盘 PR 时，核对 `ShengKeyboardCover.cpp` 中超时常量、排空上限与 `releaseStuckKeys()` 触发条件未被还原。

### 7. 只读虚拟 AppleSMC（温度/功耗监控）
- **改动位置**：`package/VirtualSmc.h`、`package/ShengThermal.cpp`、`package/BootWatchdogPolicy.c` (`virtual-smc=1`)（commit `c113031`、`dde3e39`、`792b140`）
- **功能**：
  - 纯整数 IEEE-754 编码（内核安全无浮点陷阱）+ 休眠采样门控；
  - 暴露只读功耗键 `PB0R`（电池功率）、`PDTR`（直流输入）、`PSTR`（系统总功耗），经直接 IOKit `AppleSMC` 调用实测有效。
- **防回归检查**：确认 `BootWatchdogPolicy.c` 保留 `virtual-smc=1`，`package/VirtualSmc.h` 包含 `PB0R`/`PDTR`/`PSTR`，且 `scripts/check-thermal-level-host.py` 通过。

### 8. 日常开发全核调度自动识别 (`kern.unixnu_dev_mode`)
- **改动位置**：`package/ShengCpufreq.cpp`（commit `a79ebdf`、`6d49907`）
- **功能**：默认 `dev_mode=1`，自动识别 5 核及以上大/中核满载编译负载并释放 X3 核频率与调度（实测 8 核编译耗时从 `11.02s` 降至 `5.47s`），且针对 3K@120Hz 桌面 GPU 占用校准了识别阈值，不干扰日常轻负载省电。
- **防回归检查**：合入上游 cpufreq/thermal 改动时确认 `kern.unixnu_dev_mode` 及其校准阈值未被冲掉。

### 9. Wi-Fi 性能、音频绿灯与 UFS 吞吐
- **Wi-Fi 性能**：`patches/ath12k-wifi-perf.patch`（commit `b130172`，优化 WCN7850 5GHz 扫描、RX 异步解耦与高负载卡顿），与深睡补丁 `patches/ath12k-pr35-sleep-cold-power.patch` 叠放，顺序为**先打 `pr35`，再打 `wifi-perf`**。
- **音频防误亮麦克风绿灯**：commit `631caec`，避免播放视频时错误拉起麦克风权限灯。
- **UFS 吞吐**：commit `631caec` 移除了拖慢小文件的 `native-ufs-wait=2`；`patches/ufs-pr32-ah8-default.patch` 启用默认 AH8 50ms 节能。
- **电池与旁路充电**：
  - commit `c113031`：旁路充电超限自动升级保护；
  - PR #294（已合入 `87fd234`）：修复 `ShengBattery.cpp` `CHG_ONLY` 状态导致休眠期间不进快充（电量卡在 76%/84% 不动）；
  - **PR #409 踩坑红线（暂缓合入）**：在无真实可写持久 NVRAM (`IODTNVRAM`) 后端的 `sheng` 上发布 `AppleSmartBatteryPack` / `AppleSmartBatteryBank` 会激活 `macOS 27.3` `powerd` 的 `batteryHealth` 评估引擎，后者每 10 秒尝试写 `IODeviceTree:/options` (`battery-health` + `IONVRAM-SYNCNOW-PROPERTY`) 并因 `kIOReturnIOError (0xe00002ca)` 失败，最终导致「系统报告 → 电源」将健康电池误报为**「建议维修（Service Recommended）」**且最大容量显示 `—`。**除非上游补齐可写持久 NVRAM，否则合入 `upstream/main` 时需保持撤回 PR #409**。

---

## 四、已预合入的上游 Open PR 与跨仓补丁台账

> **重要**：今后合并 `upstream/main` 时，一旦上游正式合入了以下任意 PR，**必须检查对应本地补丁或 merge commit 是否已冗余**，避免重复 apply 失败或代码重复！

### A. 本仓库已合入的上游 Open PR（共 8 个生效，1 个已撤回）

| PR 编号 | 主题 | 本地合入 Commit | 上游合入后注意事项 |
| --- | --- | --- | --- |
| **#408** (含 **#389**) | 完整平台深睡电源栈（3 层 `QcomPMGR` + 集群休眠 TCS + Wi-Fi/BT/Audio/Kbd/Display 深睡） | `87fd234`、`6a5c9ea` | 保留我们在 `ShengAls.c`/`ShengAlsHidService.cpp`/`VideoProbe.cpp` 的额外增强与弱符号桩 |
| **#294** | 修复休眠/低负载 `CHG_ONLY` 不充电问题 (`ShengBattery.cpp`) | `87fd234` | 合入上游时确认 `CHG_ONLY` 判断未丢 |
| **#409** *(已撤回)* | 发布 `AppleSmartBatteryPack` 与电芯组数据供 `powerd` 读取 | `0fb0fca` → 已撤回 | **勿合入（除非上游已有可写持久 `IODTNVRAM`）**，否则触发 `0xe00002ca` 报错并导致系统报告误报「建议维修」 |
| **#371** | 为 ADT `sgx` 节点标记 `device_type` 以修复显示扫描 | `58f6533` | 配合 `GopFramebuffer#34` |
| **#296** | XNU `open_nocancel` 补丁（`patches/xnu-12377/sheng-launchd-removable-view.patch`），SIP 开启下真正持久化禁用 `launchd` 任务 | `b761c9c` | 上游合入后核对 `patches/xnu-12377/series` 无重复条目；验证 `_open_nocancel` 调用 `_sheng_launchd_open_view` |
| **#372** | DPU9 动态刷新率（`30/48/50/60/90/120/144 Hz`）+ 900 nits 背光标称映射 + 模式切换防亮度跳变 | `3cefba6` | **高危冲突文件**：`board.toml`（保 `MenuBarAgent`）、`AppleARMBacklight.cpp`（保 22ms 唤醒）、`ShengDpu9Backend.cpp`（保 PCC、`refresh_diag` 与 `sheng_dpu9_current_refresh_hz`）、`ShengDisplayStandby.cpp`（**必保非 60/120Hz 唤醒 FRC 恢复**，否则 90/144Hz 自动息屏唤醒后稳定出现 12 条等距紫白横纹花屏）；注：上游未更新 `check-backlight-curve-host.py` 旧 500 nits 断言 |
| **#377** | True Tone 彩色 ALS/CCT 事件 + DPU9 PCC 硬件色彩矩阵 | `332375a` | **高危冲突文件**：`ShengAls.c`（保 `sheng_als_sleep_quiesce`）、`ShengAlsHidService.cpp`（保 `onCctSample` 睡眠门控）、`ShengDpu9Backend.cpp`；注：上游未更新 `check-dpu9-planar-host.py` 的 `getMatrix`/`setMatrix` 断言 |
| **#406** | DPU9 防光标饿死调度器 + `kern.unixnu_swap_diag` | `4a3c774` | 核对 `ShengDpu9Backend.cpp` 保留 `applyPendingPcc()` 与 22ms 唤醒测试 |
| **#407** | 奇数裁剪视频硬件平面 + `[planes why]` | `2ca873a` | 配合融合后的 `package/display/GopFramebuffer.patch` |

### B. 统一融合在 `package/display/GopFramebuffer.patch` 中的上游 `GopFramebuffer` PR（共 4 个）

为避免改动外部子模块 `UniXNU/drivers/GopFramebuffer`（保持原版 `9c23b508` 零污染），以下 4 个配套 PR 已与 PR #406/#407 **在源码级统一融合**进本仓 `package/display/GopFramebuffer.patch`（2,381 行），并同步锁定了 `scripts/sheng_dpu9_frontend.py` 的 `INPUTS`/`OUTPUTS` SHA-256：
- **`GopFramebuffer#34`**：系统信息显示 metaclass
- **`GopFramebuffer#35`**：DPU9 动态刷新率前端 + `native_legacy_display_mode_switch_time`
- **`GopFramebuffer#36`**：True Tone PCC 矩阵前端 (`setMatrix`/`getMatrix`)
- **`GopFramebuffer#37`**：避免唤醒后读取旧 standby 状态

> **上游升级注意**：一旦上游 `UniXNU` 更新了 `drivers/GopFramebuffer` 子模块引脚（不再是 `9c23b508`），`scripts/sheng_dpu9_frontend.py` 的 `INPUTS` hash 会立刻报错提示——此时只需以上游新版 `GopFramebuffer` 为基线，挑出尚未合入上游的残余改动（重点检查 22ms 唤醒符号 `_native_legacy_display_has_confirmed_cycle_frame`！）重新导出 `GopFramebuffer.patch` 并刷新 `OUTPUTS` hash。

### C. `patches/` 目录下的 5 个跨仓子模块补丁（由 `run_local_build.sh` 幂等应用）

| 补丁文件 | 目标子模块 | 来源 | 上游合入后的处置 |
| --- | --- | --- | --- |
| `patches/armcpu-pr19-cluster-sleep.patch` | `UniXNU/drivers/ArmCpu` | `ArmCpu#19` (`PSCI 0x4100c344` 集群深睡) | 当 `configs/companion-pins.toml` 的 `UniXNU` 引脚已含 `ArmCpu#19` 时删除此补丁及脚本调用 |
| `patches/ath12k-pr35-sleep-cold-power.patch` | `drivers/Ath12kWifi` | `Ath12kWifi#35` (Wi-Fi 睡眠冷断电) | 当 `drivers/Ath12kWifi` 子模块已合入 `#35` 时删除此补丁，保留下面的 `wifi-perf` |
| `patches/ath12k-wifi-perf.patch` | `drivers/Ath12kWifi` | 本地自研 (5GHz 扫描/RX 优化) | **长期保留**；子模块升级若冲突需基于新上下文重制 |
| `patches/dwc3-pr9-repeater-sleep.patch` | `drivers/QcomDwc3` | `QcomDwc3#9` (USB Repeater 休眠撤票，已对齐 `61dec8a`) | 当 `drivers/QcomDwc3` 子模块已合入 `#9` 时删除 |
| `patches/ufs-pr32-ah8-default.patch` | `drivers/ShengUfs` | `ShengUfs#32` (默认 AH8 50ms) | 当 `drivers/ShengUfs` 子模块已合入 `#32` 时删除 |
| `patches/ufs-dual-boot-unixnu.patch` | `drivers/ShengUfs` | 本地自研 (双系统优先挂载 `unixnu` 分区，无则回退 `userdata`) | **长期保留**，直至上游原生支持 `unixnu` 分区自动发现 |
| `patches/unixnu-smooth-dark-theme.patch` | `UniXNU` (`UniXNUPkg` + `payload.py`) | 本地自研 (OpenCore Smooth-Dark 引导界面 + Fastboot/HyperOS 入口) | **长期保留**；上游升级 `UniXNUPkg` 或 `payload.py` 时需重刷补丁上下文 |

---

## 五、本地构建脚本 (`run_local_build.sh`) 注入的仓外补丁

位于 `/Volumes/POWERDISK/unixnu_work/local_build/run_local_build.sh` 第 `[2.5/6]` 步，仅作用于本地构建目录：

1. **AKS `sel=9` (`kSelUnlockDevice`) 与 `sel=15` (`kSelChangeSecret`) C 字符串 NUL 截断修复**（作用于 `UniXNU/drivers/AppleKeyStoreState/NativeKeyStoreEvents.cpp`）：
   - **背景**：`LACSecureData`/PAM 传入的密码字节串可能带末尾 `\0`，原版 `sel=9`/`sel=15` 未像 `sel=42` 那样按 `\0` 截断，导致重启登录后 `kb_unlock` 误判密码错误并锁死（`0xe007c008`），进而导致 Touch ID 反复提示「你必须输入密码才能启用触控ID」。
   - **处置**：合入新版 `UniXNU` 后，先检查上游 `NativeKeyStoreEvents.cpp` 是否已修复 `sel=9`/`sel=15` 的 NUL 截断；若上游已原生修复，从 `run_local_build.sh` 中移除该段替换逻辑，否则务必确保锚点匹配并继续注入（构建后核验 `cstrPasscodeLen` 出现 `>= 4` 次）。
2. **本机 Xcode 26.2 编译兼容补丁**：
   - 替换构建脚本中的 `-Wno-unnecessary-virtual-specifier` 为 `-Wno-unknown-warning-option`；
   - 修补 `UniXNU/scripts/patch-xnu-entry-probe.py` 兼容 ARM64 NOP (`1f2003d5`) 填充检测与 cave 地址偏移。

---

## 六、合并上游 `main` 分支标准操作流程（SOP）

1. **新建工作分支**：始终从当前已验证分支切出新分支（保留 `17d36a1` 及 `feat/v112-pro-display-pack` 完整历史），不要直接破坏稳定分支。
2. **先读 diff 再 merge**：
   ```zsh
   git fetch upstream
   git log --oneline HEAD..upstream/main
   ```
   对照第四节台账，确认上游本次合入了哪些 PR，提前判断哪些跨仓补丁已过时、哪些高危文件会冲突。
3. **重点人工审查 10 个高危冲突文件**：
   - `board.toml`（保 `MenuBarAgent`、无 OLED/Dynamic Island ADT）
   - `package/BootWatchdogPolicy.c`（保 `disp-standby=3`、`virtual-smc=1`、按当前模式决定是否带 `dpu-layers=1` 与 `,WindowServer`）
   - `package/display/GopFramebuffer.patch` + `scripts/sheng_dpu9_frontend.py`（保 `_native_legacy_display_has_confirmed_cycle_frame` 等所有前端符号）
   - `package/AppleARMBacklight.cpp`（保 22ms 唤醒确认与 900 nits / 防跳变）
   - `package/ShengDpu9Backend.cpp`（保 `applyPendingPcc()`、`native_dpu9_refresh_diag`、`native_dpu9_color_diag`、防光标饿死调度器）
   - `package/ShengAls.c` + `package/ShengAlsHidService.cpp`（保 `sheng_als_sleep_quiesce` 与 `native_als_hid_sleep_suppressed` 门控）
   - `package/ShengSleep.cpp`（保电源键状态机、弱默认桩、睡眠前键盘释放通知）
   - `package/ShengKeyboardCover.cpp`（保 50ms I2C 超时、16 帧排空、单次失败立即 `releaseStuckKeys()`）
   - `package/ShengBattery.cpp`（保 PR #294 `CHG_ONLY` 修复；在无持久 NVRAM 前**不要**发布 `AppleSmartBatteryPack`）
   - `package/VideoProbe.cpp`（保空闲 `MM1` 撤票）与 `package/ShengCpufreq.cpp`（保 `kern.unixnu_dev_mode`）
4. **运行核心 Host 测试套件**：
   - `check-launchd-job-lists-host.py`、`check-boot-watchdog-policy.py`、`check-vmm-hide-policy-host.py`
   - `check-battery-host.py`、`check-charge-thermal-host.py`、`check-qcom-pmgr-host.py`、`check-sheng-sleep-host.py`
   - `check-thermal-level-host.py`、`check-log-formats.py`、`check-qsh-als-host.py`
   - `check-swap-diag-host.py`、`check-plane-diag-host.py`、`check-dpu9-video-diag-host.py`
   - `check-dpu9-backend-host.py`、`check-sheng-dpu9-frontend-host.py`
5. **本地编译后必做二进制不变量核验**（构建输出目录：`UniXNU/out/sheng/macos-27.3-26C5035r/sheng_macos/`）：
   - **数据身份**：`package.manifest.json` 含 `8CEBD766-7672-482B-B6CD-0C04A6BE4B12`，`runtime/data.dbr` SHA-256 匹配，`payload.img` 含 LE `1c6263dc`，默认启动参数**无 `data-reset=1`**。
   - **核心强符号 (`nm kernel/kernel.macho`)**：
     - `_native_legacy_display_has_confirmed_cycle_frame` (`S`)
     - `_native_legacy_display_mode_switch_time` (`S`)
     - `_sheng_launchd_open_view` (`S`，且 `_open_nocancel` 内有 `BL _sheng_launchd_open_view`)
     - `_qcom_pmgr_init` (`S`)、`_armcpu_psci_osi_control` (`S`)、`_qcom_dwc3_repeater_suspend` (`S`)
     - `_sheng_als_sleep_quiesce` (`S`)、`_native_als_hid_sleep_suppressed` (`S`)
     - `_sheng_dpu9_set_matrix` (`S`)、`_sheng_als_ambient_event_color` (`S`)
     - `_native_dpu9_refresh_diag` (`S`)、`_sheng_dpu9_current_refresh_hz` (`S`)、`_native_dpu9_color_diag` (`S`)、`_sheng_dpu9_present_checked` (`S`)
   - **关键字符串**：`disp-standby=3`、`virtual-smc=1`、`unixnu_launchd_lists`、`unixnu_swap_diag`、`[planes why]`、`MenuBarAgent,583d94`、`sgx\0`；**无** `oled-panel` / `has-dynamic-island` / `AppleSmartBatteryPack`（在无持久 NVRAM 前）。
6. **真机验证顺序**：永远先 `fastboot boot boot-16gb.img` 验证亮屏、Touch ID、视频播放、键盘与休眠唤醒，确认无回归后再 `fastboot flash boot_a`。
