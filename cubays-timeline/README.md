# Cubase Bridge 2.1 · 时间线编辑

**简体中文** · [English](https://github.com/CartersofBarbel/cubase-codex-bridge/blob/main/cubays-timeline/README.en.md) · [安装与快速入门](https://github.com/CartersofBarbel/cubase-codex-bridge#readme)

桥接由两部分组成。Cubase Bridge 在宿主主线程中处理请求，配套的 CubaysCore 0.16.3 本地构建在启动时把宿主提供的对象创建接口传给桥接。两者通过当前进程内的接口配合。不需要另开 VST 扩展，不需要操作桌面。安装后新开 Codex CLI 会话，用 `/mcp` 查看 `cubays`，应有 29 个工具。

## 先检查连接

> 只用 cubays 检查当前工程和时间线，列出包含吉他的轨道、对应片段数和已有自动化轨。先不写入，也不播放。

`cubase_status` 的 `project_dir` 应指向开发副本，`read_only` 应为 false。`cubase_timeline_status` 中的 `factory`、`transaction`、`new_point`、`new_note` 和 `new_cc` 为 1 时，对应的宿主接口可用。`clock` 为 3 时可用小节和 tick，1 时可用 tick，0 时只按绝对毫秒写自动化。工程仍在加载时请等到工程窗口出现再检查。

## 直接编辑当前工程

| 工具 | 操作 |
| --- | --- |
| `cubase_timeline_tracks` | 递归列出工程树，包括文件夹、嵌套的轨道和部分混音通道。按 `next_offset` 翻页 |
| `cubase_timeline_detail` | 读取指定轨道的自动化点数、MIDI 片段和选中状态。可用 `part_no` 单独查某一片段 |
| `cubase_preview_timeline_automation` | 按工程时间写音量、声像或静音自动化，无需开 W |
| `cubase_preview_live_midi` | 修改已有音符的力度、位置或时长 |
| `cubase_preview_live_ample` | 针对已有吉他音符插入 Ample 控制键 |
| `cubase_preview_live_cc` | 在 MIDI 片段内按工程 tick 写控制器 |
| `cubase_preview_midi_return` | 比较本地导出与修改版本，只把受支持的修改写回匹配的原片段 |

用 `track` 指定轨道。推荐使用 `l` 开头的时间线 ID，重名时必须使用。也可使用精确的唯一可见轨名或 `t` 开头的可见轨 ID。重新打开工程或重载 Mod 后请重新查询。工程树、可见轨和标准 MIDI 文件的编号互不通用。时间线 ID 不包含内存地址。

### 提交、验证和撤销

1. 预览不改变工程。上表五个预览工具会给出有效期 120 秒的一次性 `y` 票据。预览后核对轨道、片段、是否替换以及影响数量。
2. 用户确认修改后将 ticket 交给 `cubase_apply_edit`。桥接会重新核对目标、时间图和相关片段或自动化轨的状态。操作作为 Cubase 撤销历史的一步提交，回读后返回 `verified`、`applied` 与 `rolled_back`。
3. 仅实测时可传 `verify_then_undo=true`。该选项真的会写入，随即核对、回滚、再核对。若自动化轨尚不存在，测试会拒绝创建，以免给工程留下空轨。正式写入能创建所需的自动化轨。
4. 正式提交时 `verified=true` 且 `applied=true` 表示当前工程内存已经修改，仍须在 Cubase 中保存才能写入 CPR。可以用 Ctrl+Z 撤销。直接时间线工具不会自动保存、导入整轨、启动播放、录音或打开 W。遇到超时或检查失败先检查工程历史，禁止自动重试。

### 按小节或绝对时间画自动化

> 只在开发副本里，预览我指定轨道第 9 小节到第 13 小节的声像自动化。第 9 小节居中，第 11 小节为 0.45，第 13 小节回到居中。先检查有没有旧点。

- `lane` 可选 `volume`、`pan`、`mute`。采用 0 至 1 的宿主归一化值。音量是推子位置，不能直接当作 dB。声像居中为 0.5，静音只能用 0 或 1。
- `time_unit=bars` 时每点含 `bar`、可选的 `beat`、`tick` 和 `normalized`。从工程起点第 1 小节、第 1 拍、tick 0 起算，不套用显示小节偏移。每四分音符 480 tick，拍长按拍号分母计算。`time_unit=ticks` 使用从工程起点算的 `tick`，`time_unit=ms` 使用 `ms`。
- 一次 2 至 32 个点，时间严格递增，至少相隔 1 毫秒，工程时间不超过 24 小时。按固定速度或阶梯速度换算。有连续变速时拒绝按小节或 tick 换算，在确认工程绝对时间后使用毫秒。遇到不能对齐整小节的拍号变化时停用小节换算。
- `mode=add` 保留已有点，时间碰撞时拒绝。`replace` 只替换首个至末个目标点之间的旧点，含两端。曲线形状按 Cubase 的轨道设置。若提示 `first_point_after_zero_on_empty_lane`，第一个点可能影响它之前的区段。需要保持旧值时明确给出起点和恢复值。
- 不切换 R。要在回放时跟随自动化，请检查相应通道的 R。回读验证的是时间线数据，未检查听感。任意第三方插件的内部参数仍使用下面的实时手势接口。

### 在原 MIDI 片段内修改

> 用 cubays 查看目标轨道的片段选区，预览将选中的现有音符力度降低 3 级。先告诉我会改多少个音符。

- 片段按起始时间排序，`part_no` 从 1 开始。省略时要求轨道上恰好选中一个 MIDI 片段。传入 `first` 和 `last` 可指定连续的现有音符序号，含两端和控制键。省略两者时只作用于当前片段的选中音符。
- `velocity_delta`、`shift_ticks` 和 `length_delta_ticks` 是相对改变量。禁止越界、同音冲突、批量添加演奏音或改变音高。
- 技法工具使用同一份 Ample v3 规则。省略 `note_no` 时使用唯一选中的演奏音。见下方技法表。普通 MIDI 无法可靠证明弦号，连滑音和击勾弦需明确确认同弦。
- 直接写 CC 用 `channel`、`controller` 和 2 至 32 个 `tick`、`value` 点，限定在同一片段内。使用工程绝对 tick，默认步长 20 tick。只替换同通道同控制器在指定闭区间内的数据。CC64 使用离散点。

### 从旧版 MIDI 文件回填

先核对本机索引。给 `cubase_preview_midi_return` 指定原 MIDI 文件的 `track_no`、修改后的全版本号 `version` 和目标工程轨 `track`。默认 `source=export` 指工程根目录的唯一导出文件，也可指定与该次修改对应的上一版本。可选 `part_no` 用于限制匹配范围。只使用桥接生成的版本号，不接受任意路径。

桥接在本机比较两份文件，核对原音符的位置、长度、力度、通道等，仅将差异送到工程中能唯一匹配的片段。支持已有音符的调整、Ample 控制键和受支持的 CC。一次一个片段，最多 512 条差异及参照记录。跨片段、歧义、未配对、音符增删、未知元数据变化等会被拒绝。替换或改变基础导出后，旧版可能无法匹配。新编辑优先直接作用于工程片段。

### 调整插件参数

> 只用 cubays，在开发副本中查看我选中轨的插入插件，读取第 2 槽的 Threshold，预览降低 0.5 dB。给我看插件显示的改动前后数值，先不提交。

1. 用 `cubase_list_tracks`、`cubase_list_inserts`、`cubase_list_parameters` 获取目标。重名时用轨道 ID。槽位从 1 开始，参数索引从 0 开始。列表不含隐藏轨及未展开的文件夹子轨。
2. `cubase_preview_parameter` 核对插件名、索引和参数 ID，输入值为 0 到 1。以 `requested_display` 为准。不同插件的 dB、时间和频率换算不同。单点调整时应关闭自动化写入 W。可通过多次只读预览查找对应单位。
3. `cubase_apply_edit` 接受一次性 ticket。插件写后回读 `actual_display` 与 `verified`。需要恢复原值时用返回的 `restore_ticket`，有效期 30 分钟。更换目标或改值后，旧票可能失效。
4. 使用 `cubase_quick_controls` 查看轨道快捷控制器。已映射的推子、声像、发送量等可用 `cubase_preview_quick_control`。空槽不会被自动做映射。

### 插件参数和快捷控制器的实时手势

1. **定位并预览。** 在指定副本把光标放在起点，保持停止。用 `cubase_list_parameters` 核对插槽、插件名、参数索引和 ID。选可自动化、无步进且未被调制的连续参数。用 `cubase_preview_automation` 预览。预览不会开 W 或播放。检查 `write_enabled`、`read_enabled`、`playing` 和 `auto_play_write_available`。
2. **确认后让 Codex 写。** 用户明确同意这次实时写入和播放后，Codex 用 `cubase_apply_edit` 提交这张 a 票，同时传 `confirm_live_curve=true` 和 `auto_play_write=true`。桥接先记下插件 W/R，必要时开 W，再启动播放并等 Cubase 确认。若已在播放，直接从当时的位置写，结束后继续播放。不会发送录音命令。录音、自动穿入、目标已在写或无法确认走带状态时，拒绝接管。刚更新后若无法识别走带，请重启 Cubase 并显示走带栏。
3. **检查结果。** 用 `cubase_automation_status` 跟进 `waiting_for_playback` 和 `running`。正常结束为 `gesture_completed`。桥接只停止自己启动的播放，再恢复它改动的 W/R。核对 `playing` 和 `switches_restored`。走带切换时若 `transport_known=false`，稍后再查状态。若未恢复，请在 Cubase 检查目标插件和走带，不要重复提交。
4. **查看曲线。** `host_write_active_seen=true` 说明宿主报告过写入活动。`timeline_verified=false` 表示桥接无法核实插件轨上的每个落点。展开自动化轨检查，回放时打开 R。用 `cubase_stop_automation` 可提前结束并保留已写点。关闭 W、手动停止播放、切换工程或界面长时间卡顿可能中断写入。切换工程前请先结束本次写入。

每条曲线含 2 到 32 个 `ms` 和 `normalized` 控制点。数值为 0 到 1，第一点从 0 毫秒开始，间隔至少 40 毫秒，最长 30 秒。实际手势开始后按约 20 毫秒间隔线性插值。走带与调度有延迟，不保证精确到小节或采样。

**手动模式和快捷控制器。** 省略 `auto_play_write` 时保持旧行为，需自行控制 W 和播放，仍需 `confirm_live_curve=true`。`cubase_preview_qc_automation` 只支持已映射的连续快捷控制器和手动模式，避免批量打开整组 QC 的写入。

- `cubase_preview_midi_cc` 按 MIDI 文件起点的绝对 tick 写控制器曲线。轨号、通道均从 1 开始，`points` 含 2 到 64 对 `tick`、`value`。仅替换首末点之间同轨同通道的指定控制器。支持 CC 1、2、7、10、11、64、71–74、91、93。CC64 使用离散值，其他使用线性插值。该操作另存文件。

### 直接编辑 Cubase 当前选区

> 只用 cubays。先检查活动轨。我在工程窗口选好了事件，预览向右移动一帧，先不提交。

`cubase_edit_capabilities` 仅列出宿主找到的命令。`cubase_preview_event` 预览，`cubase_apply_edit` 执行。除了 MIDI 导出，其他命令都要求有选中的活动轨。请先只选目标轨、核对事件范围和窗口焦点，提交前保持选区不变。桥接无法读取具体的事件选区。同一轨上的选区变化可能无法检测。部分命令可能影响选中的整个 MIDI 片段。

| 用途 | 可用的 action |
| --- | --- |
| 导出到工程目录 | `export_local_midi` |
| 静音、取消静音、移到光标 | `mute_selection`、`unmute_selection`、`move_selection_to_cursor` |
| 按当前微移设置移动和修剪 | `nudge_left`、`nudge_right`、`trim_start_left`、`trim_start_right`、`trim_end_left`、`trim_end_right` |
| 按一帧移动或调整长度 | `shift_left_frame`、`shift_right_frame`、`shorten_frame`、`lengthen_frame` |
| 已选轨在循环范围内的音量自动化 | `lower_cycle_automation_1db` |
| 对所选 MIDI 使用力度预设 | `velocity_up_10pct`、`velocity_down_10pct` |

命令解析成功不代表当前窗口允许执行。返回 `dispatched` 只说明已经发出命令。请在 Cubase 核对结果，需要时使用宿主撤销。没有暴露通用命令执行、盲切分、删除或保存工程。超时后先查实际状态，不自动重试。

### 本地 MIDI 版本和 Ample 技法

1. 仅当工程根目录没有 MIDI 时使用 `export_local_midi`。已导出时，直接调用 `cubase_local_midi_summary`。用 `cubase_local_midi_stats` 得到单轨的汇总，例如力度均值、同起音组数和控制器数量。轨道号从 1 开始，可能包含速度轨。
2. `cubase_local_midi_index` 在副本的 **本机MIDI编辑** 内保存轨号、计数和轨名对照表。候选吉他轨靠名称筛选，须核实实际音源。索引仅供本地查看。
3. 如需刷新，先用 `cubase_preview_midi_archive` 预览归档当前已建立索引的唯一导出文件。明确提交后，它会将该文件移动到版本目录，核对内容摘要并返回版本号。之后可再次调用导出命令。归档和重新导出是两次独立操作。
4. `cubase_preview_midi_adjust` 通过 `first`、`last` 指定从 1 开始、两端都包含的现有配对音符序号，含控制键。用 `shift_ticks`、`length_delta_ticks`、`velocity_delta` 设置相对位置、时长和力度变化。拒绝冲突和越界。禁止凭空添加演奏音或改变音高。
5. `cubase_preview_ample` 接受 `instrument`、`track_no`、`note_no`、`technique`。技法的序号仅计入 MIDI 键号 40 以上（含 40）的配对音。默认提前 8 tick，可用 `lead_ticks` 调整。默认在下一次起音前尝试恢复锁定型技法。已有控制键冲突、提前量不足或音域不合时拒绝。
6. 文件编辑的预览票有效期 10 分钟，归档和原生操作的预览票为 2 分钟。提交 MIDI 修改会校验源文件，另存 `v….mid` 全版本和 `v…-track-NNN.mid` 单轨文件，并复读核对。继续编辑用返回的 `version` 作为 `source`，否则使用根目录的初次导出。编辑本身不会覆盖导出文件、自动导回 CPR 或保存宿主。
7. 优先使用上面的差异回填。需要手动导回改动轨时，使用单轨文件，按原导出起点与工程速度对齐，核实 MIDI 通道和乐器路由，并避免同旧轨叠放后重复发声。单轨文件保留该轨自身事件和绝对 tick，不附加其他轨的速度图。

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
- 桥接只按 `%APPDATA%\Cubays\mods\cubays_bridge\write-target.txt` 中的一个绝对 CPR 路径开放写入。文件用 UTF-8 无 BOM，独立保存在本机。缺少此配置时默认只读。配置文件不在安装包内，MCP 不能改目标。
- Cubays 给出工程目录，不能确认当前打开的精确文件。请保留副本专用目录，根目录仅放这个 CPR。出现额外 CPR、BAK 或 NPR、链接或路径不符时，桥接拒绝写入。不要在这个目录内加载另一工程。停用写入时先结束自动化，再把该配置文件改名，核对 `read_only=true`。若要完全停用桥接，在 Cubays 的 Mods 页面关闭 Cubase Bridge。

## 本机安装与恢复

二进制包内的 `cubays_bridge-2.2.0.zip` 为 Mod。另附 `CubaysCore.dll`，构建自 [Cubays 0.16.3](https://github.com/Cubays/cubays/tree/a043b70b760e75c113070f00e4de95680ebae162)。在该版本的启动入口增加了对宿主对象工厂的查询、按 UI 线程借用及关闭时释放。未改变 Cubase 程序文件。原版运行库可运行旧版查询和手势功能，创建时间线事件需要配套运行库。若 Cubays 自动更新替换了运行库，请重新检查 `factory`，不要跨版本覆盖。

安装、注册 MCP、配置副本以及恢复运行库的步骤见[项目首页](https://github.com/CartersofBarbel/cubase-codex-bridge#readme)。安装时先关闭 Cubase。未指定写入目标时只开放基础查询。请将安装脚本打印的备份路径保留在本机。

## 兼容性与源码

验证环境为 Windows x64、Cubase Pro 16.0.5.174、Cubays 0.16.3、Python 3.13。时间线用到了没有公开稳定性保证的宿主接口，精确版本或对象类型不匹配时拒绝操作。接口参考 [Johann-Peter Hartmann 的 cubase-mcp 实现说明](https://github.com/johannhartmann/cubase-mcp/blob/main/docs/internals.md)。针对 Windows 重写了对象获取、类型校验、操作范围限制、差异比对和回读。没有安装其 MCP 服务器和音频分析模块。

源码包内含本地运行库源码、适配的 SDK 和依赖许可。使用 Visual Studio 2022 x64 开发者命令提示符、Ninja 与 CMake 3.21 以上版本，在源码根目录运行下列命令。

```text
cmake -S cubays-context -B build-runtime -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-runtime --target CubaysCore
cmake -S cubays-timeline -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
build\bridge-test.exe
python -I -B cubays-timeline\tests\test_pipe.py build\bridge-test.exe cubays-timeline\dist\cubays_bridge\cubays_bridge.dll
python -I -B cubays-timeline\tests\test_events.py
python -I -B cubays-timeline\tests\test_timeline.py
```
