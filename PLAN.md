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

本轮使用 [898ca7f](https://github.com/Coh1e/xie/commit/898ca7f60f8280583c3a75cb5a3013c79bb272cc) 的[六平台测试包](https://github.com/Coh1e/xie/actions/runs/50611602640)。文件名中的 `0.0.0` 是测试标识。旧版 v0.3.0 缺少后续修复和浏览器下载功能。

| 平台 | GitHub Actions | 本机已核验 SHA-256 | 验收项 |
| --- | --- | --- | --- |
| Windows x64 | [下载](https://github.com/Coh1e/xie/actions/runs/50611602640/artifacts/17359679042) | [windows-x64.zip](build/audit-packages/app-x86_64-pc-windows-gnu/xie-0.0.0-windows-x64.zip) | W1–W3、D1–D3 |
| macOS Intel | [下载](https://github.com/Coh1e/xie/actions/runs/50611602640/artifacts/17359978578) | [macos-x64.tar.gz](build/audit-packages/app-x86_64-apple-darwin/xie-0.0.0-macos-x64.tar.gz) | M1–M2、D1–D3 |
| macOS Apple Silicon | [下载](https://github.com/Coh1e/xie/actions/runs/50611602640/artifacts/17359858820) | [macos-arm64.tar.gz](build/audit-packages/app-aarch64-apple-darwin/xie-0.0.0-macos-arm64.tar.gz) | M1–M2、D1–D3 |
| Linux x64 | [下载](https://github.com/Coh1e/xie/actions/runs/50611602640/artifacts/17359834583) | [linux-x64.tar.gz](build/audit-packages/app-x86_64-unknown-linux-gnu/xie-0.0.0-linux-x64.tar.gz) | D1–D3 |
| Linux ARM64 | [下载](https://github.com/Coh1e/xie/actions/runs/50611602640/artifacts/17360631009) | [linux-arm64.tar.gz](build/audit-packages/app-aarch64-unknown-linux-gnu/xie-0.0.0-linux-arm64.tar.gz) | D1–D3 |
| 浏览器 WASM | [下载](https://github.com/Coh1e/xie/actions/runs/50611602640/artifacts/17360840422) | [web.zip](build/audit-packages/app-wasm32-unknown-emscripten/xie-0.0.0-web.zip) | B1–B4 |

GitHub 下载需登录，先解开外层 ZIP，再解开其中的应用包。本机链接直接指向内层包，仅在保留本次 build 目录的工作区可用。保留字体、DLL、许可证和资源的相对位置。

**准备样例**　每组重新解压一份[本机验收样例](build/xie-acceptance.zip)，勿用真实笔记。以下路径均替换为实际样例路径。关闭 Vim 模式，终端可用 F7 切换。

- `Home.md` 含中英文长行、`A😀B`、指向 Other.md 的链接、独立公式、Mermaid 流程图和本地图片。
- `Other.md` 含 `[[Home]]`。浏览器导入用 `Import.md` 和 `sample.png`。

**记录方式**　每个环境单独记录结果。通过后勾选，失败或未验时保留空框并在末尾记录原因。共用项目按平台分别记录，不能用一台设备的结果替代其他设备。

### W · Windows Terminal 与微软拼音

在 Windows Terminal 的 PowerShell 中进入程序目录，运行 `.\xie-tui.exe C:\xie-test\Home.md`。F2 循环切换混合、源码和只读预览，以底栏模式为准。

- [ ] **W1　微软拼音连续输入 10 分钟**

  1. 按 F2 到 Source，启用微软拼音。在行首、行尾、汉字之间和 😀 前后输入中文。
  2. 缩窄窗口，在软换行处和屏幕底部继续输入。交替用空格和数字键选词。
  3. 拼音未提交时按退格修改，再按 Esc 取消。反复切换中英文。

  **预期**　选词只提交一次，退格和取消不误改正文，Emoji 完整。候选框不持续偏离输入点，连续输入无明显卡顿、重复或丢字。

- [ ] **W2　软换行、选区与系统剪贴板**

  1. 缩窄再放大窗口，调整终端字号。正向、反向拖选跨软换行的中文、英文和 Emoji。
  2. Ctrl+C 后粘贴到记事本。再从记事本复制下列四行，用 Ctrl+V 粘回 xie。

     ```text
     第一行中文 ABC
     第二行 😀 测试

     第四行结束
     ```

  3. 选中粘贴内容，依次按 Ctrl+X、Ctrl+Z、Ctrl+Y，再撤销一次恢复文字。快速打字后 Ctrl+S 保存，用记事本重新打开核对。

  **预期**　选区与文字对应，软换行不写入文件，真实空行保留。复制、剪切、撤销、重做无乱码或断字。记录终端接管的按键和打字体感，没有仪器时不填显示延迟数值。

- [ ] **W3　退出确认与终端恢复**

  1. 修改一字，不保存。按 Ctrl+Q，出现未保存提示后按 Esc。
  2. 核对草稿，按 Ctrl+S 保存，再按 Ctrl+Q 退出。
  3. 在原 PowerShell 输入命令并回车，滚动鼠标、拖选文字，再重新打开 Home.md。

  **预期**　取消退出保留草稿。退出后光标、回显、滚动和选择恢复正常。重开后保存的修改仍在。

### M · macOS iTerm2

在 iTerm2 本地窗口进入程序目录，绕开 tmux 和 screen。功能键被系统接管时配合 Fn。

- [ ] **M1　图片、公式、Mermaid 与文字降级**

  1. 依次运行下列命令，每轮按 F2 到 Preview，查看公式、流程图和图片。
  2. 让图形完全滚出屏幕后滚回，改变窗口宽高和字号。每轮按 Ctrl+Q 退出后再启动下一轮。

     ```sh
     ./xie-tui /实际路径/Home.md
     ./xie-tui --graphics=iterm /实际路径/Home.md
     ./xie-tui --graphics=text /实际路径/Home.md
     ```

  **预期**　自动模式识别 iTerm2，强制图形模式显示图片、公式和流程图。文字模式显示字符图、Unicode 公式或相应降级内容。滚动和缩放后没有残影、文字遮挡或裸露的转义序列。

- [ ] **M2　输入法、快捷键与链接导航**

  1. 以默认参数打开 Home.md，切到 Source。用系统拼音选词、退格和取消，测试 Option+左右按词移动以及配合 Shift 扩展选区。
  2. 光标放在“进入第二页”链接上按 F8，再按 F11、F12。
  3. 测试 Ctrl+C/V 页内复制粘贴和 Cmd+V 外部粘贴。保存样例并退出，检查终端输入。

  **预期**　输入及选区正确，F8 打开 Other.md，F11 返回 Home.md 原位置，F12 再前进。粘贴内容完整，退出后光标和回显正常。若 Option、功能键或 OSC 52 被拦截，记录 iTerm2 设置。

### D · Windows、macOS 与 Linux 原生桌面

在程序目录运行 Windows 的 `.\xie-desktop.exe C:\xie-test\Home.md` 或 macOS、Linux 的 `./xie-desktop /实际路径/Home.md`。优先在 Intel Mac 验 D1，在 Windows 多档缩放下验 D3。

- [ ] **D1　启动时文件监视、目录与入链刷新**

  1. 在另一编辑器打开 Home.md。启动 xie，正文刚出现时立即在另一编辑器追加唯一标记（如“外部修改001”）并保存。保持 xie 标签干净，全程不按 F5。关闭 xie，换编号重复，建议共 10 轮。
  2. 保持 xie 打开，用同目录临时文件原子替换 Home.md。macOS、Linux 可在样例目录执行以下命令。Windows 可用支持原子保存的编辑器。

     ```sh
     cp Home.md Home.tmp
     printf '\n原子替换测试\n' >> Home.tmp
     mv -f Home.tmp Home.md
     ```

  3. 按 Ctrl+E 显示文件树，从外部新建 New.md，等它出现后再删除。
  4. 隐藏文件树，回到 Home.md，按 Ctrl+B 查看入链。外部新建 Reference.md，写入 `这里引用了 [[Home]]。` 并保存，等列表更新后删除该文件。

  **预期**　每轮自动出现对应标记，原子替换也能刷新，不重复开标签。树中 New.md 随新建和删除出现、消失。树隐藏时入链新增 Reference.md，删除后恢复原列表。记录漏刷次数、总轮数和大致刷新耗时。

- [ ] **D2　保存冲突、另存与外部删除**

  1. 在 xie 的 Home.md 末尾输入“本地草稿”，不保存。在另一编辑器从磁盘打开同一文件，追加“外部修改”并保存。
  2. 回到 xie 检查提示，按 Ctrl+S，再按 Esc 取消冲突处理。
  3. 按 Ctrl+Shift+S，输入同目录下尚不存在的 Home-copy.md 路径，回车。用外部编辑器分别核对原件和副本。
  4. 保持副本在 xie 中打开，从文件管理器删除该副本。

  **预期**　出现 `!` 或 `Disk changed`，取消后草稿完整。原件保留外部修改，副本保留本地草稿。删除副本后仍能看到内存正文和磁盘异常提示。

- [ ] **D3　高 DPI、鼠标定位、输入法和图形查看**

  1. Windows 分别用 100%、150%、200% 缩放，Mac 用 Retina，Linux 用实际图形会话。有多屏时拖动窗口跨越不同缩放的显示器。
  2. 点击中文行首、行尾和 Emoji 两侧，跨行拖选。在正文和 Ctrl+F 搜索框内分别用拼音输入中文，Esc 退出搜索。
  3. 按 Ctrl+1、Ctrl+2、Ctrl+3 依次切换混合、源码、只读预览。
  4. 在预览中双击图片，滚轮缩放并拖动。按 0 适应窗口、1 显示原始大小，Esc 返回，检查流程图、公式和阅读位置。

  **预期**　点击、插入点和选区一致，候选框跟随当前输入位置。换屏后无明显错位，切换模式不丢修改，图片可缩放和平移，返回后图表、公式及阅读位置正常。

### B · 浏览器 WASM

解开 Web 包，在含 xie.html 的目录启动本地服务。装有 Python 时可运行 `python -m http.server 8080 --bind 127.0.0.1`，然后访问 [本机测试页](http://127.0.0.1:8080/xie.html)。也可使用固定 HTTPS 地址。

用 Edge、Chrome 的独立测试配置分别验收。每轮保持协议、主机名、端口和浏览器配置不变。不要直接双击 HTML，也不要清除真实笔记的站点数据。

- [ ] **B1　输入法、快捷键和剪贴板**

  1. 点击正文，连续输入中文，轮流选词、退格、取消，反复切换中英文。
  2. 测试 Ctrl+S 保存、Ctrl+F 文内查找、Ctrl+P 快速打开和 Ctrl+1/2/3 切换视图。未命名草稿保存时输入测试文件名。
  3. 用 Ctrl+C/V 与记事本双向交换中文、Emoji 和多行文字。再用状态栏“复制”“粘贴”测试页内副本。

  **预期**　无重复字、丢字或组合期间误触命令。应用收到的按键执行相应操作。页内复制粘贴正常，权限允许时跨应用内容完整。单独记录浏览器拦截的快捷键和权限提示。

- [ ] **B2　导入、IndexedDB 持久化与库内另存**

  1. 拖入 Import.md，追加“浏览器持久化测试001”。在编辑模式拖入 sample.png。
  2. 按 Ctrl+S，等到 `Saved in browser` 后再等一秒。刷新并检查，再关闭标签页，从相同地址重新打开。
  3. 按 Ctrl+Shift+S 另存为 Import-copy.md。用快速打开核对两份笔记，再用外部编辑器查看本机原件。

  **预期**　刷新和重开后正文、图片及标签恢复。库内两份笔记均可打开，本机 Import.md 没有被改写。

- [ ] **B3　同源双页冲突与存储异常**

  1. 在支持 Web Locks 的浏览器中用页面 A 保存测试笔记，再用同一配置和地址打开页面 B，确认两页显示同一保存版本。
  2. A 追加“来自页面A”并保存。不要刷新 B，在 B 追加“来自页面B”并保存。
  3. 检查 B 的提示和内容，先将 B 的草稿复制到外部，再刷新核对已保存版本。

  **预期**　B 提示 `Workspace changed` 并保留草稿，刷新后看到 A 的保存结果，旧页没有覆盖新版。

  4. 另用临时浏览器配置保存一份测试笔记，禁止该站点存储后重开，尝试编辑和保存。恢复权限后再次打开。

  **预期**　IndexedDB 不可用时显示 `Browser storage unavailable`，保存被禁用。恢复权限后能重新读取原笔记。若浏览器没有实际阻止 IndexedDB，此部分记为未验。

- [ ] **B4　下载 Markdown 到本机**

  1. 新建并保存 `中文笔记.md`，内容如下。

     ```markdown
     # 中文下载测试

     第一行 😀
     第二行 Markdown

     ![测试图片](sample.png)
     ```

  2. 追加“这行尚未保存”，不要按 Ctrl+S。选中其中一个字，点击右下角“下载”。
  3. 在外部文本编辑器核对下载文件。回网页检查星号和选区，再按 Ctrl+Z。
  4. 新建未命名草稿，输入文字，按 Ctrl+Shift+M。若被浏览器拦截，改用按钮并记录。

  **预期**　下载文件沿用中文笔记名，包含完整正文和未保存末行，中文与 Emoji 完整，图片保留原引用。下载不清除星号、不改变选区，撤销仍有效。未命名草稿默认下载为 `Untitled.md`。

### 实机结果记录

每个平台或浏览器复制一份下表，填写适用编号。D1 记录漏刷次数，D3 分列缩放档位，B3 分别记录双页冲突和存储禁用结果。

| 环境 | 编号 | 通过 / 失败 / 未验 | 实际现象、复现步骤或未验原因 |
| --- | --- | --- | --- |
| 系统及版本、架构、终端或浏览器版本、键盘布局、输入法、缩放 | | | |

## 常用入口

按 [AGENTS.md](AGENTS.md) 刷新 Windows PATH，并按 README 选择生成器。已有 build 沿用原生成器。不要把本机旧的手动库路径当成新环境的默认配置。

- 本地门禁用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1`，应用集成另跑 `ctest --test-dir build --output-on-failure`。
- 原生完整版用 `cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，再运行 `cmake --build build`。终端图表检查用 `cmake --build build --target tui-chart-gallery`。
- 浏览器用 `emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，构建后运行 CTest 及 `browser-ime-check`、`browser-store-check`、`browser-download-check`。需 SDK emrun 和完整版 Chrome 或 Chromium。
