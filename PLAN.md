# xie 功能并集与验收进度

[v0.3.0](https://github.com/Coh1e/xie/releases/tag/v0.3.0) 为预发行版，标签指向 626da72。按用户决定保留 [v0.2.0](https://github.com/Coh1e/xie/releases/tag/v0.2.0) 为 Latest。仍需实机验收。

## v0.3.0 后续

- [x] 复核功能并集并补齐滚轮焦点、文件树状态色和 Mermaid 字符图布局，详见下表及第 1 项。WSL Linux 26/26，WASM Node 22/22，Windows 完整门禁含 30 秒 fuzz 通过，三种协议各 34 图通过。
- Windows 链接 WASM 时 ConPTY 一次未等到 bottom，单跑连续 3 次通过。另有一次启动 0.05 秒无诊断退出，发现有按 PID 命名的遗留目录，未能追溯当次 PID。测试改为原子创建独立目录，重名时换后缀并保留旧数据，其他错误打印路径与错误码。

- [x] 修复浏览器 IndexedDB 检查偶发提前结束。旧探针在 Chrome 虚拟时间截止时读标题，曾读到 restoring。缩短虚拟预算可复现，原预算本机 5 轮未复现。现在使用 SDK emrun 接收事务完成回调，跨进程核对提交、恢复和写入冲突。反转正文比较后明确拒绝 restore mismatch。并行链接时一次浏览器启动超时，分开后完整 Chrome 连续 5 轮通过。
- [x] 浏览器增加“下载”和 Ctrl+Shift+M，独立于 Ctrl+S 和库内另存。Node 测试覆盖未保存草稿、预览、选区和重复按键。Chrome for Testing 159 连续 5 轮实际下载计划.md 并比对 UTF-8 BOM、中文、Emoji 和 CRLF。Chrome Headless Shell 没有在指定目录落盘，下载检查使用完整版 Chrome。 使用校验过的 xie-render-v1 正式包后 WASM CTest 22/22。增加阶段诊断后又通过两轮跨进程存储和下载，以及 IME DOM 检查。
- [ ] 实机由用户执行，见下方 B1 至 B4。旧版 v0.3.0 和 755087f 的测试包不含下载功能。

## v0.3.0 记录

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
| §1 启动和无界面处理 | 对照参考 main.rs、section_extract、export、checklinks。两个原生入口共用 CLI，reader-export、tui-export 和 Node 覆盖标准输入、章节、HTML 与链接。桌面和网页应用共享编辑入口。 | 浏览器没有本机目录监听与任意外链检查。 |
| §2、§3 配置与编辑 | 对照 src/config.rs，补齐 TUI 默认编辑模式、两种预览高度及公式 text 别名。test/session.cmake、test_tui_session.c、test_pty.c、test_tui.c 覆盖保存、反向切换及高度。 | 图表和公式预览高度默认值保留 24/24。实机核对配置与终端按键。 |
| §2 快捷键 | 对照参考 README 的 Viewer、Hybrid 和 Tabs。TUI 普通预览支持 gg/G、d/u、V、yy、gt/gT、数字、反引号和 T。src/tui/main.c 处理按词、行删除和临时编辑命令。桌面 desktop-edit、desktop-vim、desktop-tabs 通过。 | 真实 macOS Option/Cmd 上报、浏览器拦截与键盘布局待验。 |
| §3 树、鼠标与搜索 | TUI 支持 H、方括号、/、Ctrl+N/P、Tab、o/f 和冒号行号。test_pty.c 覆盖树导航和鼠标跟随表格链接。desktop-tree、desktop-search、desktop-outline 通过。 | 已核对标签列表点击和树滚动。实机核对鼠标事件上报。 |
| §4 会话与磁盘 | tui-session、tui-repository、catalog-search、desktop-watch、desktop-session 通过。test_tui.c 检查保存失败仍为脏、删除重建冲突、确认前再次变化和后台重载过期。 | 真实多进程写入、浏览器配额不足和文件导入导出待验。 |
| §5 表格与图形 | TUI 表格可横纵平移、放大和编辑单元格。新增 mermaid_mode 的 auto/text/image，沿用 xie 默认 auto。Linux 三种图形协议各 34 种图表通过。desktop-table、desktop-formula、desktop-image、desktop-diagram 通过。 | Merman 使用 auto/canonical/compact。参考版 mermaid-text 的 Sugiyama/Native 不是同一组算法，未引入第二套 Rust 后端。 |
| §6 共享边界 | C11 经 C ABI 调用渲染器，桌面和浏览器共用 SDL 代码。终端协议只适用于 TUI。 | test_tui.c 注入索引取消、交错扫描完成与退出、过期重载。实机资源变化待验。 |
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

1. [x] **逐项核对功能并集。** 对照 9bb3c72 的 README、action.rs、app、config.rs、state.rs、mermaid.rs 和 SPEC §1 至 §6。实现与平台范围见上表。
   - 文件树与正文的滚轮不再接管键盘焦点。PTY 交叉滚动后检查 F1，desktop-tree 检查分数滚动和焦点。树节点及祖先按仓库状态着色，保留 M/+。参考版单击文件复用当前标签，xie 按 §4 保留原标签，Enter/l/右方向键复用干净标签。
   - 对照 app/search.rs 和 file_ops.rs。路径命中切换或新开，不重置已开文件的光标。正文命中定位并展开祖先。会话保存标签、活动项、滚动位置，另存选区和视图。已有测试覆盖重复打开、无效路径和跨进程恢复。
   - 图表文本布局加入设置、配置持久化和缓存匹配。横向流程图验证宽窄窗口和强制布局的实际文本，状态图验证不接受自动布局时的回退。TUI 的布局选项不影响 SDL、WASM 或导出。
2. [ ] **复核平台边界。** 按下方 W、M 组验证 Windows Terminal 与 iTerm2。自动测试没有观察真实键盘、系统输入法候选框和物理显示。
3. [ ] **单独验收 GUI 与 WASM。** 按下方 D、B 组检查原生桌面与浏览器。网页笔记库另存与下载到本机是两个不同操作。
4. [x] **Windows TUI 启动和首次编辑。** 本轮样本达到 SPEC §7.1 对应预算。10 MB 标签切换与相对链接提交 P95 为 0.544/0.467 ms，1 MB Wiki 跳转 4.700 ms。保留终端接收与物理显示的区别，后者仍需实机。
5. [ ] **完成 M8 实机验收。** 按第 2、3 项补实机验证。755087f 通过 Windows Core、TUI、无头 IME 和 Linux TUI 各 10 分钟长测。Windows Core 完成 34,677,377 次编辑与 541,835 次索引重建，句柄 63 → 63。TUI 10,430,880 次编辑、54,336 次索引比较，句柄 79 → 79。无头 IME 1,949,842 轮，句柄 145 → 151。Linux TUI 20,829,648 次编辑，108,512 次索引比较，文件描述符 3 → 3。
   - [x] 755087f 修复 macOS 首次磁盘快照可早于 FSEvents 流启动的竞态。见 SPEC §4 中的目录注册说明和 [Intel 运行日志](https://github.com/Coh1e/xie/actions/runs/50602684164/job/156140964664)。对照组确认启动函数先返回，测试通过信号量控制创建流的时机，验证通知后立即改写。watch-start 和 desktop-watch 各 10 次连续通过，常规套件再各通过 1 次。Apple Silicon 与 [Intel 完整版打包测试](https://github.com/Coh1e/xie/actions/runs/50602705288/job/156141059942) 通过。v0.3.0 旧日志只记录 3.09 秒，不能倒推出具体丢失的事件。
   - [x] 独立修复 desktop-watch 的路径干扰。旧查询 keep 会模糊匹配完整路径，工作目录 k-e-e-p、keep 和 watch-packages 失败，k-e-e-x 通过。改用正文专属查询后四个目录均通过，Windows 与 Linux 在固定的 watch-keep 目录各连续通过 5 次。后续若失败，先按断言阶段和等待行号区分过滤与通知。
   - 755087f 的六平台测试包包含文件监视修复。原 WASM 测试的 [重跑记录](https://github.com/Coh1e/xie/actions/runs/50602705288/job/156143477992) 保留作对照，新的存储检查见上方。
6. [ ] 逐条复核验收证据后再判断目标是否完成。剩余问题和未验证项继续保留在本文件。

## 实机验收清单

原生端可使用 [文件监视测试包](https://github.com/Coh1e/xie/actions/runs/50602705288) 中相应平台的 `app-*`，解开两层压缩，保留字体、DLL 和其他资源。浏览器请使用本轮新构建的 `build/web/xie.html` 或本轮 CI 的 `app-wasm32-unknown-emscripten`。0.0.0 是测试包标识。

每组用一份新的临时目录，勿使用真实笔记。可解压随本轮提供的 xie-acceptance.zip。也可自备 Home.md（中文长行、😀、链接、独立公式、Mermaid 流程图和本地 PNG 引用）、Other.md（含一条 `[[Home]]`）、Import.md 和 sample.png。关闭 Vim。每次记录系统和软件版本、键盘布局、输入法、缩放、步骤编号、预期和实际结果。未配备的硬件记为未验。

### W · Windows Terminal 与微软拼音

- [ ] W1 在 PowerShell 从解压后的程序目录运行 `.\xie-tui.exe C:\临时目录\Home.md`，路径按实际替换。按 F2 到源码模式。连续 10 分钟在行首、中文与 emoji 之间、换行边界和屏幕底部输入拼音。轮流用空格、数字选词和 Esc 取消，在组合中按退格，切换中英文。每次提交只出现一次，取消不改原文，候选位置不持续偏离当前输入点。
- [ ] W2 缩窄再扩大窗口，改变终端字号，跨软换行选中中英文与 emoji。用 Ctrl+C/V 与记事本双向复制多行，再试 Ctrl+X、Ctrl+Z/Y、Ctrl+S。核对无乱码、空行、断字或错位。区分终端接管与应用收到的按键。观察连续打字是否拖帧，实际显示延迟没有仪器就只记体感。
- [ ] W3 修改一字后按 Ctrl+Q、Esc，确认草稿保留。保存退出，在原终端打字、回车、滚轮和鼠标选择。确认光标、回显和正常滚动恢复，重新打开文件核对保存内容。

### M · macOS iTerm2

- [ ] M1 在 iTerm2 本地窗口直接运行 `./xie-tui /实际路径/Home.md`，绕开 tmux 和 screen。用 F2 切换预览，必要时配合 Fn。查看图片、公式和流程图，上下滚出屏幕后返回，再缩放窗口。检查无残影、覆盖正文或转义乱码。分别加 `--graphics=iterm` 和 `--graphics=text` 重开，比较自动识别、强制图形和文字降级。
- [ ] M2 返回源码，用系统拼音提交和取消，试 Option+方向键、Shift 选区、F8 跟随链接和 F11/F12 历史跳转。核对 Ctrl+C/V 页内复制和 Cmd+V 外部粘贴。OSC 52 被拦截时记录终端设置。退出后检查光标与回显。

### D · 原生桌面窗口

- [ ] D1 优先在 Intel Mac 用 `./xie-desktop /实际路径/Home.md` 启动。文件刚显示就用另一编辑器保存一次唯一标记，另试临时文件原子替换。不要按 F5。干净标签应自动出现新内容。重新打开窗口重复，记录漏刷次数和耗时。Ctrl+E 显示树，外部新建和删除同目录笔记应自动反映。隐藏树，在 Home.md 按 Ctrl+B，外部增删含 `[[Home]]` 的新文件，入链应随之增减。
- [ ] D2 在 Home.md 写入“本地草稿”且不保存，外部写入不同文字并保存。应出现 `!` 或 `Disk changed` 且草稿未丢。按 Ctrl+S 再 Esc 取消，用 Ctrl+Shift+S 另存为全新路径，分别打开原件与副本，确认外部版本和本地草稿各自保留。另在副本上试外部删除。
- [ ] D3 在 Windows 100%、150%、200% 缩放和可用的 Mac Retina、Linux 图形会话测试。拖动窗口跨不同缩放的显示器，点击行首尾、跨行拖选，在正文和 Ctrl+F 搜索框内输入中文。检查点击位置、选区、候选框与光标一致。Ctrl+1/2/3 切换混合、源码与预览，双击图片并缩放，返回后检查图表、公式和阅读位置。

### B · 浏览器

- [ ] B1 用独立测试配置，在固定 localhost 或 HTTPS 地址用 Edge、Chrome 打开 xie.html。点击正文后用系统输入法组合、取消、选词和退格，试 Ctrl+S、Ctrl+F、Ctrl+P、Ctrl+1/2/3 和系统复制粘贴。记录浏览器拦截了哪些组合键，检查无重复字、误触命令或丢字。另测状态栏“复制”“粘贴”的页内副本。
- [ ] B2 拖入 Import.md，修改正文并在编辑模式拖入 sample.png，Ctrl+S 保存，等待 `Saved in browser`，停一秒再刷新、关闭重开。核对文字、图片和标签恢复，本机原文件未被改写。Ctrl+Shift+S 另存为新的 .md 名称，检查库内两份笔记。
- [ ] B3 仅用测试笔记。在支持 Web Locks 的同源双页打开同一已保存版本，A 改写并保存，再让旧页 B 改写并保存。B 应提示 `Workspace changed` 并保留草稿。先复制草稿再刷新，核对 A 未被覆盖。另用临时配置禁止该站点存储并重开，确认提示 `Browser storage unavailable` 且禁用保存。恢复权限重开，核对原笔记。若浏览器未实际阻止 IndexedDB 则记为未验，不清除真实站点数据。
- [ ] B4 打开已保存的中文名笔记，修改末行但不要保存，选中其中一个字。点击右下角“下载”，用外部文本编辑器打开文件，核对名称和全文，末行应包含修改，图片保留原引用。确认网页的星号和选区仍在，Ctrl+Z 可撤销。再用未命名草稿试 Ctrl+Shift+M，默认名为 Untitled.md。若快捷键被拦截，改点按钮并记录环境。

## 常用入口

按 [AGENTS.md](AGENTS.md) 刷新 Windows PATH，并按 README 选择生成器。已有 build 沿用原生成器。不要把本机旧的手动库路径当成新环境的默认配置。

- 本地门禁用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1`，应用集成另跑 `ctest --test-dir build --output-on-failure`。
- 原生完整版用 `cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，再运行 `cmake --build build`。终端图表检查用 `cmake --build build --target tui-chart-gallery`。
- 浏览器用 `emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，构建后运行 CTest 及 `browser-ime-check`、`browser-store-check`、`browser-download-check`。需 SDK emrun 和完整版 Chrome 或 Chromium。
