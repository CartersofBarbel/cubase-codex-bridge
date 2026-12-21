# Cubase Bridge 2.5.1 · SDK 混音版 · 预览版

**本机测试版**　R/W 均关闭时，自动写入会先开启并核对 R，再开启 W。保留原来开启的开关。用 `cubase_automation_status` 查看是否准备了 R（`read_prepared`）、活动中断时间（`inactive_at_ms`）、中断时的 R/W（`read_at_loss`、`write_at_loss`）和最大回调间隔（`max_tick_gap_ms`）。这些数据来自界面线程。若中断，请核对自动化轨和开关。手势完成也不能证明工程已保存。

> **自动开 W 预览版**　保存、重开和回放验证覆盖 Cubase 16.0.10.208 + Cubays 1.2.1 上的一条 3.1 秒插入插件曲线。长手势可能在 W 仍开启时中断，每次写完请核对曲线。

**简体中文** · [English](README.en.md) · [快速入门](https://github.com/CartersofBarbel/cubase-codex-bridge/blob/main/README.md)

社区独立开发。先检查 `cubase_status`，标准版显示 `adapter=sdk_only`、`native_commands=false` 和 `timeline_supported=false`。21 个 MCP 工具中包含能力查询。编辑仅对指定副本开放。工具列表不会显示不可用的原生时间线操作。如果需要自动走带或直接写事件，请保留 2.2 和配套核心。

## 在 Cubase 中查看与确认

在工程下区打开 **Cubays → Codex Bridge**。左侧跟随选中的混音通道，点插槽查看插件参数。横条显示归一化值，右侧数字采用插件显示的单位。横条只供查看。

1. 在 Codex 中要求预览参数调整或实时曲线。通过目标检查后，面板切到「写入预览」。预览有效期 120 秒。用左右箭头切换待处理的预览。
2. 选中对应的轨道。单次调整先关 W，点「应用」，再于 5 秒内点「确认写入」。点「丢弃」会让预览立即失效。也可以只在 Codex 中确认，每条预览只能提交一次。
3. 写曲线时先核对时间和数值。播放中点「自动开 W」，再点「确认开 W」。没有这个选项时，先手动打开 W，再重新预览。请保持播放直到手势结束。「停止手势」会保留已写入的部分，保存前请核对自动化轨。

「最近操作」在内存中保留最近 8 条参数记录，换工程会清空。本机 MIDI 文件操作和宿主历史不在其中。标题栏显示本机服务状态和近期请求。点权限标记可刷新检查。

## 调整插件参数

> 只用 cubays，在开发副本中查看我选中轨的插入插件，读取第 2 槽的 Threshold，预览降低 0.5 dB。给我看插件显示的改动前后数值，先不提交。

1. 用 `cubase_list_tracks`、`cubase_list_inserts`、`cubase_list_parameters` 获取目标。重名时用轨道 ID。槽位从 1 开始，参数索引从 0 开始。列表不含隐藏轨及未展开的文件夹子轨。
2. `cubase_preview_parameter` 核对插件名、索引和参数 ID，输入值为 0 到 1。以 `requested_display` 为准。不同插件的 dB、时间和频率换算不同。单点调整时应关闭自动化写入 W。可通过多次只读预览查找对应单位。
3. `cubase_apply_edit` 接受一次性 ticket。插件写后回读 `actual_display` 与 `verified`。需要恢复原值时用返回的 `restore_ticket`，有效期 30 分钟。更换目标或改值后，旧票可能失效。
4. 使用 `cubase_quick_controls` 查看轨道快捷控制器。已映射的推子、声像、发送量等可用 `cubase_preview_quick_control`。空槽不会被自动做映射。

## 定时手势

1. 用 `cubase_preview_automation` 预览可自动化的连续参数。输入 2 至 32 个归一化控制点，从 0 毫秒开始，间隔至少 40 毫秒，最长 30 秒。时间从手势开始计算，与工程绝对位置无关。
2. 核对目标、曲线和初始 R/W，取得本次写入授权。另行开始播放并确认已经走带。标准版没有走带接口，不传 `auto_play_write`。关闭录音和穿插录音。
3. 如果预览返回 `auto_write_available=true`，向 `cubase_apply_edit` 提交一次性票据，同时传 `confirm_live_curve=true` 和 `auto_write=true`。桥接仅在需要时开 W。不支持自动开 W 或使用 `cubase_preview_qc_automation` 时，先手动开 W 再预览，提交时省略 `auto_write`。
4. 轮询 `cubase_automation_status`。自动开 W 时，宿主没有报告写入活动会返回 `write_activity_missing`，写入活动中断会返回 `stopped_write_inactive`。遇到这些状态要停止播放，检查是否只录入了一部分，禁止自动重试。需要取消时调用 `cubase_stop_automation`。结束或取消时，桥接先关自己打开的 W，再尝试恢复 R。原先开启的 W 会保留，手动关闭 W 优先。若 `switches_restored=false`，请手动核对开关。插件实例或参数映射变化后要重新预览。
5. 另行停止播放。`gesture_completed` 和 `host_write_active_seen` 都不能证明保存成功。请检查自动化轨，或重开已保存的副本，打开 R、关闭 W 再播放核对。`timeline_verified` 仍为 false。

## 本机 MIDI 文件

在指定副本根目录放一份导出的 MIDI 文件。先用 `cubase_local_midi_summary` 查看摘要，再用 `cubase_local_midi_stats` 核对统计。编辑结果另存到本机。标准版不会把文件自动导回工程。

- `cubase_local_midi_index` 在副本的 **本机MIDI编辑** 内保存轨号、计数和轨名对照表。候选吉他轨靠名称筛选，须核实实际音源。索引仅供本地查看。
- 如需刷新，先用 `cubase_preview_midi_archive` 预览归档当前已建立索引的唯一导出文件。明确提交后，它会将该文件移动到版本目录，核对内容摘要并返回版本号。之后可在 Cubase 中再次导出。归档和重新导出是两次独立操作。
- `cubase_preview_midi_adjust` 通过 `first`、`last` 指定从 1 开始、两端都包含的现有配对音符序号，含控制键。用 `shift_ticks`、`length_delta_ticks`、`velocity_delta` 设置相对位置、时长和力度变化。拒绝冲突和越界。禁止凭空添加演奏音或改变音高。
- `cubase_preview_midi_cc` 接收 2 到 64 个控制点，按原文件的 tick 位置处理。
- `cubase_preview_ample` 接受 `instrument`、`track_no`、`note_no`、`technique`。技法的序号仅计入 MIDI 键号 40 以上（含 40）的配对音。默认提前 8 tick，可用 `lead_ticks` 调整。默认在下一次起音前尝试恢复锁定型技法。已有控制键冲突、提前量不足或音域不合时拒绝。
- 文件编辑的预览票有效期 10 分钟，归档和原生操作的预览票为 2 分钟。提交 MIDI 修改会校验源文件，另存 `v….mid` 全版本和 `v…-track-NNN.mid` 单轨文件，并复读核对。继续编辑用返回的 `version` 作为 `source`，否则使用根目录的初次导出。编辑本身不会覆盖导出文件、自动导回 CPR 或保存宿主。

| Ample v3 默认技法 | 参数 | 约束 |
| --- | --- | --- |
| 延音、自然泛音、闷音 | `sustain`、`harmonic`、`palm_mute` | 同通道多音齐奏默认拒绝。明确需要整组时才传 `whole_attack=true` |
| 滑入、滑出 | `slide_in`、`slide_out` | 分别在起音前和音符结束前触发 |
| 连滑音、击弦与勾弦 | `legato_slide`、`hammer_pull` | 序号指起始音。要求已有重叠目标音，确认同弦后传 `same_string_confirmed=true` |
| 滑棒吉他 | `slide_guitar` | 仅 AGLP 和 AGSC |

映射按本机 Ample Sound 的 AGTC、AGLP、AGSC v3 主面板手册第 2.2 节核对，采用中央 C 为 C3 的命名。切换键从 C0 到 F0，共用 MIDI 键号 24 至 29。AGLP、AGSC 另有 F♯0。自定义映射、音源模式和指板分配仍须在音源中确认。

## 数据和工程保护

- 本机命名管道仅向同一 Windows 登录会话开放。插件和 Python 客户端不设网络监听，不采集音频，不上传 MIDI 文件、音符流和工程内容。获准实时写插件自动化时，Cubase 会通过当前输出设备播放工程。调用 MCP 时，工程目录、轨道名、插件和参数显示值、汇总统计以及输入的指令仍会进入调用方的上下文。不要粘贴原始 MIDI 或截图。
- 启动目录隔离可以降低无意访问素材的风险，无法限制其他本机程序或另行授权的文件工具。账号的数据使用设置由 OpenAI 管理。使用个人 ChatGPT 账号时，可在设置的数据控制中关闭“为所有人改进模型”。详见 [Codex 数据使用说明](https://help.openai.com/en/articles/11369540-using-codex-with-your-chatgpt-plan) 和 [数据控制](https://help.openai.com/en/articles/7730893-data-controls-in-chatgpt)。
- 桥接只按 `%APPDATA%\Cubays\settings\cubays_bridge\write-target.txt` 中的一个绝对 CPR 路径开放写入。文件用 UTF-8 无 BOM，独立保存在本机。缺少此配置时默认只读。配置文件不在安装包内，MCP 不能改目标。
- Cubays 给出工程目录，不能确认当前打开的精确文件。请保留副本专用目录，根目录仅放这个 CPR。出现额外 CPR、BAK 或 NPR、链接或路径不符时，桥接拒绝写入。不要在这个目录内加载另一工程。停用写入时先结束自动化，再把该配置文件改名，核对 `read_only=true`。若要完全停用桥接，在 Cubays 的 Mods 页面关闭 Cubase Bridge。

## 本机安装与恢复

完整包的安装脚本只备份并更新桥接文件。使用 `Set-WriteTarget.ps1 -ReadOnly` 撤销副本授权。授权文件放在 Mod 目录外，从 2.2 直接安装 ZIP 后需要重新指定副本。

## 兼容性与源码

默认目标使用 1.2.1 SDK。BRIDGE_CLASSIC 是独立的实验构建，仅面向 16.0.5.174，要求可信的内部服务。标准包不会分发这个 DLL 或实验性事件工厂。

```text
cmake -S cubays-timeline -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
build\bridge-test.exe
python -I -B cubays-timeline\tests\test_pipe.py build\bridge-test.exe cubays-timeline\dist\cubays_bridge\cubays_bridge.dll
python -I -B cubays-timeline\tests\test_events.py
python -I -B cubays-timeline\tests\test_timeline.py
```
