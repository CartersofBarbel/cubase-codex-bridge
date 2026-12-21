# Cubase Codex Bridge 2.5.1 · 预览版

**本机测试版**　R/W 均关闭时，自动写入会先开启并核对 R，再开启 W。保留原来开启的开关。用 `cubase_automation_status` 查看是否准备了 R（`read_prepared`）、活动中断时间（`inactive_at_ms`）、中断时的 R/W（`read_at_loss`、`write_at_loss`）和最大回调间隔（`max_tick_gap_ms`）。这些数据来自界面线程。若中断，请核对自动化轨和开关。手势完成也不能证明工程已保存。

> **自动开 W 预览版**　保存、重开和回放验证覆盖 Cubase 16.0.10.208 + Cubays 1.2.1 上的一条 3.1 秒插入插件曲线。长手势可能在 W 仍开启时中断，每次写完请核对曲线。

**简体中文** · [English](README.en.md) · [工具手册](cubays-timeline/README.md)

这个 Windows 插件通过 Cubays 官方 SDK 把 Codex 接到 Cubase。默认只读，不采集音频，不开启网络监听。由社区独立开发，与 Cubays 和 Steinberg 无隶属关系。

**我应该用哪个版本？**

| 现有环境 | 建议 |
| --- | --- |
| Cubase 16.0.10.208 + [Cubays 1.2.x](https://github.com/Cubays/cubays/releases/tag/v1.2.1) | 使用 2.5 标准版辅助混音。已在 16.0.10.208 和 Cubays 1.2.1 上实测混音接口。 |
| Cubase 16.0.5.174 + [Cubays 1.0.0](https://github.com/Cubays/cubays/releases/tag/v1.0.0) | 可以使用同一份标准包。[官方说明](https://github.com/Cubays/cubays/releases/tag/v1.2.0)列出的 1.2.x 不支持这版宿主。 |
| 已装 2.2 和配套的 0.16.3 桥接运行库 | 如果要由桥接直接控制播放或编辑时间线，保留 [2.2](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0)。 |

2.5 标准版可以查看轨道、调整插入插件参数和快捷控制器，也能编辑本机 MIDI 文件副本及 Ample 技法。它只用 SDK，关闭了直接编辑工程时间线、执行宿主命令和自动走带。安装会保留 Cubays 核心。

## 在 Cubase 中查看与确认

在工程下区打开 **Cubays → Codex Bridge**。左侧跟随选中的混音通道，点插槽查看插件参数。横条显示归一化值，右侧数字采用插件显示的单位。横条只供查看。

1. 在 Codex 中要求预览参数调整或实时曲线。通过目标检查后，面板切到「写入预览」。预览有效期 120 秒。用左右箭头切换待处理的预览。
2. 选中对应的轨道。单次调整先关 W，点「应用」，再于 5 秒内点「确认写入」。点「丢弃」会让预览立即失效。也可以只在 Codex 中确认，每条预览只能提交一次。
3. 写曲线时先核对时间和数值。播放中点「自动开 W」，再点「确认开 W」。没有这个选项时，先手动打开 W，再重新预览。请保持播放直到手势结束。「停止手势」会保留已写入的部分，保存前请核对自动化轨。

「最近操作」在内存中保留最近 8 条参数记录，换工程会清空。本机 MIDI 文件操作和宿主历史不在其中。标题栏显示本机服务状态和近期请求。点权限标记可刷新检查。

![离线示例，使用虚构数据](https://raw.githubusercontent.com/CartersofBarbel/cubase-codex-bridge/v2.4.0/docs/panel-zh.png)

## 安装

准备 Windows x64、Python 3.11 以上版本和 Codex CLI。退出 Cubase，解压 本机的 2.5.1 Windows x64 测试包，在该目录打开 PowerShell。请保留备份路径。已经注册过 cubays 的用户跳过最后三行。

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

Cubays 1.x 也可在「设置 → Mods」安装内层 `cubays_bridge-2.5.1.zip`。通过这个页面从 2.2 升级要重新指定副本。脚本升级会在没有新配置时迁移旧授权。重启 Cubase 和 Codex 会话后先查 `cubase_status`。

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

1. 放好光标，核对预览中的目标和时间，确认这次写入。允许操作界面时，Codex 可以通过 Cubase 的运行控制菜单开始和停止播放。标准版本身没有走带接口。保持录音及穿插录音关闭。
2. 预览返回 `auto_write_available=true` 时，Codex 可在播放期间自动开 W 并写入。原来开着的 W 会保留。快捷控制器和不支持此功能的插件仍需手动开 W。
3. 结束或取消后检查 `switches_restored`。如果原来 R 是关的，回放曲线时要开 R、关 W。建议另存新版本，重开回放核对。[调用参数和限制](cubays-timeline/README.md#定时手势)

**实测范围**　在 Cubase 16.0.10.208 和 Cubays 1.2.1 上，3.1 秒曲线在保存并重开副本后可回放，6.2 秒曲线在工程稍后的位置写入并在同一会话回放。点与点之间的形状可能变化。另有几次 W 仍开着，但宿主写入活动中断。若返回 `stopped_write_inactive` 或 `write_activity_missing`，请停止播放，核查曲线和 R/W。已写的部分可能保留，不要自动重试。

## 隐私与恢复

桥接不采集音频。MIDI 文件留在本机，工具只返回统计和编辑结果。工程路径、轨道名、插件参数和你的指令会进入所用客户端的上下文。请勿把工程或 MIDI 文件上传到公开 Issue。

需要回退时，退出 Cubase，运行 `.\Install.ps1 -Restore "安装时输出的备份目录"`。要移除 Codex 注册项，运行 `codex mcp remove cubays`。

标准包只用 SDK。源代码里的实验性适配器依赖未公开的宿主接口。升级后需重新验证。与 Steinberg 无隶属关系，不含 Cubase、第三方音源或音乐工程。

[源码构建和测试](cubays-timeline/README.md#兼容性与源码) · [上游项目与许可](cubays-timeline/THIRD-PARTY.md)
