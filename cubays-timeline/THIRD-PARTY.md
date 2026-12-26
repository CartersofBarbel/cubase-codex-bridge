# Cubase Bridge 2.6 · 本地构建

- 当前使用 [Cubays 1.2.1 SDK 与 CMake](https://github.com/Cubays/cubays/tree/5badaaa21508e82cb4e7defca2149246b175dd20)，SDK 为 MIT。标准包仅安装 Mod，仅包含在源码中的独立实验性服务使用 Steinberg 的 MIT 接口头。
- 保留用于旧版兼容性对照的 Cubays 0.16.3 的构建基线为 [a043b70](https://github.com/Cubays/cubays/tree/a043b70b760e75c113070f00e4de95680ebae162)，Copyright © 2026 Cubays。完整源码包内 `cubays-context/loader/src/core_main.cpp` 是本地修改的入口。增加了一次宿主类工厂查询、主线程限定借用和关闭时释放，保留原版启动与退出流程。许可证、特别许可与第三方声明见 `cubays-context` 目录。
- VST3 接口来自 [Steinberg pluginterfaces 3.8.1](https://github.com/steinbergmedia/vst3_pluginterfaces/tree/4f547e8e102b47de4a8b8aaf343c73b700786372)，MIT，见 `cubays-context/third_party/pluginterfaces/LICENSE.txt`。
- 本地工程接口适配参考 [cubase-mcp](https://github.com/johannhartmann/cubase-mcp) 的接口编号、文档及编辑事务约定。Copyright 2026 Johann-Peter Hartmann，Apache License 2.0，见 `Apache-2.0.txt`。此处为 Windows x64 Cubays 适配，使用独立的本机管道、受限操作、部件级核验和撤销逻辑。未包含上游的服务器、调试、渲染或音频分析工具。
- Ample 技法参照本机安装的 Ample Sound 主面板手册 v3 第 2.2 节。未打包音源、采样、手册或任何个人工程。

- 可选的 [service_project.h](https://github.com/Cubays/cubays/blob/v1.3.0-pre.11/sdk/include/cubays/service_project.h) 来自 Cubays 1.3.0-pre.11，MIT，Copyright © 2026 Cubays。官方 [Cunductor 0.7.0](https://github.com/Cubays/cubays-cunductor/releases/tag/v0.7.0) 单独安装，使用本机标准输入输出通信。安装包不含该助手及其源码。
