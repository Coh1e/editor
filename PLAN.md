# xie 功能并集与验收进度

已从 master 的 fee7750 恢复开发。当前已交付可运行版本，尚未完成逐项验收。

## 目标与范围

以 [SPEC.md](SPEC.md) 和 [leboiko/markdown-reader](https://github.com/leboiko/markdown-reader) 的功能并集为目标，先实现功能，暂不以体积为优先。先 TUI，再桌面 GUI 和 WASM，最后做渲染依赖的 CI 预编译与发布。自写应用代码用 C11，第三方库可经 C ABI 使用。桌面不用 WebView，浏览器用 Emscripten，不手写 JS。后续用户指令已恢复 GUI 和 WASM 范围。

## 已交付

下列勾选表示功能已落地。M0 至 M8 的最终验收仍以 SPEC §7、§8 和下方待办为准。

- [x] 共享 Core 与独立 TUI。源码、混合和预览，软换行、选区、剪贴板、撤销重做、查找、保存与磁盘冲突处理。
- [x] 文件树、标签、项目会话、历史、大纲、跨文档搜索、Wiki 链接与补全、反向链接、局部关联图、Git 状态和忽略规则。
- [x] 基础 Vim、配置与主题、代码高亮、文档头、表格、图片、静态 HTML 子集、Mermaid 和 LaTeX。终端支持字符、Kitty、Sixel、iTerm2 内联图片输出。
- [x] SDL3 桌面编辑器与浏览器实验版。复用 C 编辑与渲染代码，浏览器有文件导入、持久化和输入处理。各端具体行为见 [README.md](README.md)。
- [x] xie-reader 和 xie-tui 共用章节提取、链接检查、HTML 导出。暂停前补齐 Unicode 标题匹配及 `--text-render` 字符图和 Unicode 公式导出。
- [x] [xie-render-v1](https://github.com/Coh1e/xie/releases/tag/xie-render-v1) 已发布。Windows x64 MinGW、Linux glibc x64/ARM64、macOS Intel/Apple Silicon、wasm32-unknown-emscripten 共六套静态库、C 头文件、字体、许可证及六份 SHA-256。Merman 启用全部图表，RaTeX 同包。固定版本见 [tools/render_versions.cmake](tools/render_versions.cmake)，浏览器要求 Emscripten 7.0.5 和 Wasm EH。
- [x] CMake 按目标平台和 ABI 选包，校验、缓存、静态链接。使用 `-DXIE_PREBUILT=ON` 无需本地安装 Rust。保留镜像、独立摘要、离线包和手动库路径。

## 恢复基线与验证证据

仓库为 `Coh1e/xie`，分支 `master`。写入本文件前本地 HEAD 与 origin/master 均为 `8cb841e69dfcd0cc7403c95ce35a3702fb7883bd`，工作区干净，没有待保存的功能改动。其后的收尾提交仅新增本文件。恢复时先执行 `git status --short --branch`、`git log -5 --oneline` 和 `git log -1 -- PLAN.md`，以实际仓库为准。构建缓存、临时截图和日志在本地 build 下，不属于交付源码。

| 提交或环境 | 已验证范围 |
|---|---|
| `8e9ac6d` 发布标签 | [应用 CI](https://github.com/Coh1e/xie/actions/runs/50183517152) 和 [发布工作流](https://github.com/Coh1e/xie/actions/runs/50183534486) 通过。六平台消费端、汇总校验、公开匿名下载、离线缓存复用通过。后续应用改动未重发依赖库。 |
| `c4b3d8a` | [发布说明及检查](https://github.com/Coh1e/xie/actions/runs/50188033784) 通过。 |
| `d798802` | [章节提取 CI](https://github.com/Coh1e/xie/actions/runs/50190143648) 通过。两个原生入口核对 Unicode 标题、实体、子节和 CRLF。 |
| `8cb841e` | [Windows 和两种 Mac 的 CI](https://github.com/Coh1e/xie/actions/runs/50192380383) 通过。Windows 本地完整版两个导出入口及无渲染库的基础版阅读器通过。无 Rust 的 WASM 构建 21/21 项通过，Node 另实测标准输入文本导出。 |
| 终端与浏览器 | WSL Xvfb 下核对 xterm 407、Kitty 0.45.0、WezTerm 的中文、图表、公式和缩放。Kitty 和 WezTerm 另核对滚动与返回。Chrome Headless Shell 验证过 IME DOM 和 IndexedDB 跨进程恢复。具体环境和局限见 SPEC §5、§7、§8。 |

## 功能对照与本轮验证

参考版本固定为 [markdown-reader 9bb3c72](https://github.com/leboiko/markdown-reader/tree/9bb3c721dc770aa76911ae34b463fefdd4c9043c)。本地副本在 build/reference-9bb3c72。

| 范围 | 对照结果与证据 | 尚需核对 |
| --- | --- | --- |
| TUI 配置与编辑 | 对照 src/config.rs，补齐默认编辑模式、两种预览高度及公式 text 别名。test/session.cmake、test_tui_session.c、test_pty.c、test_tui.c 覆盖保存、反向切换及高度。Linux 定向测试 7/7 通过。 | Mermaid 的 auto、text、image 选择与文本后端仍需对照。终端行高与按键配置不直接套用到 GUI。 |
| 阅读器 CLI | 参考 tests 下 section_extract、export_html、check_links。test/export.cmake 增加跨平台标准输入 Unicode 章节与文本导出回归。 | 分开验收桌面界面和浏览器交互，Node 仅验证命令行。 |
| 预编译依赖 | renderers.yml 增加 reuse_release，只消费已发布包，跳过构建与发布。 | 六平台复测结果待记录。 |

## 待办与恢复顺序

1. [ ] **继续逐项核对功能并集。** 先记录参考仓库的实际提交，再对照其 README、源码和测试及 SPEC §1 至 §6。上次查到章节提取和文本导出，已补齐两项，尚无完整覆盖结论。逐项记录 TUI、桌面、WASM 的适用性、证据和差异。优先复核配置与会话、快捷键与鼠标、搜索与跳转、表格和图形降级、导出及链接检查。保留现有扩展，区分设计差异与缺失。
2. [ ] **复核平台边界。** 在真实 Windows 终端用微软拼音连续操作 10 分钟，核对组合、取消、提交、候选位置、快捷键、剪贴板、缩放和退出恢复。此前本地隔离窗口站不可用时剪贴板测试跳过，不能据此断言系统剪贴板通过。另验 macOS iTerm2、真实键盘和输入法。WezTerm 只验证了兼容协议。
3. [ ] **单独验收 GUI 与 WASM。** 在原生窗口检查高 DPI、选择与输入法、文件监视、冲突恢复、图片和图表。浏览器实测系统输入法、快捷键拦截、刷新重开、存储失败和文件导入导出。Node 和无头浏览器通过的范围有限，Windows Edge 本机此前未返回 DOM。
4. [ ] **处理 SPEC §7.1 性能差距。** Windows 重链后冷启动超标，1 MB 首次编辑未稳定达到 50 ms。保留 CreateProcess、入口到首帧、首键提交和实际呈现四段数据，复测大文档及并发索引。旧 GUI 的 bench-check 通过不能证明 TUI 达标。Sixel 缩小时保留细线的图表全量测试增加约 19%，该项包含额外像素检查。
5. [ ] **完成 M8 验收。** 修复后在同一最终代码版本复跑完整检查、长期资源采样、索引一致性、保存失败恢复及 `fuzz-10m`、`tui-fuzz-10m`、`ime-soak`。历史长测不能替代最终版本或真实输入法。最后两次命令行改动仍需在 Linux 和各预编译包消费端对照复测，不要覆盖已发布的 v1。
6. [ ] 逐条复核验收证据后再判断目标是否完成。剩余问题和未验证项继续保留在本文件。

## 常用入口

按 [AGENTS.md](AGENTS.md) 刷新 Windows PATH，并按 README 选择生成器。已有 build 沿用原生成器。不要把本机旧的手动库路径当成新环境的默认配置。

- 本地门禁用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1`，应用集成另跑 `ctest --test-dir build --output-on-failure`。
- 原生完整版用 `cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，再运行 `cmake --build build`。终端图表检查用 `cmake --build build --target tui-chart-gallery`。
- 浏览器用 `emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，构建后运行 CTest 及 `browser-ime-check`、`browser-store-check`。浏览器检查需可用的 Chromium 系浏览器。
