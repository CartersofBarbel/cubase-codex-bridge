# Building Cubase Codex Bridge

Use a Windows x64 MSVC developer shell with CMake, Ninja and Python 3.11 or later. From the repository root run the following commands. The scans assume a sibling clone of [Cubays v1.2.1](https://github.com/Cubays/cubays/tree/v1.2.1).

~~~powershell
.\build.ps1
python -I -B -X utf8 ..\cubays\scripts\reuse_scan.py cubays-timeline\cubase.json --focus cubays_bridge --strict
python -I -B -X utf8 ..\cubays\scripts\reuse_scan.py cubays-timeline\classic\cubase.json --focus cubays_bridge --strict
~~~

Use a fresh build folder for each SDK. Never point staging at an installed mod directory. The default build includes the panel and MCP client. It excludes the experimental provider, private adapter and legacy runtime. The historical cubays-context tree contains the interface headers used by offline tests. Keep private host calls in the classic adapter and maintain its build list and touchpoint table together.

## Test the panel

Build [cubays-preview](https://github.com/Cubays/cubays/tree/v1.2.1/tools/preview) from source. Set the Cubase installation path in a local copy of the scene next to the original. The default scene targets the production DLL. When the renderer supplies only the selected channel, the panel starts without a bridge pipe.

~~~powershell
..\cubays\build\cubays-preview.exe docs\scene.json --out build\render
~~~

To render a curve with synthetic activity, build the test-only DLL. It has no pipe or write implementation.

~~~powershell
cmake --build build --target bridge-scene
New-Item -ItemType Directory -Force build\scene | Out-Null
Copy-Item build\bridge-scene.dll build\scene\
Copy-Item docs\scene-mod.json build\scene\mod.json
..\cubays\build\cubays-preview.exe docs\curve.json --out build\curve
~~~

## Review checklist

- Keep the stable mod ID and panel ID. Guard optional SDK calls and handle incomplete host tables.
- Supply both languages for the UI and documentation. Keep the package, manifest, client, changelog and hashes in sync.
- Use synthetic fixtures. Omit project data, MIDI, audio, account details and personal paths from issues, commits and artifacts.
- Use a designated disposable copy for live checks. State the exact host build tested. A fixture or SDK build alone does not establish live compatibility.

## 中文说明

在 Windows x64 的 MSVC 开发环境中运行上面的构建和检查命令。标准包只发布 SDK 版。实验适配器、测试场景、旧版核心不进入安装包。离线预览仅用模拟数据，在场景副本中填写 Cubase 安装位置。请勿提交工程、MIDI、音频、私人路径或凭据。实机验证仅使用专门的测试副本，记录准确版本，区分编译、模拟测试与实机结果。

## Feature previews / 功能预览版

When a push to `main` raises the major or minor version in `cubays-timeline/mod.json` to a new X.Y.0, GitHub Actions builds the standard package on Windows and runs the offline tests. It publishes a pre-release with the bundle, Mod ZIP, source and three SHA-256 files. Maintain the versioned links in both READMEs, both changelogs and the host test scope before merging. A pre-existing tag reserves that version for a manually verified release. A patch or documentation change does not publish a new release. The workflow has no access to Cubase or local projects.

当 `main` 中的桥接清单升级到新的 X.Y.0 时，GitHub Actions 在 Windows 上构建标准版并运行离线测试。通过后自动发布预览版，附完整包、Mod 压缩包、源码和三份 SHA-256。合并前更新中英文下载链接、更新日志和真机测试范围。已有标签的版本保留给手动发布，补丁与文档修改不自动发版。云端构建不访问用户本机的 Cubase 或工程。
