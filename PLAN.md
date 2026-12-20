# xie 功能并集与验收进度

[v0.3.0](https://github.com/Coh1e/xie/releases/tag/v0.3.0) 为预发行版，标签指向 626da72。按用户决定保留 [v0.2.0](https://github.com/Coh1e/xie/releases/tag/v0.2.0) 为 Latest。仍需实机验收。

## 当前阶段 v0.3.0

- [x] Windows MinGW 完整版按需加载两组依赖。重链后首次短文编辑 886.86 → 85.06 ms，1 MB 三次 40.94/44.27/40.21 ms，10 MB 两次 89.82/84.18 ms。并发索引 200 键提交 P95 4.65 ms。阶段耗时、资源与渲染对照见 SPEC §7.1。
- [x] Windows 完整门禁通过。CTest 47 通过，独立窗口站剪贴板跳过。[常规 CI](https://github.com/Coh1e/xie/actions/runs/50599182052/job/156130004642) 三项剪贴板均通过。三种图形协议各 34 张图表通过，关闭按需加载的静态版也通过导出。Linux WSL 25/25。
- [x] [六平台应用包](https://github.com/Coh1e/xie/actions/runs/50599182609) 通过。macOS Intel 的 desktop-watch 首次约 3 秒后失败，日志未定位断言，同一提交重跑通过，保留为待复核项。解压后验证 Windows 150%/200% 坐标和渲染导出、Linux x64 Xvfb 144/192 DPI、Chrome Headless 中文首屏。CI 覆盖浏览器输入和 IndexedDB。
- [x] 按用户最新要求仅发布预发行版。GitHub 七个资产摘要和公开下载均逐个比对通过。六个应用压缩包另核对了包内文件与各自的 SHA-256。未改动 xie-render-v1。

## v0.2.0 记录

- [x] 对照固定版 markdown-reader 的 src/app/mod.rs、key_handlers.rs 与 src/config.rs。树滚轮均按三行移动，点树目录切换展开，标签栏及标签列表支持单击。补齐终端正文与路径搜索单击确认。xie 通过 tabs_reference 或 tabs_open 复用已开标签。项目会话按根目录恢复，跳过不可用路径，另保存选区与模式。显式文件启动保持临时会话。新增 Mermaid 设置的保存和取消，仍使用 Merman 单一文本后端。
- [ ] 分端验证输入法、剪贴板及高 DPI。Linux WSL 定向回归 25/25。对 Linux x64 发行包另用 Xvfb 144/192 DPI 执行编辑与坐标检查。Windows 发行包验证 150% 和 200% 输入区域与鼠标换算。[本版 Windows CI](https://github.com/Coh1e/xie/actions/runs/50588714709/job/156097679725) 三项剪贴板测试实际通过。本机隔离窗口站不可用。真实候选框、跨屏缩放和 iTerm2 留待有实机时验收。
- [x] 复现随包 README 的预览降级。v0.1.0 的行索引 1080 对应只含 `\newcommand` 的 TeX 示例。已改用共享宏解析规则识别定义并保留代码，普通图形、混合内容与错误路径各自回归。
- [ ] 优化冷启动和大文件首次编辑。Windows Release 删除未用节与符号，首轮投影预留行数组，10 MB 首次编辑和内存改善，冷启动及 1 MB 预算仍不达标。见 §7.1。
- [x] 按 M8 复跑长测、回归及资源检查。[常规 CI](https://github.com/Coh1e/xie/actions/runs/50588714709)和[六平台构建](https://github.com/Coh1e/xie/actions/runs/50588714753)通过。发布后匿名下载六个应用包与 SHA256SUMS，Windows 首次传输超时后重试成功，七份文件摘要全部匹配。Windows 包打开 README 后不再误报，Chrome Headless Shell 打开 Web 包可见中文、任务框与表格。

### v0.2.0 验收数据

Windows 完整 check.ps1 通过，本地 CTest 45 项通过、隔离剪贴板 1 项跳过。下列长测均为 600 秒，Windows 按 CMake 目标的相同程序和参数执行，Linux 使用 tui-fuzz-10m。

| 路径 | 完成量 | 资源 |
| --- | --- | --- |
| Windows Core | 45,463,297 次编辑、710,365 次索引重建 | 私有内存峰值 8.0 MB，句柄 63 → 63 |
| Windows TUI | 15,303,552 次编辑、79,712 次索引比较 | 598 次采样，峰值 2,805,760 字节，句柄 108 → 108 |
| Windows 无头 IME | 2,465,692 轮，1,231,575 次提交、1,234,117 次取消 | 私有内存峰值 20.5 MB，句柄 145 → 151 |
| Linux TUI | 21,027,504 次编辑、109,536 次索引比较 | 598 次采样，峰值 8,032,256 字节，文件描述符 3 → 3 |

## v0.1.0 下载与发行基线

- [x] 确认现有 xie-render-v1 仅包含渲染库，保留不变。应用使用独立版本 v0.1.0。
- [x] 复用已发布依赖，打包原生桌面、终端、命令行阅读器及浏览器单文件，附带字体、许可和 README。Windows x64、Linux x64 本地解压后已验证命令行和桌面图形，Web 压缩包校验通过。
- [x] master 提交 [7e4507c](https://github.com/Coh1e/xie/commit/7e4507cc4aafe09c9c86f716f4117b094cde68dc) 的[常规检查](https://github.com/Coh1e/xie/actions/runs/50562419062)和[应用构建](https://github.com/Coh1e/xie/actions/runs/50562419861)均通过。应用构建参数为 `reuse_release=true`、`publish=false`、`app_version=0.1.0`，渲染库发布任务跳过。
- [x] v0.1.0 标签指向 7e4507c，已设为 Latest。Windows x64、macOS Intel 和 Apple Silicon、Linux x64 和 ARM64、Web 共六份应用包与 [SHA256SUMS](https://github.com/Coh1e/xie/releases/download/v0.1.0/SHA256SUMS) 已逐个比对 GitHub 草稿摘要，发布后不带凭据重新下载，七份文件与本地逐字节摘要一致。各包均含 README 与许可。

Windows 发行包在仅有系统 PATH 的环境通过命令行中文章节提取。SDL 无头截图确认中文流程图和公式可显示。打开 README 时底栏出现过 Preview unavailable，具体触发内容待查。Web 包的 xie.html 用 Chrome Headless Shell 直接打开，首次截取过早得到空白帧，延长等待后确认中文、任务框与表格。签名、公证、真实高 DPI、输入法及系统剪贴板不在已通过范围内。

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
| §2、§3 配置与编辑 | 对照 src/config.rs，补齐 TUI 默认编辑模式、两种预览高度及公式 text 别名。test/session.cmake、test_tui_session.c、test_pty.c、test_tui.c 覆盖保存、反向切换及高度。 | 参考实现图表与公式默认 30/20 行，xie 保留 24/24。桌面与网页共用 SDL 编辑器，未套用终端配置。 |
| §2 快捷键 | 对照参考 README 的 Viewer、Hybrid 和 Tabs。TUI 普通预览支持 gg/G、d/u、V、yy、gt/gT、数字、反引号和 T。src/tui/main.c 处理按词、行删除和临时编辑命令。桌面 desktop-edit、desktop-vim、desktop-tabs 通过。 | 真实 macOS Option/Cmd 上报、浏览器拦截与键盘布局待验。 |
| §3 树、鼠标与搜索 | TUI 支持 H、方括号、/、Ctrl+N/P、Tab、o/f 和冒号行号。test_pty.c 覆盖树导航和鼠标跟随表格链接。desktop-tree、desktop-search、desktop-outline 通过。 | 逐一核对标签列表点击、树滚动与焦点切换。网页未验证物理鼠标。 |
| §4 会话与磁盘 | tui-session、tui-repository、catalog-search、desktop-watch、desktop-session 通过。test_tui.c 检查保存失败仍为脏、删除重建冲突、确认前再次变化和后台重载过期。 | 真实多进程写入、浏览器配额不足和文件导入导出待验。 |
| §5 表格与图形 | TUI 表格可横纵平移、放大和编辑单元格。新增 mermaid_mode 的 auto/text/image，沿用 xie 默认 auto。Linux 三种图形协议各 34 种图表通过。desktop-table、desktop-formula、desktop-image、desktop-diagram 通过。 | 参考实现默认 text，可选 mermaid_text_backend 的 auto/sugiyama/native。xie 只用 Merman，不支持切换这两种文本布局实现。 |
| §6 共享边界 | C11 经 C ABI 调用渲染器，桌面和浏览器共用 SDL 代码。终端协议只适用于 TUI。 | 仍需核对并发索引下的取消与过期结果，以及真实设备上的资源变化。 |
| 阅读器 CLI | 参考 tests 下 section_extract、export_html、check_links。test/export.cmake 增加跨平台标准输入 Unicode 章节与文本导出回归。 | 分开验收桌面界面和浏览器交互，Node 仅验证命令行。 |
| 预编译依赖 | [1b22f16 六平台复测](https://github.com/Coh1e/xie/actions/runs/50560078338) 全通过。renderers.yml 设 reuse_release=true、publish=false，跳过 Rust 生产与发布。 | 新增 Mermaid 模式在此提交之后，验收证据分开记录。 |

- [x] 复测 Unicode 章节和文本导出。Windows 两个命令行入口、WSL Linux 9/9 项及上述六个平台通过。WASM 用 Node 和标准输入，浏览器另验 DOM 和 IndexedDB。
- [x] 复测索引与保存异常。Windows 通过 tui-index-bench，第三轮 10000 条目 28.70 ms，冲突与撤销见上表。
- [ ] 真实系统剪贴板。Windows 私有窗口站创建失败，具名错误 5、自动命名错误 183。内存和传输测试通过，未修改用户剪贴板。
- [ ] 启动仍超标。并行长测时 Windows 重链后短文 CreateProcess 1554.04 ms，1 MB 常规和提前输入分别为 62.71 和 55.55 ms。详见 SPEC §7.1。

### 稳定性记录

应用代码 d641ea8 之后只改发行脚本和文档。Windows 再次执行三项 600 秒测试，均按 CMake 目标的命令直接运行，退出码均为 0。

| 路径 | 核对量 | 资源 |
| --- | --- | --- |
| Core | 41,582,081 次编辑、649,721 次索引重建 | 私有内存峰值 7.6 MB，句柄 63 → 63 |
| TUI | 14,517,552 次编辑、75,616 次索引比较 | 598 次采样，私有内存峰值 2,818,048 字节，句柄 108 → 108 |
| 无头 IME | 2,299,570 轮，含 1,151,075 次提交和 1,148,495 次取消 | 私有内存峰值 20.7 MB，句柄 145 → 151 |

WSL Linux 的 tui-fuzz-10m 通过，19,847,280 次编辑、103,392 次索引比较，文件描述符保持 4。Windows 长测结束后单独测 1 MB 启动到首键提交，三轮分别为 64.15、50.92、59.71 ms，仍高于 50 ms。

增加 mermaid_mode 后 Windows 完整 check.ps1 通过，CTest 44 项通过，1 项剪贴板隔离测试跳过。三种协议各 34 种图表通过。WSL Linux 9/9 项通过。

[1b22f16 常规 CI](https://github.com/Coh1e/xie/actions/runs/50560077756) 通过。Windows 首轮 600 秒验收中，Core 做了 40,325,825 次编辑、630,092 次索引重建，私有内存峰值 8.0 MB，句柄 63 → 63。TUI 做了 14,788,320 次编辑、77,024 次索引比较，598 次采样中句柄保持 108。无头 IME 完成 2,282,164 轮，私有内存峰值 21.7 MB，句柄 146 → 152。该轮早于 mermaid_mode。

同一 build 目录不要并发启动多个 CMake 配置。首次并行启动导致两个目标配置冲突、查询头文件重复生成。已串行重跑 preset 恢复，首轮 Core 和 TUI 用目标对应程序及相同参数重跑成功。

## 待办与恢复顺序

1. [ ] **继续逐项核对功能并集。** 以表中固定提交为准，继续核对参考项目的鼠标焦点、树操作、搜索结果打开规则、会话恢复和 Mermaid 文本布局差异。对照 SPEC §1 至 §6 逐项补充各端的验收证据，保留已有扩展。
2. [ ] **复核平台边界。** 在真实 Windows 终端用微软拼音连续操作 10 分钟，核对组合、取消、提交、候选位置、快捷键、剪贴板、缩放和退出恢复。此前本地隔离窗口站不可用时剪贴板测试跳过，不能据此断言系统剪贴板通过。另验 macOS iTerm2、真实键盘和输入法。WezTerm 只验证了兼容协议。
3. [ ] **单独验收 GUI 与 WASM。** 在原生窗口检查高 DPI、选择与输入法、文件监视、冲突恢复、图片和图表。浏览器实测系统输入法、快捷键拦截、刷新重开、存储失败和文件导入导出。Node 和无头浏览器通过的范围有限，Windows Edge 本机此前未返回 DOM。
4. [x] **Windows TUI 启动和首次编辑。** 本轮样本达到 SPEC §7.1 对应预算。10 MB 标签切换与相对链接提交 P95 为 0.544/0.467 ms，1 MB Wiki 跳转 4.700 ms。保留终端接收与物理显示的区别，后者仍需实机。
5. [ ] **完成 M8 实机验收。** 626da72 的自动长测均通过。Windows Core 十分钟 47,798,657 次编辑和 746,855 次索引重建，句柄 63 → 63。TUI 15,623,616 次编辑、81,376 次索引比较，私有内存峰值 2,056,192 字节，句柄 79 → 79。无头 IME 2,579,393 轮，句柄 145 → 151，未验证真实候选框。Linux TUI 19,949,952 次编辑，103,936 次索引比较，文件描述符 3 → 3。按第 2、3 项补实机验证，复核 macOS Intel 文件监视，代码再改后重跑自动验收。
   - macOS Intel 复核中。首轮 `desktop-watch` 用时 3.09 秒，日志无断言位置。已定位 libuv 异步创建 FSEvents 流与首次快照的时序窗口。原生 Windows 和 WSL Linux 的 `desktop-watch` 各连续通过 5 次，待两种 macOS 架构回归。
6. [ ] 逐条复核验收证据后再判断目标是否完成。剩余问题和未验证项继续保留在本文件。

## 常用入口

按 [AGENTS.md](AGENTS.md) 刷新 Windows PATH，并按 README 选择生成器。已有 build 沿用原生成器。不要把本机旧的手动库路径当成新环境的默认配置。

- 本地门禁用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1`，应用集成另跑 `ctest --test-dir build --output-on-failure`。
- 原生完整版用 `cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，再运行 `cmake --build build`。终端图表检查用 `cmake --build build --target tui-chart-gallery`。
- 浏览器用 `emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，构建后运行 CTest 及 `browser-ime-check`、`browser-store-check`。浏览器检查需可用的 Chromium 系浏览器。
