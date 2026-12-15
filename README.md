# Cubase Codex Bridge

**简体中文** · [English](README.en.md)

在 **Windows 版 Cubase 16** 里，用中文告诉 Codex 你想检查哪条轨、调整哪些音符，或在哪几个小节写自动化。桥接通过 Cubays 访问当前工程，**默认只读**。

[下载 Windows 完整包](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/download/v2.2.0/Cubase-Bridge-2.2.0-Windows-x64.zip) · [查看版本与校验值](https://github.com/CartersofBarbel/cubase-codex-bridge/releases/tag/v2.2.0) · [详细工具手册](cubays-timeline/README.md)

## 可以怎么用

| 你想做什么 | 可以这样对 Codex 说 |
| --- | --- |
| 查看混音参数 | 列出当前选中轨的插入插件，读取压缩器的 Threshold 和 Ratio。 |
| 编辑 MIDI | 预览把当前片段里选中的音符力度降低 5，告诉我会改几个音。 |
| 写自动化 | 预览第 9 到 13 小节的声像变化，从居中到略偏左再回到居中，保留已有点。 |
| 调整吉他技法 | 检查选中的 Ample 吉他音符能否改为闷音，先别提交。 |

支持直接修改已有 MIDI 片段、CC 和 Ample v3 控制键，也能把本地 MIDI 版本的差异回填到匹配的片段。音量、声像和静音可按小节写点，无需播放。写插入插件的连续参数时，Codex 可以在你确认后自动开 W、播放并收尾。

## 安装

已验证 **Cubase Pro 16.0.5.174 · Windows x64 · Cubays 0.16.3 · Python 3.13**。请先安装 [Cubays 0.16.3](https://github.com/Cubays/cubays/releases/tag/v0.16.3)、[Python 3.11 或更高版本](https://www.python.org/downloads/windows/) 和 [Codex CLI](https://developers.openai.com/codex/cli/)。Cubays Terminal 可选。

1. 退出 Cubase，解压上面的 **Windows 完整包**，在解压目录打开 PowerShell。
2. 检查版本，安装桥接并注册本机 MCP 服务。安装会备份并替换 Cubays 运行库，请保留输出的备份路径。

```powershell
.\Install.ps1 -CheckOnly
.\Install.ps1
$python = (Get-Command python.exe).Source
$client = "$env:APPDATA\Cubays\mods\cubays_bridge\client\cubays_mcp.py"
codex mcp add cubays -- $python -I -B -u $client
```

3. 启动 Cubase，打开工程。新建 Codex 会话，输入 `/mcp`，确认能看到 `cubays`。可以先这样检查连接。

> 只用 cubays 检查连接，告诉我当前是否只读、能看到多少条轨道。不要修改工程。

## 允许修改一个工程副本

先用 Cubase 将工程备份到**独立文件夹**，根目录只留一份 CPR。把下面的示例路径换成你的副本路径，再运行命令。脚本只指定允许写入的目标，不负责复制文件。

```powershell
.\Set-WriteTarget.ps1 -ProjectCopy "D:\Music\TestCopy\Demo.cpr"
```

在 Cubase 打开这份副本，先让 Codex 核对工程与轨道，再要求预览。**确认后再提交**。直接时间线修改可用 Ctrl+Z 撤销，满意后在 Cubase 中手动保存。恢复只读时运行 `.\Set-WriteTarget.ps1 -ReadOnly`。

## 怎么写插件推子自动化

**不用自己按播放，也不用开 W。** 在已允许写入的工程副本里，把光标放到起点。告诉 Codex 哪条轨、哪个插槽、哪个参数、怎么变、用多久。可以直接这样说。

> 只用 cubays。在人声轨第 2 个插槽的压缩器上，从当前光标开始，用 3 秒把 Threshold 从 −15 dB 降到 −20 dB。先核对插件和参数，预览给我看。等我说“开始写入”后，自动开 W、播放并写入，结束后恢复开关。

确认前先看清目标和数值。写入时 Cubase 会正常出声，请避免操作其他推子。Codex 只停止自己启动的播放，并尝试恢复插件原来的 W 和 R。原本就在播放时，曲线从提交时的播放位置开始，写完继续播放。

写完展开自动化轨检查曲线。回放时确认 **R（读取）** 已开。实时写入适用于插件开放的连续自动化参数，最长 30 秒。详见[插件自动化说明](cubays-timeline/README.md#插件参数和快捷控制器的实时手势)。

## 隐私与恢复

桥接不采集音频。MIDI 文件留在本机，工具只返回统计和编辑结果。工程路径、轨道名、插件参数和你的指令会进入所用客户端的上下文。请勿把工程或 MIDI 文件上传到公开 Issue。

需要回退时，退出 Cubase，运行 `.\Install.ps1 -Restore "安装时输出的备份目录"`。要移除 Codex 注册项，运行 `codex mcp remove cubays`。

本项目使用未公开的宿主接口，升级 Cubase 或 Cubays 后需重新验证。与 Steinberg 无隶属关系，不含 Cubase、第三方音源或音乐工程。

[源码构建和测试](cubays-timeline/README.md#兼容性与源码) · [上游项目与许可](cubays-timeline/THIRD-PARTY.md) · [Cubays 运行库修改说明](cubays-context/loader/src/core_main.cpp)
