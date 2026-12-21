# Cubase Codex Bridge 2.4

**简体中文** · [English](README.en.md) · [工具手册](cubays-timeline/README.md)

这个 Windows 插件通过 Cubays 官方 SDK 把 Codex 接到 Cubase。默认只读，不采集音频，不开启网络监听。由社区独立开发，与 Cubays 和 Steinberg 无隶属关系。

**我应该用哪个版本？**

| 现有环境 | 建议 |
| --- | --- |
| Cubase 16.0.10.208 + [Cubays 1.2.x](https://github.com/Cubays/cubays/releases/tag/v1.2.1) | 使用 2.4 标准版辅助混音。这组版本已做模拟测试，待实机验证。 |
| Cubase 16.0.5.174 + [Cubays 1.0.0](https://github.com/Cubays/cubays/releases/tag/v1.0.0) | 可以使用同一份标准包。[官方说明](https://github.com/Cubays/cubays/releases/tag/v1.2.0)列出的 1.2.x 不支持这版宿主。 |
| 已装 2.2 和配套的 0.16.3 桥接运行库 | 如果要自动开 W、控制播放、直接编辑时间线，保留 [2.2](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0)。 |

2.4 标准版可以查看轨道、调整插入插件参数和快捷控制器，也能编辑本机 MIDI 文件副本及 Ample 技法。它只用 SDK，关闭了直接编辑工程时间线、执行宿主命令和自动走带。安装会保留 Cubays 核心。

## 在 Cubase 中查看与确认

在工程下区打开 **Cubays → Codex Bridge**。左侧跟随选中的混音通道，点插槽查看插件参数。横条显示归一化值，右侧数字采用插件显示的单位。横条只供查看。

1. 在 Codex 中要求预览参数调整或实时曲线。通过目标检查后，面板切到「写入预览」。预览有效期 120 秒。用左右箭头切换待处理的预览。
2. 选中对应的轨道。单次调整先关 W，点「应用」，再于 5 秒内点「确认写入」。点「丢弃」会让预览立即失效。也可以只在 Codex 中确认，每条预览只能提交一次。
3. 曲线横轴是手势开始后的时间，纵轴是归一化值。面板发送手势需要目标 W 已开，面板不会自动播放。点「停止手势」可结束桥接手势，已写入的部分仍需在 Cubase 核查或撤销。

「最近操作」在内存中保留最近 8 条参数记录，换工程会清空。本机 MIDI 文件操作和宿主历史不在其中。标题栏显示本机服务状态和近期请求。点权限标记可刷新检查。

![离线示例，使用虚构数据](https://raw.githubusercontent.com/CartersofBarbel/cubase-codex-bridge/v2.4.0/docs/panel-zh.png)

## 安装

准备 Windows x64、Python 3.11 以上版本和 Codex CLI。从 [2.4.0 预发布页](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.4.0) 下载 Windows x64 完整包后，退出 Cubase，解压并在该目录打开 PowerShell。请保留备份路径。已经注册过 cubays 的用户跳过最后三行。

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

Cubays 1.x 也可在「设置 → Mods」安装内层 `cubays_bridge-2.4.0.zip`。通过这个页面从 2.2 升级要重新指定副本。脚本升级会在没有新配置时迁移旧授权。重启 Cubase 和 Codex 会话后先查 `cubase_status`。

## 允许修改一个工程副本

先用 Cubase 将工程备份到**独立文件夹**，根目录只留一份 CPR。把下面的示例路径换成你的副本路径，再运行命令。脚本只指定允许写入的目标，不负责复制文件。

```powershell
.\Set-WriteTarget.ps1 -ProjectCopy "D:\Music\TestCopy\Demo.cpr"
```

在 Cubase 打开这份副本，先让 Codex 核对工程与轨道，再要求预览。**确认后再提交**。满意后在 Cubase 中手动保存。恢复只读时运行 `.\Set-WriteTarget.ps1 -ReadOnly`。

## 怎么写插件推子自动化

单次调参数时先关 W。可以对 Codex 说“找到选中轨第二个插槽的 Threshold，预览降低 0.5 dB，给我看改动前后的显示值，等我确认”。

标准版可对已开启 W 的连续参数发送定时手势，无法启动播放或确认时间线已写入。需要自动开 W 和自动播放时，请保留上表的 2.2 环境。在 2.2 里放好光标，指定插件、参数、范围和时长，先预览。只有 `auto_play_write_available=true` 时才确认自动写入。Codex 随后可以开 W、播放、写入并尝试恢复开关。最后展开自动化轨核对曲线。

## 隐私与恢复

桥接不采集音频。MIDI 文件留在本机，工具只返回统计和编辑结果。工程路径、轨道名、插件参数和你的指令会进入所用客户端的上下文。请勿把工程或 MIDI 文件上传到公开 Issue。

需要回退时，退出 Cubase，运行 `.\Install.ps1 -Restore "安装时输出的备份目录"`。要移除 Codex 注册项，运行 `codex mcp remove cubays`。

标准包只用 SDK。源代码里的实验性适配器依赖未公开的宿主接口。升级后需重新验证。与 Steinberg 无隶属关系，不含 Cubase、第三方音源或音乐工程。

[源码构建和测试](cubays-timeline/README.md#兼容性与源码) · [上游项目与许可](cubays-timeline/THIRD-PARTY.md)
