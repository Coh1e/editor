# 已交付

下列勾选表示功能已落地。M0 至 M8 的最终验收仍以 SPEC §7、§8 和[当前待办](README.md#待办与恢复顺序)为准。

- [x] 共享 Core 与独立 TUI。源码、混合和预览，软换行、选区、剪贴板、撤销重做、查找、保存与磁盘冲突处理。
- [x] 文件树、标签、项目会话、历史、大纲、跨文档搜索、Wiki 链接与补全、反向链接、局部关联图、Git 状态和忽略规则。
- [x] 基础 Vim、配置与主题、代码高亮、文档头、表格、图片、静态 HTML 子集、Mermaid 和 LaTeX。终端支持字符、Kitty、Sixel、iTerm2 内联图片输出。
- [x] SDL3 桌面编辑器与浏览器实验版。复用 C 编辑与渲染代码，浏览器有文件导入、持久化和输入处理。各端具体行为见 [README.md](../../README.md)。
- [x] xie-reader 和 xie-tui 共用章节提取、链接检查、HTML 导出。暂停前补齐 Unicode 标题匹配及 `--text-render` 字符图和 Unicode 公式导出。
- [x] [xie-render-v1](https://github.com/Coh1e/www-editor/releases/tag/xie-render-v1) 已发布。Windows x64 MinGW、Linux glibc x64/ARM64、macOS Intel/Apple Silicon、wasm32-unknown-emscripten 共六套静态库、C 头文件、字体、许可证及六份 SHA-256。Merman 启用全部图表，RaTeX 同包。固定版本见 [tools/render_versions.cmake](../../tools/render_versions.cmake)，浏览器要求 Emscripten 7.0.5 和 Wasm EH。
- [x] CMake 按目标平台和 ABI 选包，校验、缓存、静态链接。使用 `-DXIE_PREBUILT=ON` 无需本地安装 Rust。保留镜像、独立摘要、离线包和手动库路径。
