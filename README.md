# Cubase Codex Bridge 2.6.0 · 预览版

**简体中文** · [English](README.en.md) · [工具手册](cubays-timeline/README.md)

> **2.6.0 预览版**　保留原有 21 个工具和下区画布，新增 11 个工具。未安装 Cunductor 时仍能使用混音和本机 MIDI 功能。

[下载 Windows x64 完整包](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/download/v2.6.0/Cubase-Bridge-2.6.0-Windows-x64.zip) · [Mod 压缩包、源码及校验值](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.6.0)

这个 Windows 插件通过 Cubays 官方 SDK 把 Codex 接到 Cubase。默认只读，不采集音频，不开启网络监听。由社区独立开发，与 Cubays 和 Steinberg 无隶属关系。

**我应该用哪个版本？**

| 现有环境 | 建议 |
| --- | --- |
| Cubase 16.0.10.208 + Cubays 1.3.0-pre.11 + Cunductor 0.7.0 | 用 2.6 连接官方时间线。 |
| Cubase 16.0.10.208 + [Cubays 1.2.x](https://github.com/Cubays/cubays/releases/tag/v1.2.1) | 使用 2.6 标准版辅助混音。已在 16.0.10.208 和 Cubays 1.2.1 上实测混音接口。 |
| Cubase 16.0.5.174 + [Cubays 1.0.0](https://github.com/Cubays/cubays/releases/tag/v1.0.0) | 可以使用同一份标准包。[官方说明](https://github.com/Cubays/cubays/releases/tag/v1.2.0)列出的 1.2.x 不支持这版宿主。 |
| 已装 2.2 和配套的 0.16.3 桥接运行库 | 如果要由桥接直接控制播放或编辑时间线，保留 [2.2](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0)。 |

通过 SDK 查看混音台、调插件参数和快捷控制器，用本机 MIDI 工具处理 Ample 技法。安装脚本仅更新桥接。

## 使用官方 Cunductor

建议在 Cubase 16.0.10.208 上使用 [Cubays 1.3.0-pre.11](https://github.com/Cubays/cubays/releases/tag/v1.3.0-pre.11) 和 [Cunductor 0.7.0](https://github.com/Cubays/cubays-cunductor/releases/tag/v0.7.0)。两者均为预发布版，请单独安装。把 Cunductor 安装到 Cubays 的 Mods，和 cubays_bridge 并列。桥接会按 SHA-256 核对官方 Windows 助手。只注册一个 `cubays` MCP 即可。另行直连原版助手会绕过桥接的输出过滤。

1. 在副本里打开下区 Codex Bridge 和右区 Cunductor。先查 `cubase_cunductor_status` 和 `cubase_timeline_status`。前者显示共享、走带和授权模式，后者要求核对副本成功。Cunductor 默认只读，和桥接的副本授权分别检查。
2. 试着说“列出完整工程树，找出钢琴轨上的插件，只给我 MIDI 片段统计”。`cubase_timeline_tracks` 包含隐藏轨和折叠轨，使用 t- 开头的轨道 ID。`cubase_timeline_plugin` 使用 p- 开头的插件 ID。`cubase_timeline_detail` 返回 m- 开头的片段 ID、音符数和自动化通道点数。原混音工具使用另一套 ID。
3. 试着说“预览第 9 到 13 小节把插入插件参数从 0.4 降到 0.3，结束后回到原值”。`cubase_preview_timeline_automation` 按小节和拍写入，拍从 1 开始，可用小数。插件值为 0 到 1，音频轨音量用 dB，声像用 −100 到 100。原生曲线替换区间内已有点，可开启 R，无需播放或开 W。`after=back` 在区间后回到原值，`stay` 保持终值。写入前先备份。
4. `cubase_preview_midi_part` 支持移动、复制、分割、静音及取消静音。只处理单个未锁定片段。吉他技法继续使用下方本机 MIDI 工具。`cubase_song_summary` 返回起始速度、拍号和标记数量。
5. 在 Codex 中确认后，用 `cubase_apply_edit` 提交一次性票据，预览有效 120 秒。若返回 `needs_approval`，在右区点“允许本轮”，再明确告诉 Codex 继续。桥接会重新核对副本，用 `resume_ticket` 续接原任务。超时或切换工程后重新预览。结果不明时用 `cubase_cunductor_task_status` 查询，勿重复写入。`cubase_cunductor_task_stop` 仅停止未完成的部分。请在 Cubase 核对后自行保存。
6. 需要走带时，先用 `cubase_preview_transport` 预览播放、播放指定小节或停止，再确认提交。确认后 Codex 可以开始和停止，无需录音。下区“停止手势”只控制原有实时手势。Cunductor 的任务与授权显示在右区。

本版真机测试覆盖读取及预览。新增提交和本轮授权流程经过模拟测试，尚未验证真机落盘。桥接只向官方助手请求 MIDI 片段统计，不开放原始音符、音频、任意命令或通用任务转发。

## 在 Cubase 中查看与确认

在工程下区打开 **Cubays → Codex Bridge**。左侧跟随选中的混音通道，点插槽查看插件参数。横条显示归一化值，右侧数字采用插件显示的单位。横条只供查看。

1. 在 Codex 中要求预览参数调整或实时曲线。通过目标检查后，面板切到「写入预览」。预览有效期 120 秒。用左右箭头切换待处理的预览。
2. 选中对应的轨道。单次调整先关 W，点「应用」，再于 5 秒内点「确认写入」。点「丢弃」会让预览立即失效。也可以只在 Codex 中确认，每条预览只能提交一次。
3. 写曲线时先核对时间和数值。播放中点「自动开 W」，再点「确认开 W」。没有这个选项时，先手动打开 W，再重新预览。请保持播放直到手势结束。「停止手势」会保留已写入的部分，保存前请核对自动化轨。

「最近操作」在内存中保留最近 8 条参数记录，换工程会清空。本机 MIDI 文件操作和宿主历史不在其中。标题栏显示本机服务状态和近期请求。点权限标记可刷新检查。

![离线示例，使用虚构数据](https://raw.githubusercontent.com/CartersofBarbel/cubase-codex-bridge/v2.4.0/docs/panel-zh.png)

## 安装

准备 Windows x64、Python 3.11 以上版本和 Codex CLI。退出 Cubase，解压 `Cubase-Bridge-2.6.0-Windows-x64.zip`，在该目录打开 PowerShell。请保留备份路径。已经注册过 cubays 的用户跳过最后三行。

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

Cubays 1.x 也可在「设置 → Mods」安装内层 `cubays_bridge-2.6.0.zip`。通过这个页面从 2.2 升级要重新指定副本。脚本升级会在没有新配置时迁移旧授权。重启 Cubase 和 Codex 会话后先查 `cubase_status`。

## 允许修改一个工程副本

先用 Cubase 将工程备份到**独立文件夹**，根目录只留一份 CPR。把下面的示例路径换成你的副本路径，再运行命令。脚本只指定允许写入的目标，不负责复制文件。

```powershell
.\Set-WriteTarget.ps1 -ProjectCopy "D:\Music\TestCopy\Demo.cpr"
```

在 Cubase 打开这份副本，先让 Codex 核对工程与轨道，再要求预览。**确认后再提交**。满意后在 Cubase 中手动保存。恢复只读时运行 `.\Set-WriteTarget.ps1 -ReadOnly`。

## 调整插件参数

单次调参数时先关 W。可以对 Codex 说“找到选中轨第二个插槽的 Threshold，预览降低 0.5 dB，给我看改动前后的显示值，等我确认”。

### 写插件自动化

> 在测试副本里，预览第二个插入插件的 Gain 在三秒内先降再恢复。等我确认后，帮我开始播放、临时开 W、写曲线、恢复 R/W，最后停止播放并核对结果。

1. 放好光标，核对目标和时间，确认写入。Codex 可通过 Cunductor 分别预览和确认开始、停止播放。保持录音及穿插录音关闭。
2. 预览返回 `auto_write_available=true` 时，Codex 可在播放期间自动开 W 并写入。原来开着的 W 会保留。快捷控制器和不支持此功能的插件仍需手动开 W。
3. 结束或取消后检查 `switches_restored`。如果原来 R 是关的，回放曲线时要开 R、关 W。建议另存新版本，重开回放核对。[调用参数和限制](cubays-timeline/README.md#定时手势)

**实测范围**　在 Cubase 16.0.10.208 和 Cubays 1.2.1 上，2.5.1 的写入逻辑完成了 20 秒和 30 秒 VST3 增益曲线的同会话回放验证。保存、关闭、重开后回放的验证仅覆盖 2.5.0 的一条 3.1 秒曲线。实际曲线与预览可能有偏差。

**中断处理**　即使 W 仍开启，宿主写入活动也可能提前停止。遇到 `stopped_write_inactive` 或 `write_activity_missing`，请停止播放并核查自动化轨和 R/W。已写的部分可能保留，不要自动重试。

## 隐私与恢复

桥接不采集音频。MIDI 文件留在本机，工具只返回统计和编辑结果。工程路径、轨道名、插件参数和你的指令会进入所用客户端的上下文。请勿把工程或 MIDI 文件上传到公开 Issue。

需要回退时，退出 Cubase，运行 `.\Install.ps1 -Restore "安装时输出的备份目录"`。要移除 Codex 注册项，运行 `codex mcp remove cubays`。

标准包只用 SDK。源代码里的实验性适配器依赖未公开的宿主接口。升级后需重新验证。与 Steinberg 无隶属关系，不含 Cubase、第三方音源或音乐工程。

[源码构建和测试](cubays-timeline/README.md#兼容性与源码) · [上游项目与许可](cubays-timeline/THIRD-PARTY.md)
