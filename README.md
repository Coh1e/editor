# xie

[项目文档](docs/README.md)

xie 是一款面向中文写作的 Windows 原生 Markdown 编辑器。文档保存在本地，使用 UTF-8 Markdown 源码。

当前可构建原有 Win32 图形版、独立的 `xie-reader` 命令行工具、`xie-tui` 终端编辑器和可选的 SDL3 编辑器。

## 下载与打开

在 [GitHub Releases](https://github.com/Coh1e/xie/releases) 中选择应用版本。文件名带 `xie-render` 的包供开发者链接渲染库使用。应用包不需要安装 Rust、CMake 或编译器。

| 包名后缀 | 如何运行 |
| --- | --- |
| `windows-x64.zip` | 解压整个目录，保留同目录下的 DLL 和字体，双击 `xie-desktop.exe`。终端中可运行 `.\xie-tui.exe README.md`。 |
| `linux-x64.tar.gz`、`linux-arm64.tar.gz` | 在 Ubuntu 24.04 对应架构上用 `tar -xzf 文件名` 解压，进入目录运行 `./xie-desktop README.md` 或 `./xie-tui README.md`。桌面版需图形会话，中文建议安装 fonts-noto-cjk。 |
| `macos-arm64.tar.gz`、`macos-x64.tar.gz` | Apple Silicon 选 arm64，Intel 选 x64。解压后在终端进入目录，运行 `./xie-desktop README.md` 或 `./xie-tui README.md`。程序未经 Apple 公证。 |
| `web.zip` | 解压后用新版 Chrome 或 Edge 打开 `xie.html`。持久使用建议通过固定的 HTTPS 地址或 localhost 提供此文件。 |

保留字体、许可证和可执行文件的相对位置。桌面版可按 Ctrl+N 新建、Ctrl+S 保存。终端首次使用先按 Shift+F1 查看按键，Ctrl+Q 退出。命令行阅读器用 `./xie-reader --help`，Windows 用 `.\xie-reader.exe --help`。网页笔记保存在浏览器中，清理站点数据可能导致丢失，请另存重要文稿。各端仍在实验阶段。

## 文字高亮与静态 HTML

在 TUI、SDL3 和 WASM 预览中，用 `==重点==` 标记高亮。高亮内可以放粗体、行内代码和链接。
两个标记须在同一行，紧贴内容。`a == b`、反引号内的示例和未闭合标记保持原样。
`xie-reader --export-html` 会把高亮输出为 `<mark>`。

TUI 和 SDL3 编辑器（含 WASM）支持同一行内成对的 `b`、`strong`、`i`、`em`、
`s`、`del`、`strike`、`u`、`ins`、`code`、`kbd` 和 `mark`。例如
`<kbd>Ctrl+C</kbd>` 显示按键，`H<sub>2</sub>O` 和 `x<sup>2</sup>` 显示为 H₂O 和 x²。
上下标目前转换数字、加减号、等号和括号，其他字符保留原字形。
`<br>` 可在正文和 Markdown 表格单元格内换行，编辑时仍是一行源码。
Markdown 表格支持 `|-:|:-:|` 这样的短分隔行，示例中第一列右对齐，第二列居中。

单独一行的 `<img src="images/example.png" alt="示例">` 沿用本地图片预览。
属性值须用单引号或双引号，仅支持 `src`、`alt` 和 `title`。不执行脚本，不加载 iframe。
反引号和围栏代码内的标签保持原样。

TUI 和 SDL 支持独立的 `<table>…</table>`，可以压成一行或分行书写。用 `tr` 分行，
用 `th` 或 `td` 分列，首行作为表头。表头单元格可用 `align="right"` 或 `align="center"`
设置整列对齐。单元格支持行内样式、链接和 `<br>`。预览时按 Enter 可打开全屏表格，
混合模式移入表格会显示整块源码。列数不齐、合并单元格和嵌套表格暂不排版。

TUI 和 SDL 预览支持嵌套的 `<details>` 和 `<details open>`。将 `<summary>标题</summary>`
写在开始标签后或紧接的下一行，`</details>` 单独占一行。点击标题或移到标题按 Enter
即可展开或折叠。跳到正文时会自动展开。状态只保存在当前标签页，修改或重新加载文档后重置。
源码和混合编辑模式始终显示区块内容。

## SDL3 编辑器（实验版）

Windows 下使用 CMake 3.24 以上版本、MinGW GCC 和 mingw32-make。首次配置会下载并校验
SDL3、SDL_ttf、FreeType、libuv、libgit2、stb_image、Tree-sitter 和语法包源码，许可证随构建放在 `build/licenses`。

```powershell
cmake --preset default -DXIE_DESKTOP=ON
cmake --build build --target xie-desktop
.\build\xie-desktop.exe --root . docs/design/README.md README.md
```

Linux 使用 CMake 3.24 以上版本、C 编译器、构建工具和 SDL3 对应的窗口系统开发包。
Linux x64 和 ARM64 均已验证含图表与公式的完整版。ARM64 使用 QEMU 用户态模拟。
交叉测试时在 CMake 工具链中设置 `CMAKE_CROSSCOMPILING_EMULATOR`，例如 `qemu-aarch64;-L;/path/to/sysroot`。
目标运行库和 X11 依赖须在模拟器的搜索路径内。

在 Ubuntu 26.04 的 WSLg 环境用 GCC、Make 和 X11 构建基础版，运行命令如下。

```sh
cmake -S . -B build -DXIE_DESKTOP=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build --target xie-desktop -j
./build/xie-desktop --root . docs/design/README.md README.md
```

Linux 上还可使用 Wayland。Ubuntu 构建前需准备 `libwayland-dev`、`libwayland-bin`、
`libegl-dev`、`libxkbcommon-dev` 和 pkg-config，确认 SDL 配置输出为 `SDL_WAYLAND (Wanted: ON): ON`。
在有 Wayland 会话的环境，可用以下命令让桌面测试通过 Wayland 创建隐藏窗口。

```sh
cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_TEST_VIDEO_DRIVER=wayland
cmake --build build --target xie-desktop -j
ctest --test-dir build -R '^desktop-' --output-on-failure
```

测试使用软件渲染。该选项保存在 CMake 缓存里，改为 `x11` 可测试 X11，改回 `dummy`
即可恢复默认无头测试。正常启动应用时仍由 SDL 选择驱动。

默认混合编辑（Ctrl+1），Ctrl+2 切换到源码，Ctrl+3 进入只读预览。光标所在段落或列表项
显示 Markdown 源码，选区跨越的编辑范围随之展开。混合视图中可点击已排版的任务方框
切换完成状态，Ctrl+Z 撤销。预览仍可搜索隐藏的链接目标和复制源码。
选中文本后按 Tab 整行缩进四个空格，Shift+Tab 减少缩进。一次撤销可还原整组选中行。
没有选区时 Tab 在光标处插入四个空格，Shift+Tab 减少当前行缩进。
图片或图表加载后，编辑器尽量让光标保持在原来的屏幕行。滚动到光标不可见时，保留顶部阅读位置。
支持基础标题、引用、强调、删除线、列表、链接别名、围栏代码和 Markdown 管道表格。
TUI 和 SDL 预览中，连续无序列表的子项按缩进显示为实心圆、空心圆或方块。
嵌套任务也会缩进，混合模式可以直接单击方框勾选，Ctrl+Z 撤销。
有序列表保留原序号，例如 `001.` 或 `12)`。续行和正文对齐，窗口过窄时自动取消悬挂缩进。
混合模式也支持单击 `12) [ ] 任务` 中的方框，保存时保留原序号与缩进。
围栏代码可标注 C、Python、JavaScript（含 JSX）、Rust、Go、JSON、Bash、YAML 或 TOML。
混合、源码和预览模式均可高亮。未知语言及超过 1 MiB 的代码块显示普通代码文本。
开头用独立两行 `---` 或 `+++` 包围的 YAML 或 TOML 会单独着色，内部的标题和列表标记按数据处理。

F1 打开快捷键帮助，只读预览中也可以按 `?`。输入键名、英文功能名或中文关键词筛选，
例如 `Ctrl+Shift+F`、`outline`、`表格`。Backspace 删除末尾字符，Ctrl+U 清空筛选。
用上下键、PageUp/PageDown 或滚轮浏览，Home/End 跳到首尾。空查询时 J/K 也可滚动，
要以这些字母开头搜索，可先按 `/` 或单击筛选栏。Esc、F1、`?` 或点击框外关闭。

F8 打开设置，只读预览也可按 `c`。Tab 或点击标题在主题和显示设置之间切换。
显示设置中用上下键选择行号、文件树可见性、左右位置、搜索预览长度、网络图片、树宽或正文宽度。
左右键或点击宽度值两侧的箭头调整，空格增大宽度或切换开关。树宽每次调整 24 像素，窗口窄时最多占一半。
正文默认按 88 个数字字符的宽度居中，向左调到 24 后再按一次切换到 Auto，使用可用宽度。
Math 选项用左右键切换。Auto 默认用 RaTeX 绘制行内和块公式，Image 只绘制双美元符号包围的独立公式，
Unicode 用文字排版，无法转换时保留源码。图片模式需要链接 RaTeX，Unicode 模式无需图形库。
桌面、网页和支持图形的终端在 Auto 或 Image 模式下，也会将 `math`、`tex`、`latex` 围栏内的
裸表达式绘制为块公式。直接写 `\frac{1}{2}` 即可。以美元符号开头的示例、未闭合围栏和
Unicode 模式下的数学围栏保留代码显示。支持文档内的 `\newcommand`。
Auto 也会在表格和全屏表格中绘制完整的行内公式，沿用原文字的宽度。公式被软换行分开或
被紧凑模式截断时，预览保留文字，按 Enter 可在全屏表格查看。行内代码中的美元符号不触发公式。
Enter 应用，Esc 取消。启用项目会话时，两项宽度和公式模式随项目保存。
Enter 应用，Esc 取消。原生目录会话和浏览器会话都会恢复这些显示选项。
主题页用方向键、J/K 或滚轮预览，Enter 或点击主题应用，
Esc 或点击菜单外取消。除原来的 xie 浅色外，还提供 Default、Dracula、Solarized Dark、
Solarized Light、Nord、Gruvbox Dark、Gruvbox Light、GitHub Light 和 Gaia Aether。
桌面端在用户偏好目录的 `theme.txt` 保存选择，环境变量 `XIE_THEME` 可指定启动主题。
浏览器端通过 IndexedDB 保存主题。

单独一行的 `![说明](images/a.png)` 或 `![[截图.png]]` 可预览相对于文档的 PNG、JPEG 和 BMP。
Markdown 图片地址支持字符引用和百分号编码。例如 `![图](中%20A&amp;B.png)` 指向
`中 A&B.png`。Wiki 图片名按字面读取。网络地址中的百分号编码会保留。
混合编辑中把光标移出所在段落查看图片。图片按比例缩小，单个文件最多 32 MiB，
单边最多 8192 像素，面积最多 16777216 像素。

网络图片默认按需加载。在只读预览中移到单独一行的 `![说明](https://example.org/a.png)`
或 `<img src="https://example.org/a.png">`，按 Enter 下载，失败后可再按 Enter 重试。
F8 → Tab → Remote images 选择 Auto 后按 Enter 应用，当前运行期间自动加载文档中的网络图片。
这会向图片服务器发送请求，仅建议在信任文档来源时打开。原生端也可以用环境变量
`XIE_REMOTE_IMAGES=auto` 启动。该选项不写入项目或会话。
原生端使用系统 curl，浏览器受跨域和混合内容限制。单图下载按 8 MiB 限制，
请求超时为 10 秒。解码支持 PNG、JPEG、BMP。

只读预览中，双击图片或移到图片按 Enter 可在窗口内查看。滚轮或 `+` / `-` 缩放，
拖动或方向键平移，`1` 按原始像素显示，`0` 适应窗口，Esc 返回。图表也能这样查看。
原生版在独立图片行上按 Ctrl+Enter 或 Ctrl+单击可用默认应用打开本地原图或在浏览器打开网络地址。
浏览器版对已加载的本地图片使用内置查看器，网络地址交给浏览器，可能受弹窗设置限制。

表格按列对齐，长单元格自动换行。混合编辑中点击单元格展开整张表的源码。
关闭 Vim 后，在 Markdown 表格内按 F9 或 Ctrl+R 打开单元格编辑器。浏览器里优先用 F9，避免刷新页面。
底栏显示行列号，表头算第一行。输入替换选中的源码，文字竖线用 `\|`，换行用 `<br>`。
Tab 和 Shift+Tab 切换前后单元格，上下键切换行。切换后预览更新，高亮当前单元格。
各行列数一致时，可用 Ctrl+N / Ctrl+D 在下方插行或删除当前数据行，
Ctrl+G / Ctrl+K 向右插列或删除当前列，Ctrl+L 循环切换列对齐。
Enter 提交整张表，回到正文后一次 Ctrl+Z 即可撤销。Esc 放弃草稿。

普通预览中，光标在 Markdown 表格内时按 `i` 直接进入单元格编辑，`I` 仍进入源码模式。
提交或取消草稿后回到混合编辑。按 Esc 输入 `:q!` 可撤回这次临时编辑并返回预览。

只读预览中按 Enter 可独立查看第一张可见表格。宽表会在状态栏提示。
表头通常固定。窗口过矮时，表头随正文滚动，放大窗口后恢复固定。
在 F8 → Tab → Tables 里选择 Wrap（默认换行）或 Compact（仅预览时截短长单元格，保留 `<br>`）。
省略号会提示隐藏的选区或搜索匹配，进入全屏后显示完整内容。表格模式随项目会话保存。
左右键横移，按住 Shift 加速。Shift+滚轮跳列。Wrap 下 h/l 跳列，H/L 横移半页。
Compact 下 h/l 横移一个数字字符的宽度，H/L 横移十个。
上下键、j/k 或滚轮滚动行，d/u 滚动半页，0 和 $ 到达左右边界，
gg 回到左上角，Shift+G 到达底部。按 Esc、q、Enter 或单击表格外部返回正文。

可省略文件名，也可一次传入多个路径，包括尚未创建的文件。最后一个文件成为当前标签。
Ctrl+Tab 和 Ctrl+Shift+Tab 切换标签，常规模式用 Ctrl+W 关闭当前标签，Alt+左/右沿访问历史跳转。
多个标签时，单击顶部标签切换，在标签栏滚动可循环切换。窗口放不下全部标签时，活动标签保持可见，
长文件名用省略号截断。单击 × 关闭对应标签。关闭无修改且无冲突的后台标签时保留当前选区。
关闭最后一个文档后，桌面端退出，网页端留在空白文档。要退出网页端，请关闭浏览器标签页。
有修改或冲突时，应用内会显示目标文件名。用方向键或 Tab 选择保存、丢弃或取消，Enter 确认，Esc 取消，也可直接点击。网页端等待保存成功才关闭标签，期间切换标签或继续修改会保留草稿。
同一文档内通过大纲、行号、标题链接、脚注或项目搜索结果跳转，也可以后退和前进。
跳转会记住选区和滚动位置。后退再选新目标会清掉原来的前进记录。
Ctrl+Shift+P 只列出已打开的标签。输入路径中的字符筛选，例如输入“周划”可找到“周计划.md”。
筛选保留原标签顺序和编号。上下键或滚轮选择，Enter 或单击切换，Ctrl+W 关闭选中项。
Backspace 删除末尾字符，Ctrl+U 清空，Esc 取消。未命中时 Enter 和 Ctrl+W 都不操作正文。
普通预览按 T 打开列表后，j/k 移动，x 关闭选中项，再按 T 取消。输入其他文字直接筛选，
要搜索以命令字母开头的路径，先按 / 或单击筛选栏。进入筛选后用 Ctrl+W 关闭选中项。
普通预览用 gt/gT 前后切换，1–9 按编号切换，0 跳到末尾，
反引号返回上一个活动标签，x 关闭当前标签。
切换时保留未保存的修改、选区、滚动位置、视图模式和撤销历史。

直接传入目录（例如 `.\build\xie-desktop.exe .`）、拖入目录或用 Ctrl+O 输入目录路径，
可以打开 Markdown 文件树。Ctrl+E 显示或隐藏文件树，F6 在树与正文间切换焦点，F5 重新扫描。
文件树获得焦点后，用上下键、j/k 或滚轮选择，左右键或 h/l 折叠与展开目录。
对文件按 Enter、右方向键或 l 复用当前标签的位置和视图，按 t 或单击另开标签。
目标已打开时直接切换。仅有一个未编辑的空白标签时会优先使用它。
存在未保存内容、外部冲突、可恢复的不同草稿或待完成的浏览器保存时，保留原标签。
gg 和 Shift+G 到达首尾，r 切换树的位置。文件树或普通预览中按左右方括号调整宽度。
Tab 或 Esc 返回正文。树中按 `c` 打开设置，再按 `c` 取消。按 `q` 走正常退出流程，
未保存的文档会先要求确认。浏览器版会提示先保存再关闭网页。
切换目录保留已打开的标签。原生 SDL 版通过静态链接的 libgit2 读取本地 Git 状态，无需安装 Git。
绿色表示新增或未跟踪的笔记，黄褐色表示修改，父目录沿用子项的颜色，修改优先。F5 可刷新。
目录扫描跳过 `.git`，保留 `.planning` 等普通隐藏目录。仓库内的文件树、全局搜索和补全遵循
Git 忽略规则。显式打开被忽略的目录时仍可浏览其中的笔记。仓库不可用时按普通目录扫描。
浏览器版不读取宿主机 Git 状态。

跨目录打开 `[[笔记名]]` 时，查找范围包括当前项目内尚未保存到磁盘的标签。
同名笔记会列出路径供选择。原生 SDL 构建可运行 `cmake --build build --target desktop-wiki-bench`，
在临时 Git 仓库中对比一万篇笔记的完整目录扫描和单个 Wiki 名称查找耗时。

原生 SDL 版会监听已打开的文件和可见的文件树。外部修改会自动刷新没有本地改动的标签，
保留滚动位置，重载后撤销历史从新内容开始。文件被删除、无法读取或本地有未保存的修改时，
编辑器保留内存里的正文，用 `!` 和 `Disk changed` 提示。可另存副本，或在保存时处理冲突。
打开入链、双向列表或局部关联图时，即使文件树隐藏，原生 SDL 版也会监听当前笔记根。
外部修改会在后台刷新关联结果，保留筛选词，并尽量保持选中同一条引用或图节点。
有未保存修改的笔记仍按草稿计算引用。浏览器版不监听宿主机文件系统。

以目录启动或只传 `--root 目录` 时，编辑器会恢复该项目的 Markdown 标签、活动文档、
光标与选区、滚动位置、视图模式、行号、文件树宽度、位置与可见性，以及搜索预览方式。
直接指定文件启动时只打开指定文件，不读写原有项目会话。退出或切换目录时，会话状态写入
SDL 用户配置目录下的 `xie/desktop`，不会在笔记库中创建配置文件。
会话不保存正文或撤销历史，未保存的修改仍需在退出时处理。重新打开时跳过已移走的文件。

Ctrl+P 先列出打开的文档，再加入后台扫描到的笔记。输入文件名片段，上下键选择，
Enter 打开，Esc 取消。可用 `--root 目录` 指定笔记根。省略时从当前文件向上查找最近的
`.obsidian` 或 `.xie` 目录所在的文件夹，找不到就使用文件所在目录，无路径时使用工作目录。

预览中，`> [!WARNING] 注意` 会突出显示 WARNING，类型名可用英文字母和连字符。
脚注 `[^注]` 显示为 `[注]`。在脚注上使用链接跳转键可到达本文首个 `[^注]: 说明`，
在定义标记上再次跳转会回到首个引用。标签区分大小写，支持中文。终端版也支持这两项操作。

终端版和 SDL 版打开 `[说明](guide.md?view=raw#安装)` 时会忽略查询参数，跳到 guide.md 的安装标题。
Wiki 名称中的问号仍属于文件名。

只读预览中可直接单击 `[跳转](#目标)` 或 `[[#目标|跳转]]` 前往本文标题，
从链接文字拖选不会跳转。混合和源码编辑中单击仍定位光标。
在链接上按 Ctrl+Enter 或 Ctrl+单击可跳转。支持 `[[计划#目标|本周]]`、
`[[#目标]]`、标准 Markdown 相对路径和 HTTP(S) 网址。Wiki 文件名优先匹配同目录，
再从笔记根查找，同名时上下键选择路径。用 `[[技术/计划]]` 从笔记根定位，
用 `[[./计划]]` 从当前目录定位。缺失的笔记先在空标签打开，保存时才写入磁盘。

输入 `[[` 后可按笔记名或路径模糊匹配。输入 `[[计划#` 查找目标标题，
输入 `[[#` 查找当前笔记的标题。上下键选择，Tab 插入并补齐右括号，Esc 关闭候选。
重复标题从第二个起追加 `-1`、`-2`，Ctrl+Z 可单独撤销补全。
标题候选显示跳转用的标识，英文大写转为小写，空格转为短横线。

在有路径的笔记里按 Ctrl+B 查看反向链接，Ctrl+G 同时显示入链（IN）和出链（OUT）。
行号和上下文来自写下链接的那份笔记。输入文件名或引用片段可筛选，按上下键选择，
Enter 跳到引用处或打开出链目标，Esc 取消。每次打开列表时后台重新扫描笔记根，
已打开的笔记使用当前编辑内容。原生版在列表打开期间持续监听笔记根，浏览器版重新打开列表时刷新。

Ctrl+Shift+G 打开局部关联图，也可在 Ctrl+G 的双向列表里按 Tab 切换图和列表。
中心是当前笔记，每份关联笔记显示一个节点，IN 和 OUT 按链接出现次数统计。
输入路径或文件名筛选，用上下键或滚轮选择，底部显示选中笔记的路径。
按 Enter 或单击节点打开，Alt+左返回原笔记，Esc 关闭图。

桌面和浏览器版的正文滚轮每格移动三条视觉行，保留光标和选区。滚到最后一屏后继续下滚
不会把正文推到屏幕上方。一屏能显示完的短文保持原位。触控板的小幅滚动会累积，
反向滚动或换到其他区域滚动时清空之前的余量。状态栏上滚动不会改变正文和文件树选择。

支持中文显示、软换行、鼠标选择、滚轮和拖入文件。Ctrl+N 新建，Ctrl+O 打开，Ctrl+S 保存，
Ctrl+Shift+S 另存。路径在底栏输入，Enter 确认，Esc 取消。另存时请用新路径。
原生桌面端另存期间若同名文件被创建，保存会失败，原草稿仍可编辑。
退出确认中途取消会回到原标签，保留前进和后退记录。若选择保存未命名草稿，
会转到该标签输入路径，保存后可再次退出。
常规模式 Ctrl+A/C/X/V 全选、复制、剪切和粘贴，Ctrl+Z/Y 撤销和重做。
Ctrl+左/右按词移动，加 Shift 扩展选区。Ctrl+Backspace/Delete 删除前后一个词，
汉字逐字处理。Ctrl+U/K 删除到源码行首或行尾，已有选区时只删除选中内容。
Vim 插入模式用 Ctrl+A/E 到源码行首或行尾，Ctrl+W 删除前一个词。
普通预览按 `i` 进入临时混合编辑时，正文 Ctrl+A/E 跳到源码行首或行尾，
Ctrl+W 删除前一个词，有选区时只删除选区。此时用 F6 进入文件树。
Ctrl+1/2/3 结束临时编辑后恢复关闭标签。浏览器可能拦截 Ctrl+W，网页中可用 Ctrl+Backspace 删除前一个词。
macOS 映射了 Option+左/右按词移动、Option+Backspace/Delete 按词删除、
Cmd+方向键到行首尾或文档首尾，Cmd+Backspace 删到行首。历史跳转用 Cmd+Option+左/右。
网页端收到 Cmd+方向键和 Cmd+退格时也按上述规则处理。用 `i` 进入临时混合编辑或在 Vim 插入模式下，Option/Alt+左右键按词移动。预览时 Alt+左右键仍用于历史跳转。浏览器或系统可能拦截这些组合键。
这些 macOS 键位尚未在实机验证。
Ctrl+F 输入搜索词，Enter 和 Shift+Enter 查找下一处或上一处，Esc 回到正文。
每个标签分别保留查找词。F3 / Shift+F3 继续查找，普通预览中也可用 `n` / `N`。
到达文末或文首会循环查找。关闭标签后清除该标签的查找词。
当前匹配显示为选区，其他可见匹配用主题标记色显示。搜索隐藏的链接目标会标出链接文字，
行内公式命中时标出整幅公式。关闭查找栏后，在正文按 Esc 隐藏高亮，继续查找时恢复。

TUI、桌面和网页预览也支持 Setext 标题。紧接段落单独写一行 `===` 或 `---`，分别显示为一级或二级标题。
混合编辑时把光标移入标题或下划线即可查看整段源码。要写独立分隔线，请在 `---` 前留一空行。
在文档开头或空行后缩进四个空格或一个 Tab，可写代码示例。预览去掉这一级缩进，保留代码里的 Markdown 符号。
混合编辑时进入代码块可查看原始缩进。普通段落内的缩进行仍属于段落。

Ctrl+Shift+O 打开当前文档的大纲，按标题层级缩进，右侧显示源码行号。
输入文字筛选标题，Tab 切换标题和锚点标识，上下键选择，Enter 或单击跳转，Esc 取消。
F4 显示或隐藏行号，Ctrl+L 输入源码行号后按 Enter 跳转。只读预览中也可用
`o` 打开大纲、`f` 选择锚点、`:` 输入行号。
只读预览的状态栏显示光标所在位置的阅读百分比。TUI、桌面和浏览器都按排版后的视觉行计算，
从首行的 0% 到末行的 100%。只有一行时显示 100%。软换行后，源码行号不变，百分比仍会变化。
行号只接受十进制数字，0 跳到首行，超过末行时跳到末行。跳行和打开项目正文搜索结果时，
视口尽量居中显示目标行或匹配起点。匹配跨越多行时优先让选区末端保持可见。

未启用 Vim 时，预览里按 `?` 开关帮助，`c` 打开设置，再按 `c` 取消。原生版按 `q` 退出，
有未保存内容会先询问。浏览器版会提示保存后关闭页面。
预览里用 `j/k` 上下移动，`d/u` 上下翻半页，`gg` 和 `G` 到达首尾，
`/` 搜索项目，`i` 切换到混合编辑，`I` 切换到源码编辑。按 `V` 开始整行选择，
再移动光标扩展选区，`y` 复制，Esc 取消。鼠标拖选或键盘选中部分文字后，按一次 `y` 即可复制并保留普通选区。
没有选区时按 `yy` 复制当前源码行。
复制保留 Markdown 标记、隐藏的链接地址和原有行尾，不会把屏幕折行变成换行符。
文件树里 `y` 复制所选笔记或目录的完整路径，Shift+Y 只复制名称。
按 `/` 打开项目搜索，Tab 切换正文和路径，Esc 返回树，Enter 打开结果并聚焦正文。
文件树聚焦时可用 Shift+/ 打开帮助。
原生版通过 SDL 访问系统剪贴板。浏览器版用 Ctrl+C 复制选区源码，Ctrl+X 剪切，
Ctrl+V 粘贴（macOS 对应 Cmd 组合键）。没有选区时复制、剪切不会清空剪贴板。粘贴时
只插入纯文本。外部粘贴不覆盖页内副本。选中文字后点状态栏的“复制”，再到目标位置点“粘贴”，
即可使用页内副本。常规模式也支持 Ctrl+Insert 复制、Shift+Insert 页内粘贴。
页内副本由同一页面的笔记标签共享，刷新后清空。只读预览仅允许复制。
浏览器版通过 [Sokol](https://github.com/floooh/sokol/blob/6658226af31cb10cc5857b188a10925a30409350/sokol_app.h)
接收粘贴事件，Ctrl+C 通过 [Armchair](https://github.com/Armchair-Software/emscripten-browser-clipboard/blob/a3c74d1bfd9e9bc72d68af8f0747382f8a7aa1a0/emscripten_browser_clipboard.h)
的同步复制回调写入浏览器剪贴板。第三方代码及许可位于 `third_party/sokol` 和 `third_party/armchair`。

从普通预览按 `i` 或 `I` 开始编辑后，按 Esc 打开命令栏，再按 Esc 取消。若正在补全，先按 Esc 关闭候选。
输入 `w` 保存并继续编辑，`wq` 保存后回到当前标签预览，`q` 在没有本次未保存修改时返回。
`q!` 放弃本次修改，恢复进入编辑时或最近保存后的正文、选区和阅读位置。开头的冒号可省略。
Ctrl+1/2/3 直接切换视图并保留修改。启用 Vim 会结束所有标签的这类临时编辑，Vim 中的退出命令仍关闭标签。
浏览器等待写入完成。期间继续改稿时不会自动返回预览。若撤销后另起分支使保存版本脱离当前历史，
`q!` 从已保存副本恢复，撤销历史从该版本重新开始。

Ctrl+Shift+F 在笔记根内搜索 Markdown 源码，Tab 切换为搜索相对路径。
用上下键或 Ctrl+N / Ctrl+P 选择下一项或上一项。查询中有英文大写字母时
区分大小写（Aa），否则只忽略英文大小写（aA）。例如 `k` 能匹配 `K`，`ä` 不匹配 `Ä`。
结果按文件显示命中数和首次匹配的行号、上下文，
最多列出 500 个文件。F2 切换片段与整行预览，两种模式都可用 Alt+左右键横向移动。
长行会自动定位到首处命中。每条结果单独保留手动平移位置，切换预览模式或更改查询后重新定位。
每次查询最多保留 16 MiB 的完整预览行。超出预算的长行只保留命中附近内容，
整行模式下底部会提示 `Partial previews`。
浏览器按批次搜索文件，可在搜索过程中改词或取消。单份很大的笔记仍可能让页面短暂停顿。
上下键或滚轮选择，Enter 或单击打开，Esc 取消。已打开的有路径笔记使用开始搜索时的缓冲内容。

Windows 首选微软雅黑，macOS 首选苹方，Linux 优先查找 Noto Sans CJK 和文泉驿微米黑。
SDL 编辑器首次构建会下载 Noto Emoji 单色字体和 OFL 许可。移动桌面版时，请将
`NotoEmoji.ttf`、`NotoEmoji-OFL.txt` 与程序放在一起。缺少该字体时仍可启动，
主字体不含的表情可能显示为方框。浏览器单文件已嵌入这两个文件。
WSL 在缺少这些字体时尝试读取挂载的 Windows 微软雅黑。仅有 DejaVu Sans 时中文可能显示为方框。
可用环境变量 `XIE_FONT` 指定字体文件。
桌面版 Mermaid 还会尝试加载系统符号字体。用 `XIE_SYMBOL_FONT` 指定其他符号字体，留空可关闭补充字体。

SDL3 编辑器已在 Windows、Ubuntu WSLg 的 X11 和 Wayland 软件渲染器，以及 Edge 的 WebAssembly 环境运行。
混合模式和源码模式下，在已展开的普通段落行内输入、退格、删除或替换选区时，编辑器只重新测量
受影响的行。跨行编辑、换行和可能改变段落结构的编辑会重新布局。可用 CTest 的 `desktop-edit`
和 `web-edit` 检查两端的折行与源码位置映射。
桌面版正文和筛选框会显示输入法组合文字、光标和选区，失去焦点时清除未提交的组合显示。
原生 SDL 窗口按显示器缩放比例布局。跨屏时重新计算视口、鼠标位置与输入法候选区域。
在正文或底部输入框选中文字后开始输入，组合文字从选区起点显示。取消时保留原选区，
确认后可一次撤销替换。浏览器版在 Emscripten 7.0.5 下通过透明输入框接收组合事件，
普通字符仍走 SDL 的 keypress。其他 SDK 版本仅启用普通字符路径。可用 Ctrl+V 粘贴中文。
在 WASM 构建目录运行 `cmake --build . --target browser-ime-dom`，通过 HTTP 打开生成的
`browser-ime-dom.html`，成功时显示「IME DOM OK: pin → 拼音😀」。探针用合成事件检查焦点、
预编辑、提交和取消。若 PATH 中有 Chrome 或 Chromium，可运行
`cmake --build . --target browser-ime-check` 自动构建探针并用无头浏览器检查结果。
系统输入法候选窗位置及移动端软键盘仍需实机验证。
当前按 Unicode 码点移动，尚不保证组合字符、复杂文字塑形或真实输入法候选框定位。

### 基础 Vim 操作

默认使用常规编辑。在正文按 **F7** 启用或关闭 Vim，底栏显示当前操作模式。
桌面端在用户偏好目录的 `vim.txt` 保存选择，启动时可用环境变量 `XIE_VIM=1` 或 `XIE_VIM=0`
覆盖。浏览器按站点保存选择。启用后从 Normal 开始，按 `i` 输入文字，按 Esc 回到 Normal。
Ctrl+1/2/3 仍用于切换视图，预览禁止改动正文。

| 操作 | 按键 |
| --- | --- |
| 左下上右、词首与词尾 | `h j k l`、`w b e` |
| 行首、首个非空白字符、行尾 | `0 ^ $` |
| 文首、文末、指定行 | `gg`、`G`、`12G` 或 `:12` |
| 插入、追加、上方或下方开行 | `i a I A O o` |
| 按字符或整行选择 | `v`、`V`，再用移动键扩展选区 |
| 删除、修改、复制 | `x X`、`dd cc yy`，也可用 `dw cw y$` 或选中后按 `d c y` |
| 粘贴到当前位置之后或之前 | `p P`，使用标签间共享的 Vim 寄存器 |
| 撤销、重做 | `u`、Ctrl+R |
| 搜索 Markdown 源码、下一处、上一处 | `/` 输入搜索词后按 Enter，`n N` |
| 打开链接、后退、前进 | Enter、Ctrl+O、Ctrl+I |
| 保存、保存并关闭、关闭当前标签 | `:w`、`:wq`、`:q` |
| 新建、打开文件、切换行号 | `:new`、`:e 路径`、`:set nu`、`:set nonu` |
| 下一标签、上一标签 | `:bn`、`:bp` |

例如 `3j` 下移三行，`2dd` 删除两行。移动按源码行和 Unicode 码点计算。
输入命令后按 Enter 执行。无文件名时 `:wq` 会先提示输入新路径。
有未保存修改时 `:q` 保留当前标签，`:q!` 放弃该标签的修改，`:qa` 走应用的退出确认流程。
浏览器无法直接关闭最后一个页面，需要手动关闭浏览器标签。浏览器也可能截获部分 Ctrl 快捷键。

Portions of this software are copyright © 2024 The FreeType Project (www.freetype.org).
All rights reserved.

## 浏览器版（实验版）

激活 Emscripten SDK，确保 Python、CMake 和 Ninja 在 PATH 中。首次构建需联网获取依赖和 Noto Sans CJK SC 字体。
启用 Merman 时还会下载并嵌入 Noto Sans Symbols 2 和 OFL 许可证，供图表中的符号标签使用。

```sh
emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/web --target xie-desktop
```

可用 `cmake --build build/web --target test_catalog_search test_browser_session test_browser_store`
构建搜索、会话和笔记恢复测试，再用
`ctest --test-dir build/web -R "catalog-search|browser-session|browser-store" --output-on-failure`
通过 Node 运行。Node 用 C 模拟存储回调，覆盖失败与并发变更。
在激活 Emscripten SDK 的环境中，将 `emrun` 和 Chrome 或 Chromium 加入 PATH。
运行 `cmake --build build/web --target browser-store-check` 检查实际 IndexedDB 事务。
测试在本机回环地址使用独立配置，保存中文和表情后重启浏览器，按回调核对活动文件名、正文及并发写入。
存储检查也可用 Chrome Headless Shell。运行 `cmake --build build/web --target browser-download-check`
需要完整版 Chrome 或 Chromium，检查实际下载的中文文件名及文件内容。测试结束后清理临时配置。
启用 Merman 后，用 `cmake --build build/web --target test_web_diagrams` 构建图表测试，
再用 `ctest --test-dir build/web -R web-diagrams --output-on-failure` 检查 34 类图表的 WASM 软件渲染。
启用 RaTeX 后，`cmake --build build/web --target test_web_editor` 构建无窗口编辑器。
用 `ctest --test-dir build/web -R "^web-(formula|table|outline|preview|vim|image|editor-diagram)$" --output-on-failure`
在 Node 中验证公式、表格、大纲、预览、Vim 和图片。最后一项需要同时启用 Merman。
这些测试用内存画布和模拟存储回调，浏览器的键盘事件、输入法和真实持久化仍需单独验证。

用 Edge 打开 `build/web/xie.html`，或将这个单文件放到固定的静态站点。字体和许可已嵌入。
首次打开显示 `welcome.md`。在编辑区按 Ctrl+N 新建，输入正文后按 Ctrl+S，输入简单文件名（如 `note.md`）并回车。
看到 “Saved in browser” 后再刷新，按 Ctrl+P 切换笔记。部分浏览器会优先处理快捷键。
保存期间可继续编辑，成功时只保存按下 Ctrl+S 那一刻的正文。另存成功后标签才改名。
用 `:wq` 后，写入完成前若继续输入、撤销或切换标签，自动退出会取消。即使撤销回提交时的内容也会留在编辑状态。
临时编辑时等写入完成后再用 `:q!` 放弃后续改动。放弃的内容不会留在重做列表里。
出现 “Browser save failed” 时请保留页面并重试，保存其他笔记不会写入这次失败的正文。
如果提示 “Reload before saving again”，笔记已写入浏览器，但页面内的副本更新失败。
请先复制其他未保存的修改，再刷新页面。

浏览器在停止操作约 300 毫秒后异步记录已保存笔记的标签顺序、当前标签、视图、选区、
滚动位置、文件树、行号和搜索预览偏好。立即刷新可能回到较早的阅读位置。
主动关闭最后一个文档后，等会话写入完成再刷新，仍会打开空白文档。
其他没有可恢复标签的情况会打开上次保存的笔记或欢迎页。会话不保存正文和撤销历史。

笔记保存在当前浏览器的 IndexedDB 中，只支持单层目录下的 `.md`、`.markdown`、`.mdown`。
在编辑模式下将 PNG、JPEG 或 BMP 拖到编辑区，可插入图片引用。保存包含该引用的笔记时，
图片副本才会一并写入浏览器。仅保存其他无关笔记或撤销图片插入后保存，都不会写入这张图片。
把图片引用复制到另一篇打开的笔记后，可以先关闭原标签。只要其他标签正文里仍有
可识别的图片引用，网页就会保留临时副本，直到保存引用它的笔记或关闭最后一个持有它的标签。
代码示例、普通链接和仅存在于其他标签撤销历史中的引用不会接管图片。刷新前仍需保存笔记。
已经保存的图片会保留，删除引用不会自动删除图片。
如果笔记库读取失败或记录不完整，页面显示内置欢迎页和 `Browser storage unavailable`，
本页禁用保存，避免把残缺内容写回原笔记库。会话单独损坏时仍可打开并保存笔记。
同一站点请尽量只用一个页面写作。保存前会检查整个笔记库，若出现 `Workspace changed`，
本次保存已取消。先将所有未保存的草稿复制到页面外，再刷新并合并修改。
Emscripten 7.0.5 构建在支持 Web Locks 和 `Promise.withResolvers` 的环境中，
会按顺序处理同一站点的笔记库保存。排队期间若其他页面已修改笔记库，后提交的一页会收到冲突提示。
旧版本、缺少这些接口的浏览器或不安全的 HTTP 站点仍可能在同时保存时互相覆盖。
保存不会写回本机原文件。刷新会丢失未保存的修改。换站点、切换浏览器配置或清除站点数据可能导致笔记不可访问。
本地文件地址的存储行为因浏览器而异，请避免在多个页面同时编辑同一份笔记库。

### 下载 Markdown 到本机

在 Emscripten 7.0.5 构建的新版网页中，点右下角“下载”，或按 Ctrl+Shift+M（macOS 也可用
Cmd+Shift+M）。快捷键被浏览器拦截时请点按钮。若按钮隐藏，先回到正文，结束输入法组合，
退出 Vim 模式并将窗口宽度调至至少 360 像素。

下载包含活动标签的全部 Markdown 源码和当前未保存修改。即使只选中一段或正在只读预览，
也会下载全文。文件沿用笔记名，未命名文档默认用 `Untitled.md`。图片保留为原引用，
不随 Markdown 打包。浏览器决定保存位置、重名处理和下载许可。
下载不改变未保存标记，也不更新 IndexedDB。要在刷新后继续编辑，请另按 Ctrl+S 保存到浏览器笔记库。

## 可选的 Mermaid 和数学公式预览

在 SDL3 编辑器中，单独的 `mermaid` 围栏代码块可显示图表，`$x^2$` 显示行内公式，
`$$\frac{a}{b}$$` 显示独立公式。独立公式也可把两个 `$$` 分别放在首尾两行。
切换到源码模式或在混合模式下点击图表和公式可编辑原文。部分字形和复杂环境可能回退到源码。
RaTeX 图片模式支持用 `\cancel{x}`、`\bcancel{x}`、`\xcancel{x}` 和 `\sout{x}` 为公式加划线，
也支持 `\oiint` 的椭圆描边。

### 使用预编译库

[xie-render-v1](https://github.com/Coh1e/xie/releases/tag/xie-render-v1) 已发布六套渲染依赖及配套 SHA-256 校验文件。
联网构建时指定 `-DXIE_PREBUILT=ON`，CMake 会自动选择、下载并校验对应平台的包。
只使用预编译包时，应用构建机无需 Rust、Cargo 或处理 Rust 符号的工具。仍需 C 工具链、CMake
和应用的其他依赖。桌面和浏览器各用一个构建目录。

Windows MinGW 完整版的终端程序默认按需加载同目录的 `xie-project-1.dll`（语法高亮和 Git）
和 `xie-render-1.dll`（Mermaid 和公式）。缺少模块时仍能编辑普通文本，HTML 导出保留相应源码。
需要将这些依赖直接静态链接到终端程序时，配置时加 `-DXIE_TUI_LAZY_RENDER=OFF`。

拿到对应平台的 `.tar.gz` 与同名 `.tar.gz.sha256` 后，可直接指定压缩包。下面以 Windows x64
MinGW 为例。将文件放在项目根下的 `packages` 目录。

```sh
cmake -S . -B build -G Ninja -DXIE_DESKTOP=ON -DXIE_RENDER_BUNDLE=packages/xie-render-v1-x86_64-pc-windows-gnu.tar.gz
cmake --build build --target xie-desktop xie-tui xie-reader
ctest --test-dir build -R '^render-bundle$' --output-on-failure
```

已有构建目录沿用原生成器。用 `-DXIE_RENDER_SHA256=<64位十六进制摘要>` 可独立固定校验值，
此时不需要旁边的校验文件。压缩包只提供渲染依赖，完全断网构建还需预先缓存其他 C 库和字体。
原有 `XIE_MERMAN_ROOT`、`XIE_TUI_MERMAN_ARCHIVE`、`XIE_RATEX_ROOT`、`XIE_RATEX_ARCHIVE`
仍可用。指定压缩包优先，其次是自动下载。切回手动路径时传入 `-DXIE_RENDER_BUNDLE= -DXIE_PREBUILT=OFF`。

默认从 GitHub Releases 下载。可用 `-DXIE_RENDER_URL=<镜像目录>` 指定包含归档和摘要的
HTTPS 或本地 `file://` 镜像。镜像的 `.sha256` 文件应保留发布时的单行格式，依次为
64 位十六进制摘要、两个空格、对应平台的完整归档文件名和换行。手动指定的本地包可改名，
将原校验文件一并改为相应的同名旁文件即可，文件内仍可保留原名。
默认缓存位于构建目录的 `render-cache`，可用 `XIE_RENDER_CACHE`
指定共享目录。每次配置会核对归档 SHA-256、版本信息和解压后的文件。首次使用新版缓存时会从已校验
的归档重新解压一次，无需重新下载。共享缓存只应交给可信用户写入，文件摘要用于发现意外修改。
出现 `Renderer cache content mismatch` 时，检查来源后将 `XIE_RENDER_CACHE` 指向新目录。
断网时可同时用 `XIE_RENDER_BUNDLE` 指向原缓存中已核实的压缩包。

```sh
cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON
cmake --build build --target xie-desktop xie-tui xie-reader
emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON
cmake --build build/web --target xie-desktop
```

| 目标 | 文件名中 `xie-render-v1-` 与 `.tar.gz` 之间的部分 |
|---|---|
| Windows x64 MinGW | `x86_64-pc-windows-gnu` |
| Linux x64、ARM64，glibc | `x86_64-unknown-linux-gnu`、`aarch64-unknown-linux-gnu` |
| macOS Intel、Apple Silicon | `x86_64-apple-darwin`、`aarch64-apple-darwin` |
| WASM，Emscripten 7.0.5，原生异常处理 | `wasm32-unknown-emscripten-7.0.5-wasm-eh` |

GitHub Actions 的 `Renderer libraries` 工作流从固定提交构建六套归档。
每个任务在打包后移除消费端 PATH 中的 Rust 工具目录，再通过本地镜像自动选包、构建和测试。
可在仓库根目录用以下命令复测 Windows MinGW 归档。将压缩包和同名的 `.sha256` 文件放在
`build/bundle-win`，使用独立的测试目录，首次运行需要 Ninja 和应用的其他构建依赖。

```sh
cmake -Dtriple=x86_64-pc-windows-gnu -Ddist=build/bundle-win -Dconsumer=build/verify-win -P tools/render_consumer.cmake
```

默认运行只读验证，
汇总并复测六个压缩包与对应的校验文件，可在该次运行的 `verified-renderers` 产物中下载。
在默认分支手动勾选 `publish` 后，六项构建都通过且摘要核对成功才创建独立的依赖 Release。
默认试跑从汇总目录模拟下载。发布后，`check-downloads` 任务用空缓存从公开地址下载六套包，
先核对发布前记录的校验文件摘要，再逐包校验、解压和离线复用。若此任务失败，Release 已创建，
不会自动删除。排查附件和公开访问后，只重跑失败任务即可。
更换依赖版本或编译参数时，应同步更新 `tools/render_versions.cmake` 的发布标签，保留已有版本。

### 从源码构建渲染库

以下为 Windows PowerShell 构建方式。准备 MinGW、Rust 1.100.1、激活的 Emscripten 7.0.5 和 Ninja，
在项目根目录执行。全量图表的首次 Release 构建较慢。只编译一端时可从循环中去掉另一端。

```powershell
git clone https://github.com/Latias94/merman.git build/merman
git -C build/merman checkout 2a8f1c69606e5264ea44fac72a330fa972168361
git clone https://github.com/erweixin/RaTeX.git build/ratex
git -C build/ratex checkout 505481ab2640f2193a3d15d5493ee73692d6ef3b
rustup target add x86_64-pc-windows-gnu wasm32-unknown-emscripten
$env:CARGO_PROFILE_RELEASE_OPT_LEVEL='z'
$env:CARGO_PROFILE_RELEASE_LTO='fat'
$env:CARGO_PROFILE_RELEASE_CODEGEN_UNITS='1'
$env:CARGO_PROFILE_RELEASE_STRIP='debuginfo'
$features='native-fonts,png,all-diagrams,layout-dagre,layout-cytoscape,layout-elk,layout-grid,layout-layered,layout-shoal'
foreach ($target in 'x86_64-pc-windows-gnu','wasm32-unknown-emscripten') {
    cargo rustc --locked --release --manifest-path build/merman/Cargo.toml -p merman-ffi --target $target --crate-type staticlib --features=$features
    cargo rustc --locked --release --manifest-path build/ratex/Cargo.toml -p ratex-ffi --target $target --crate-type staticlib
}
$opts=@('-DXIE_DESKTOP=ON',"-DXIE_MERMAN_ROOT=$PWD/build/merman","-DXIE_RATEX_ROOT=$PWD/build/ratex")
cmake --preset default @opts
cmake --build build --target xie-desktop
emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release @opts
cmake --build build/web --target xie-desktop
```

Windows 可执行文件旁需保留 `mathfonts` 目录，浏览器版内嵌数学字体。第三方许可位于各构建目录的 `licenses`。
MinGW 构建的 `xie-reader`、`xie-tui` 和 `xie-desktop` 静态链接线程运行库，无需额外复制
`libwinpthread-1.dll`。分发时保留 `licenses` 和所需的字体资源。Windows 原生构建可用
`ctest --test-dir build -R "^portable-" --output-on-failure` 验证只在系统 PATH 下启动。
两套 Rust 静态库各自包含同名运行时符号。上述组合用 `ratex-prepare` 在构建目录内处理副本。
这是针对当前版本的临时兼容措施，升级时应重新验证。可用 `XIE_RATEX_ARCHIVE` 指定自行处理的兼容静态库。

### Linux x64 完整版

Ubuntu 26.04 x64 实测可以让桌面、TUI 和 HTML 导出共用一套静态库。准备上面两个固定提交的源码，
使用 Rust 1.100.1、GNU binutils（含 nm 和 objcopy）和基础桌面版工具。建议在 Linux 本地文件系统
中构建并保存归档。WSL 直接链接挂载盘上的大归档可能很慢。以下命令从项目根目录执行。

```sh
target=x86_64-unknown-linux-gnu
export CARGO_PROFILE_RELEASE_OPT_LEVEL=z CARGO_PROFILE_RELEASE_LTO=fat
export CARGO_PROFILE_RELEASE_CODEGEN_UNITS=1 CARGO_PROFILE_RELEASE_STRIP=debuginfo
features=ascii,native-fonts,png,all-diagrams,layout-dagre,layout-cytoscape,layout-elk,layout-grid,layout-layered,layout-shoal
cargo rustc --locked --release --manifest-path build/merman/Cargo.toml -p merman-ffi \
  --target "$target" --crate-type staticlib --features="$features" --target-dir build/merman/target
cargo rustc --locked --release --manifest-path build/ratex/Cargo.toml -p ratex-ffi \
  --target "$target" --crate-type staticlib --target-dir build/ratex/target
cmake -S . -B build -DXIE_DESKTOP=ON -Dmerman_target="$target" \
  -DXIE_MERMAN_ROOT="$PWD/build/merman" -DXIE_RATEX_ROOT="$PWD/build/ratex" \
  -DXIE_TUI_MERMAN_ARCHIVE="$PWD/build/merman/target/$target/release/libmerman_ffi.a"
cmake --build build -j 8
ctest --test-dir build --output-on-failure
cmake --build build --target tui-chart-gallery
```

保留程序旁的 `mathfonts` 目录。图表测试需要中文和符号字体，系统未提供时可设置
`XIE_FONT` 和 `XIE_SYMBOL_FONT`。Linux 实测使用从 Windows 交叉编译得到的上述两份 Linux 归档，
C 端编译、链接和运行测试都在 Ubuntu 内完成。

### macOS 静态库联用

Apple Silicon 使用 `aarch64-apple-darwin`，Intel 使用 `x86_64-apple-darwin`。
每种架构单独构建，沿用上面的 Cargo 参数和归档目录，给 CMake 传入对应的
`-Dmerman_target`。同时使用两个原始静态库时，CMake 通过 `llvm-nm` 和 `llvm-objcopy`
处理 RaTeX 副本。工具不在 PATH 时用 `XIE_LLVM_NM` 和 `XIE_LLVM_OBJCOPY`
指定完整路径。已有处理好的库可直接指定 `XIE_RATEX_ARCHIVE`，跳过该步骤。

已在 Windows 用 CMake 和 Zig 的 C 编译器交叉构建两种架构的 `xie-tui` 和 `xie-reader`，
包含全部图表、公式和九种代码解析器。这次交叉构建关闭了 libgit2 的 iconv 支持。
两种架构均已通过 GitHub Actions 的原生基础版检查。使用 macOS 预编译渲染包时，
CMake 会将 Noto 简体中文、符号字体和许可证放入可执行文件旁的 `xie-fonts` 目录。
移动应用时请一并保留该目录。可用 `XIE_FONT` 和 `XIE_SYMBOL_FONT` 覆盖字体。

`check.yml` 已配置 macOS Intel 与 Apple Silicon 的基础版检查。指定
`CMAKE_OSX_ARCHITECTURES` 后，CTest 会用 lipo 核对已构建的阅读器、终端和 SDL 编辑器的
目标架构。基础版检查不包含 Merman 和 RaTeX。

## 检查链接、提取章节与导出 HTML

原生 `xie-tui` 和 `xie-reader` 共用下列命令。把操作名放在第一个参数即可直接处理文档，
无需交互终端，也不会打开或保存项目会话。只构建了 `xie-tui` 时可直接运行

```sh
xie-tui --check-links notes
xie-tui --section "输入与搜索" docs/design/editing/input/README.md
git show HEAD:README.md | xie-tui --export-html - > preview.html
```

需要保护已有文件时使用 `--output`。Shell 的 `>` 会在程序运行前截断目标文件。

在 Windows 上配置下文的默认构建后运行：

```powershell
cmake --build build --target xie-reader
.\build\xie-reader.exe --check-links notes
.\build\xie-reader.exe --section "输入与搜索" docs/design/editing/input/README.md
.\build\xie-reader.exe --export-html docs/design/README.md --theme Dracula --output build/spec.html
```

`--check-links` 递归检查指定目录（省略时为当前目录）中的 Markdown 文件，跳过
`.git` 和目录内的符号链接。支持相对路径、同文件和跨文件标题锚点及 Wiki 链接。
例如 `[示例](guide.md#first-steps)` 对应标题 `First Steps`。链接检查和正文跳转都支持字符引用，
如 `[示例](A&amp;B.md#&#x4E2D;)` 指向 `A&B.md` 的标题「中」。链接失效或同名歧义时
输出文件、行号及目标，退出码为 1。扫描错误返回 2，通过返回 0。

默认不联网。仅对可信目录使用 `--check-links notes --check-external`，该命令会向文档内
的 HTTP(S) 链接发出 HEAD 请求，包括指向本机和内网的地址。每批最多 10 个请求，
最多跟随 5 次重定向，默认每个请求超时 10 秒，可用 `--external-timeout-secs 15` 修改。
依赖支持并行请求和 `urlnum`、`exitcode` 输出的 curl，Windows 使用系统目录中的 curl.exe。
外部失败标为 `[external]`，即便服务器只拒绝 HEAD 也会报告。浏览器端未提供此命令。

章节提取和 HTML 导出可以省略输入路径，从标准输入读取 UTF-8。章节提取匹配首个包含查询的标题，
按 Unicode 忽略大小写，保留重音区别。例如 `STRASSE` 可匹配 `Straße`，`Cafe` 不匹配 `Café`。
标题中的字符引用按解码后的文字匹配，跳过内联 HTML 标签。例如
`--section "A & B"` 可提取 `## A &amp; <em>B</em>`。输出保留源码、子章节和原始换行，
遇到第一个同级或更高层标题即停止。找不到时退出码为 1。导出默认写标准输出，
指定文件须为新路径。当前支持基础 Markdown、表格、任务列表和 YAML/TOML 文档头，
原始 HTML 按文本转义。文档头内的注释不参与标题匹配。
导出后单击 `[^注]` 可到达首个 `[^注]: details`，单击定义处的标记返回首个引用。
未配对的标记保留原文。链接检查不会把脚注正文 `details` 当作文件路径。
导出为标题生成页内锚点，支持跳转到重复标题。例如第二个 `## Section Two` 可用
`[跳转](#section-two-1)` 定位。页内链接会解码百分号编码并按标题规则规范化，跨文件链接保留原目标。
导出默认使用 `xie` 配色，`--theme` 接受内置主题的完整名称，含空格时加引号。
启用语法库后，文档头和已闭合的已识别语言围栏代码按主题高亮。未闭合的围栏按代码原文导出。
预览和导出均按首个语言词识别 Mermaid，忽略大小写，允许后接空格和标题等信息。
写 Markdown 示例时，可以用四个反引号包住三反引号代码块。结束标记须与开头同符号，且长度至少与开头相同。
链接 Merman 后，`mermaid`
围栏内嵌为 SVG 图片。链接 RaTeX 后，行内 `$…$`、独立 `$$…$$` 和
`math`、`tex`、`latex` 围栏内嵌为 PNG 图片。生成的图表和公式无需脚本或联网。
导出时也会展开文档中独占一行的 `\newcommand` 定义。图片替代文本保留原公式，递归宏回退到源码。
代码围栏内的定义不影响文档中的其他公式。
要让读者直接复制图表和公式，可用 `xie-reader --export-html notes.md --text-render`。
`xie-tui` 支持同一参数。此时 Merman 输出字符图，常见公式转换为 Unicode，例如
`$x^2$` 显示为 x²。未链接 RaTeX 时，默认也使用 Unicode 公式。未链接 Merman、
图表不支持字符绘制或公式转换失败时保留源码。单块超过 1 MiB、公式超过 64 KiB 时跳过对应渲染。
输入须小于 4 GiB，处理时需要将文件读入内存。

## 构建与启动

在 Windows 上准备 `gcc`、`mingw32-make` 和 `cmake`，确保它们在 PATH 中。
在仓库根目录打开 PowerShell。如果刚安装工具，先刷新当前进程的 PATH。

```powershell
$env:PATH = [Environment]::GetEnvironmentVariable('Path','User') + ';' + [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + $env:PATH
cmake --preset default
cmake --build build
.\build\xie.exe
```

## 第一次使用

1. 首次启动时选择一个包含 Markdown 文件的目录作为笔记根。左侧文件树会列出笔记。
2. 从文件树打开笔记，或按 `Ctrl+O` 选择文件。编辑源码后，标题中的星号表示有未保存的修改。
3. 按 `Ctrl+S` 保存。按 `Ctrl+E` 阅读只读预览，再按一次返回源码。两种视图按块同步阅读位置。

| 快捷键 | 当前图形版操作 |
|---|---|
| `Ctrl+O` / `Ctrl+S` | 打开 / 保存文件 |
| `Ctrl+P` | 在笔记根内按文件名模糊查找，回车打开 |
| `Ctrl+E` | 切换源码和只读预览 |
| `Ctrl+Z` / `Ctrl+Y` 或 `Ctrl+Shift+Z` | 撤销 / 重做 |
| `F12` | 切换调试覆盖层 |

侧栏底部显示入链、出链、未解析链接和同名冲突。点击已解析的引用可跳转到对应位置。
打开笔记根之外的文件时，文件树保持原样，反向链接面板提示该文件不在笔记根内。

图形版将笔记根、目录折叠状态、最近文件和窗口位置保存在 `%APPDATA%\xie\settings.ini`。
可从「文件 → 最近文件」重新打开最近访问的文件。

## 独立终端编辑器（实验版）

混合与源码模式下，普通正文行内输入、删除、剪切、粘贴和替换选区可局部重排。跨行修改或可能改变
Markdown 结构时会重新构建视图。构建 `test_tui` 后可用 `test_tui --typing-bench`
对照两条路径的无头耗时。该命令也会测量在 1 MB 单行末尾连续输入和退格的开销。
长行内连续编辑会复用未受影响的前段软换行，靠近换行点的宽字符和组合符会重新测量。
可用 `cmake --build build --target tui-fuzz-check` 随机编辑 30 秒，逐步对照完整重建，
每轮撤销回原文。另用内存中的笔记快照对照缓存索引和全量重建生成的入链和出链。
长测目标为 `tui-fuzz-10m`。输出出现 `seed=4` 时，可在构建目录运行
`test_tui --typing-fuzz 0 4` 单独复现这一轮，其他种子替换末尾数字。
Windows 和 Linux 上运行至少 5 秒时，预热 3 秒后每秒和结束时采样。
Windows 统计私有提交字节和句柄，Linux 从 `/proc/self/smaps_rollup` 与 `/proc/self/fd`
读取私有驻留量与文件描述符。任一采样比预热基线多出超过 8 MiB 或 4 个句柄或描述符时测试失败。
Windows 下运行 `cmake --build build --target tui-latency`，用 ConPTY 测短文、1 MB 和
10 MB 文档，并在 10 MB 文档下加一轮后台链接索引。计时版单独编译，常规程序不写计时文件。
`CreateProcess` 计父进程的创建调用，`return-to-entry` 是子进程进入 wmain 相对父进程记录返回时刻的差值，
两进程并发时可能为负。`load` 包括参数解析和读取显式指定的文档，`setup` 包括会话与终端初始化，
`first-frame` 从准备进入主循环计到首帧提交。`launch-to-first-edit` 还包含等待首帧状态返回和首次编辑。
`first edit ms` 依次列出首帧提交到收到状态、收到状态到解码首键、解码到提交编辑帧、提交到收到编辑文字。
父子进程并发，收到文字可能早于子进程记录输出函数返回的时刻，差值保留符号。

可另跑 `cmake --build build --target tui-queued-input` 检查启动期间键入的首个字符。
它在进程创建后立即发送首键，核对短文、1 MB 和 10 MB 文档的编辑及退格结果。
`queued edit ms` 的 `submit-to-send` 为负表示父进程在首帧提交前开始发送按键。
这组数据与等待状态栏后再输入的 `tui-latency` 分开统计。
`send-to-submit` 统计发送按键至程序完成输出提交，`decoded-to-submit` 从按键解码后开始，
`send-to-text` 截止于伪终端返回预期文字。最后一项也不包含真实屏幕显示延迟。

Windows 下运行 `cmake --build build --target tui-navigation-bench`，分别打开两篇各 1 MB 和
两篇各 10 MB 的笔记。预热后测 100 次 F10 切换和 100 次 F8 相对链接跳转。每次等待目标
正文出现，分别报告发键到提交输出、发键到 ConPTY 返回文字的 P95、P99 和最大耗时。
另用两篇各 1 MB 的笔记测试跨目录 Wiki 链接，计时包含后台查找，跳过中途的加载提示。

Windows 下运行 `cmake --build build --target tui-wiki-bench` 测试万篇项目中的 Wiki 跳转。
为覆盖 Git 状态查询，该目标在源码根目录下独占创建临时目录 `tui-console-进程号`，
其中两篇各 1 MB 的笔记互相引用，另有 9998 篇无关笔记。正常结束时自动清理。
测量期间请勿修改该目录。基准报告采样结果，超出性能预算不会让构建失败。

用 `cmake --build build --target tui-index-bench` 在构建目录内创建一万份测试笔记，
依次测量首次入链索引、无改动重扫、修改一篇后重扫和快速打开列表。最后报告列表准备好后
100 次文件名筛选的平均耗时，并单独计时同步关闭监听和释放剩余列表数据。
成功时清理样本，失败时保留并打印目录以便排查。

构建 `xie-tui` 无需启用 SDL3。首次原生配置会下载并校验 libgit2 1.9.2、
Tree-sitter 0.25.10、九套语法包和 stb_image。离线构建可在构建目录预放 `stb_image.h`、`git2.tar.gz`、
`tree-sitter.tar.gz` 及对应的 `tree-sitter-语言名.tar.gz`。版本和校验值见
[tools/syntax.cmake](tools/syntax.cmake)。程序静态链接这些库，运行时无需安装 Git。
Windows 下在支持 VT 的交互终端运行。

```powershell
cmake --preset default
cmake --build build --target xie-tui
.\build\xie-tui.exe .\README.md
.\build\xie-tui.exe .
.\build\xie-tui.exe --root . .\README.md
```

Windows MinGW 可选用 Merman 的字符图和 PNG 输出。沿用上文的 Merman 源码版本和 Rust 目标，
在项目根目录执行以下命令。单独的 Cargo 输出目录可避免覆盖 SDL 版使用的 PNG 库。

```powershell
$features='ascii,native-fonts,png,all-diagrams,layout-dagre,layout-cytoscape,layout-elk,layout-grid,layout-layered,layout-shoal'
cargo rustc --locked --release --manifest-path build/merman/Cargo.toml --target-dir build/merman-text -p merman-ffi --target x86_64-pc-windows-gnu --crate-type staticlib --features=$features
$archive="$PWD/build/merman-text/x86_64-pc-windows-gnu/release/libmerman_ffi.a"
cmake --preset default "-DXIE_MERMAN_ROOT=$PWD/build/merman" "-DXIE_TUI_MERMAN_ARCHIVE=$archive"
cmake --build build --target xie-tui test_tui
.\build\test_tui.exe --chart-png
cmake --build build --target tui-chart-gallery
```

Windows MinGW 可单独启用 RaTeX。按上文获取 RaTeX 源码并编译 Windows 静态库后执行以下命令。
如需同时使用 Merman，可在上面配置好的构建目录里执行，保留已有的图表选项。

```powershell
cmake --preset default "-DXIE_RATEX_ROOT=$PWD/build/ratex"
cmake --build build --target xie-tui test_tui
ctest --test-dir build -R "^tui-formula$" --output-on-failure
```

独立终端构建也会下载 FreeType 和 cJSON。移动程序时请保留可执行文件旁的 `mathfonts` 目录。

Linux 下用 `cmake -S . -B build` 配置，构建同一目标后运行 `./build/xie-tui README.md`。
省略文件名时创建空缓冲，路径不存在时首次保存才创建文件。默认混合编辑，支持
`--source`、`--preview`、`--vim`。正文默认宽度 88 个终端单元格，`--width=0` 使用可用宽度。

只传目录或只指定 `--root DIR` 时，TUI 会恢复该目录的 Markdown 标签、活动文档、
光标和选区、滚动位置、视图、行号、排版宽度，以及文件树的开关、位置和宽度。没有可恢复的文档时进入目录列表，
选中文件后开始编辑，按 Esc 可在该目录下写新笔记。

切换笔记根或确认退出时保存会话。显式指定文件启动时跳过会话读写。

无路径参数时，`git show HEAD:README.md | xie-tui --preview` 会把 UTF-8 输入读到末尾，
再打开临时标签 `<stdin>`。也可用 `xie-tui --root . -` 指定笔记根并读取标准输入。
键盘和输出仍需交互终端。Ctrl+S 可另存到新文件。管道启动时跳过项目会话读写。

恢复时从磁盘重读正文，跳过缺失文件和符号链接。会话不保存草稿，损坏的会话文件会保留。
用 `XIE_TUI_CONFIG` 指定会话目录。Windows 默认使用 `%APPDATA%/xie/tui`，
其他平台优先使用 `$XDG_CONFIG_HOME/xie/tui`，否则 Linux 使用 `~/.config/xie/tui`，
macOS 使用 `~/Library/Application Support/xie/tui`。
`--root DIR` 固定笔记根，切换标签后仍在同一项目中查找、补全和解析 Wiki 路径。
命令行上的相对文件名按启动时的工作目录解析。设定笔记根后，Ctrl+O 和另存为输入的相对路径
按笔记根解析。Ctrl+O 输入已有目录可以切换笔记根，保留已打开的标签。

| 按键 | 操作 |
|---|---|
| F2 / F4 / F7 | 循环切换混合、源码和只读预览 / 切换行号 / 切换基础 Vim 模式 |
| Ctrl+O / Ctrl+S / F6 | 打开文件 / 保存 / 另存为新路径 |
| Ctrl+N / Ctrl+W | 新建空白标签 / 关闭当前标签。从预览进入临时混合编辑时，Ctrl+W 删除前一个词 |
| Ctrl+E / F1 | 显示或隐藏文件树 / 切换文件树与正文焦点 |
| 文件树中按 o | 打开全屏目录列表，右键进入，左键返回上层 |
| F5 | 检查标签的磁盘内容并刷新可见文件树，在列表中刷新当前列表 |
| Ctrl+P | 快速打开，优先列出当前和最近访问的标签 |
| Ctrl+Shift+P / 普通预览中的 T | 按标签顺序列出已打开的缓冲，输入路径筛选，Enter 或单击切换，Ctrl+W 关闭选中项 |
| Shift+F1 / 普通预览或文件树中的 ? | 查看快捷键，输入关键词筛选，上下键、翻页键或滚轮浏览，Esc 关闭 |
| Ctrl+G | 当前文档大纲，Tab 切换标题与锚点 |
| Ctrl+T | 搜索项目，Tab 切换 Markdown 正文和相对路径，文件树或非 Vim 预览中也可按 `/` 打开 |
| Ctrl+B | 查看入链，Tab 轮换双向列表、按笔记汇总的引用次数和入链 |
| F9 / F10 | 上一个 / 下一个标签 |
| F8 / Ctrl+Enter / Ctrl+单击 | 跟随本地 Markdown 链接、Wiki 链接或脚注，或打开独立图片行的原图 |
| Shift+F8 / 预览中的 `c` | 打开主题和显示设置 |
| `[[` / `#` | 补全笔记名 / 链接中的标题，上下键选择，Tab 确认，Esc 关闭 |
| F11 / F12 或 Alt+左 / 右（macOS 用 Cmd+Option+左 / 右） | 在标签和文内跳转位置之间后退 / 前进 |
| Ctrl+F / F3 / Shift+F3 / Ctrl+L | 查找源码 / 下一处 / 上一处 / 跳转源码行（仅数字，0 到首行，越界到末行） |
| Ctrl+A / Ctrl+Z / Ctrl+Y | 全选 / 撤销 / 重做 |
| Ctrl+C / Ctrl+X / Ctrl+V | 常规操作模式复制选区源码 / 剪切 / 粘贴，预览只允许复制 |
| Ctrl+U / Ctrl+K | 删除到源码行首 / 行尾 |
| Ctrl+Q | 退出，有未保存内容时按 s 保存、d 放弃、Esc 取消 |

同时打开两个以上标签时，窗口顶部显示标签编号和文件名。`*` 表示未保存，`!` 表示磁盘内容发生变化。
单击标签切换，单击 `×` 关闭，滚轮在标签间循环切换。空间不足时标签栏跟随当前标签移动。
窗口小于 24 列或 4 行时隐藏标签栏，仍可用 F9 / F10 切换。

Ctrl+F 按原文区分大小写查找。回车后反色显示当前选区，黄色背景标出其他可见文字匹配。
预览中搜索隐藏的链接地址会标出链接文字。每个标签独立保留查询，Esc 隐藏高亮，
F3 或普通预览的 n 可以继续查找。

文件树按笔记根列出 Markdown 文件，`*` 标记当前笔记，`M` 和 `+` 分别标记修改和新增。
用上下键、j/k 或滚轮选择，左右键或 h/l 收起与展开，Enter 或单击打开。
选中文件时，Enter、右方向键或 `l` 在当前标签打开，`t` 或单击保留原标签并打开新标签。
文件树里连按 `gg` 或按 Home 跳到首项，`G` 或 End 跳到末项。单按 `g` 保留当前选择，其他按键会中断连按。
文件树中按 `c` 打开设置，再按一次取消并返回文件树。按 `q` 和 Ctrl+Q 一样逐份确认未保存的文档。
目标已打开时直接切换。当前标签有草稿、外部冲突、管道输入或仍可放弃的编辑时，
也会保留原标签。普通预览按 Tab 聚焦文件树，再按 Tab 返回。
Home/End 到首尾，PageUp/PageDown 翻页，y 复制完整路径，Shift+Y 复制名称。
在正文或树上滚动不会切走键盘焦点。树中新增笔记及其父目录标绿，修改标黄，两种状态同时存在时优先显示修改。
按 r 切换左右位置，+/- 每次调整两列。文件树最多占窗口的一半，窗口不足 24 列或 3 行时临时隐藏。
Esc、Tab 或 F1 返回正文。正文单击定位，Shift+单击扩展选区。滚轮每格滚动三行，
光标跟随移动。软换行按屏幕行计算。到达首尾后，光标仍可在剩余行中移动。
按住鼠标左键在正文内拖动可正向或反向选择。预览模式也可以拖选，常规模式按 Ctrl+C
复制所选源码，包含选区内隐藏的链接地址。拖动经过任务框或侧栏不会触发单击操作。
拖到正文首行或末行停留约四分之一秒，可连续向上或向下扩选。拖到下方状态栏也会向下滚动。
移回正文中部、移入侧栏或松开左键即可停止。需终端支持鼠标移动报告。
混合模式下，单击已排版的 `[ ]` 或 `[x]` 可以切换任务状态。光标和选区保持原位，
Ctrl+Z 可单独撤销。方框后的空格、软换行缩进和行号不触发切换。只读预览不能修改任务。

终端可能自行接管鼠标组合键。Ctrl+Enter 需要终端单独传递该组合键，无法区分时请使用 F8。
文件树显示 `Files F5` 时请用 F5 手动刷新。

在正文输入 `[[` 后继续输入关键词可筛选笔记，`[[名称#` 列出目标笔记标题，
`[[#` 列出当前笔记标题。补全读取已打开笔记的未保存内容，按 Ctrl+Z 可单独撤销补全。
F8 打开 Wiki 短名称时先找同目录，再找笔记根内的唯一匹配。重名时选择路径，
没有匹配才打开待保存的同目录空笔记。带目录的 Wiki 链接默认从笔记根解析，
`./` 和 `../` 从当前笔记所在目录解析。

在正文打开设置后，方向键或 `j` / `k` 可预览十套真彩色主题。默认的 Terminal 沿用终端配色。
按 Tab 切换到显示设置，上下选择行号、正文宽度、文件树开关、位置、宽度和网络图片，左右调整。
正文宽度为 0 时自动适配。Enter 应用，Esc 或 Ctrl+C 撤销本次调整。
确认设置后，改动过的主题、行号、正文宽度、文件树开关、位置和宽度、搜索预览、公式和表格模式写入 TUI 配置目录下的
`config.toml`。直接打开文件、读取管道或打开没有会话的目录时使用这些默认值。
已有目录会话优先恢复自己的布局。主题、公式和表格模式跨项目共用，未配置的项分别回退到旧版
`theme.txt`、`math.txt` 和 `tables.txt`。

```toml
theme = "solarized_dark"
show_line_numbers = true
text_width = 88
show_file_tree = true
tree_width = 24
tree_position = "right"
search_preview = "full_line"
use_hybrid_by_default = true
mermaid_mode = "auto"
mermaid_layout = "auto"
mermaid_max_height = 24
math_max_height = 24
math_mode = "image"
table_mode = "compact"
```

主题名用小写，空格换成下划线，例如 `github_light`。跟随终端配色用 `terminal`。
树的位置可选 `left`、`right`，搜索预览可选 `snippet`、`full_line`。
正文宽度 `text_width` 取 0 到 10000，0 表示自动适配。树宽 `tree_width` 取 12 到 120。
两项都用不带引号的十进制整数，单位为终端列。网络图片自动加载仅对本次运行生效。
预览中默认按 i 进入混合编辑，按 I 进入源码编辑。将 use_hybrid_by_default 设为 false 可交换两键。
终端中按 Shift+F8 → Tab → 上方向键进入 Diagram layout，再按一次上方向键进入 Mermaid。
左右键选择，Enter 保存，Esc 取消。
`mermaid_layout` 控制字符图排版。默认 `"auto"` 让 Merman 按可用列数选择布局。
可固定为 `"canonical"`（标准）或 `"compact"`（紧凑）。不支持自动布局的图种沿用默认排版。
要在支持图片的终端上查看布局差别，先把 Mermaid 设为 `"text"`，再试一张横向流程图。
终端中的 `mermaid_mode` 默认是 `"auto"`，按终端图形能力选择渲染路径。
设为 `"text"` 时只尝试字符图，设为 `"image"` 时只在启用图形协议时尝试图片。
指定的方式不可用时显示源码。普通图片、公式和命令行导出不受此设置影响。
mermaid_max_height 和 math_max_height 分别限制正文图表和块公式的图片预览行数，默认 24。
可填 0 到 10000 的整数，分别至少按 8 行和 4 行计算。实际高度还受缩略图尺寸限制。
math_mode 也接受 "text"，等同于 "unicode"。
只读取配置文件开头的单行根键，放在任何 `[section]` 之前。文件上限 16 KiB。
已知键重复或取值错误时忽略这份配置，设置仍可临时生效。修正文件后可再次保存。

交互式 TUI 的版本提醒默认关闭。仅在构建时通过 CMake 设置了 `XIE_RELEASE_VERSION`
（三段数字，例如 `1.2.3`）时可用。在 `config.toml` 的根键之后加入以下配置可开启提醒。

```toml
[updates]
check_for_updates = true
```

启动时后台用系统 curl 请求本项目 GitHub 最新发布页的响应头。配置目录下的
`release-check.txt` 记录检查时间和最近读到的稳定版本，24 小时内复用。
正常退出时若有新版，会在终端显示下载链接。退出不会等待请求完成。
设为 `false` 或删除该项即可关闭。开发构建和非交互命令不检查更新。

项目搜索按字面匹配。查询含英文大写字母时区分大小写（`Aa`），否则忽略英文大小写（`aA`）。
单击正文或路径搜索结果可直接打开，效果与选中后按 Enter 相同。
每个文件显示一行，`x2` 表示两次命中，正文结果会显示首处命中的行号和原文。
按 F2 切换摘要和整行预览，两种模式都能用左右键横向查看当前结果。
选中结果时，若路径或行首太长，列表会自动显示首处命中，空间足够时保留路径开头。
手动平移后，该条结果保留平移位置，直到刷新搜索结果。
摘要通常最多显示 80 个 Unicode 码点，保留命中前最多 12 个码点，长查询会完整保留。
也可在 Shift+F8 → Tab → Search preview 设置，偏好随项目会话保存。
每次查询最多保留 16 MiB 整行预览，超出时部分结果显示摘要，底栏标记 `Full (partial)`。
按 Enter 打开文件并选中首处正文匹配，尽量把命中行放在正文区中央。文件树开启时会展开到目标文件。
Esc 保留原选区。搜索使用打开列表时的缓冲内容，
`500+` 表示只列出前 500 个匹配文件，命中总数也只统计这些文件。

其他列表支持输入文字模糊筛选、上下键选择、Enter 确认、Esc 取消。目录标为 `+`，
已打开的文件标为 `=`，有未保存修改时标为 `*`。快速打开先列出已打开的标签，再由后台补充磁盘文件。
文件树和列表在后台建立文件监听。目录、快速打开、项目搜索、关联和 Wiki 补全扫描磁盘时遵循 Git 忽略规则。
已经打开的标签仍可访问。目录列表中新增或未跟踪的笔记显示为绿色，修改过的显示为黄色，
父目录汇总子项状态，修改优先。用左右键进入上级或选中目录，返回上级时保留原目录的选中位置。
打开被忽略的目录作为笔记根时按普通目录浏览。
关联列表要求当前笔记有路径，可按文件名或上下文筛选。`<-` 表示对方引用当前笔记，
`->` 表示当前笔记引用对方。选中入链按 Enter 跳到引用处，汇总视图跳到目标笔记原有位置。
打开关联列表时后台扫描笔记根，已打开的笔记使用当时的未保存内容。扫描期间可筛选、切换视图或取消。
三个关联视图共享本次结果。目录、快速打开和关联列表打开时会监听文件变化，刷新后保留筛选词和仍可定位的选中项。
看到 `Watch limited: F5` 时，文件系统可能不提供完整通知，可按 F5 手动刷新。
WSL 下挂载的 Windows 目录实测会漏报，Linux 原生临时目录可自动刷新。
重新打开时会复用未变化笔记的解析结果，仍会检查目录和文件信息，以识别新增、删除和同名笔记。
非 Vim 预览中可按 `o` 打开大纲、`f` 浏览锚点、`:` 跳转行号。
预览中单击指向本文标题的链接可直接跳转，按住拖选则只选择文字。
`j/k` 移动一屏幕行，`d/u` 移动半页，`gg/G` 到首尾。按 `V` 开始按源码行选择，
再次按 `V` 或 Esc 取消。`y` 复制选区，未选择时用 `yy` 复制当前源码行。
`i/I` 默认分别进入混合和源码编辑。`1` 到 `9` 跳到对应标签，`0` 跳到最后一个，
`gt/gT` 循环前后切换，反引号回到上次访问的标签，`T` 列出已打开标签，`x` 关闭当前标签。
例如从 A 切到 B，按 F11 后退到 A，再按反引号就能回到 B。文内跳转不会改变上次访问的标签。
在两个普通文本或表格标签之间切换时，终端可复用上一份排版。外部重载或更改表格紧凑模式后重新排版，窗口宽度变化时重新换行。
包含图表、图片、表格或代码块的视图仍会在切换时重建。
通过 `T` 打开的列表用 `j/k` 移动，Enter 切换，`x` 关闭选中标签，`T` 取消。
在这个列表中关闭标签后，光标留在同一行，若关闭的是末项则移到上一行。可连续按 `x`，
有未保存修改时仍需确认。按 `T` 返回当前文档，按 Enter 打开高亮项。
按 `/` 后可输入以快捷键开头的路径。其他文字直接开始筛选，Ctrl+Shift+P 打开的列表直接接受筛选文字。
普通预览和文件树中用 `H` 显示或隐藏树，`[` 和 `]` 调窄或调宽两列。
帮助中再按 `?` 返回，设置中再按 `c` 取消。项目搜索中 Ctrl+N/P 选择下一项或上一项。
按 `:` 输入行号或用 Ctrl+L 跳转时，编辑器尽量将目标行放到屏幕中央。
`n/N` 继续当前标签的查找，`q` 退出并按 Ctrl+Q 的规则确认未保存修改。
终端无法区分 Ctrl+Shift+P 与 Ctrl+P 时可用预览中的 T。关闭后台草稿时会先显示该草稿，
按 Esc 取消或确认关闭后返回原标签。

在发送 Esc 前缀的 POSIX 终端中，Meta+B/F 按词移动，Meta+退格/D 向前或向后删词。
macOS 也可用 Option+左右键按词移动。终端能上报 Super 修饰键时，Cmd+左右键到源码行首尾，
Cmd+上下键到文档首尾，Cmd+退格删除至行首。若系统拦截组合键，历史跳转可用 F11/F12。

从普通预览按 `i` 或 `I` 进入编辑后，Esc 打开命令栏，再按 Esc 取消。开头的冒号可省略。
`:w` 保存并继续编辑，`:wq` 保存成功后返回预览，`:q` 在没有本次未保存修改时返回预览。
`:w 新路径` 和 `:wq 新路径` 可以另存，路径可含空格，目标必须是未打开且不存在的新文件。
`:x` 在有修改时保存后返回，干净的普通文件直接返回。标准输入仍需指定保存路径。
`:q!` 放弃本次编辑或最近一次保存之后的修改，保留进入前已有的草稿。
即使撤销到进入编辑之前再输入新内容，`:q!` 也会恢复原草稿、选区和原来的撤销重做记录。
F2 结束这套命令，保留当前修改并正常切换视图。
显式 Vim 模式中的 `:q`、`:q!`、`:wq` 仍作用于标签的关闭。

Windows 版通过系统剪贴板读写 Unicode 文本，复制时将 LF 补成 CRLF，保留已有 CRLF。
复制失败时 Ctrl+X 保留原选区。Linux 和 macOS 版复制时向终端发送 OSC 52，
终端可能禁用或限制写入。Ctrl+V 只会粘贴本次运行中上次复制的内容，粘贴外部内容请用终端自身的粘贴快捷键。
终端可能优先接管 Ctrl+C 或 Ctrl+V。

Windows 下用 `ctest --test-dir build -R "^tui-clipboard" --output-on-failure` 验证剪贴板。
`tui-clipboard-memory` 检查编码，`tui-clipboard-transfer` 在进程内模拟系统占用和写入失败。
`tui-clipboard` 只在新建的私有窗口站进行真实读写，无法创建时跳过，避免覆盖当前剪贴板。

Vim 模式支持基础移动、选择、寄存器编辑、`/` 搜索和 `:w`、`:wq`、`:q`、`:q!`。
Vim Normal 中 Ctrl+O 后退，Ctrl+I 前进，打开文件请用 `:e 路径`。
Vim Insert 或从预览进入的临时混合编辑中，Ctrl+A 和 Ctrl+E 移到源码行首和行尾，
Ctrl+W 删除前一个词。此时用 F1 进入文件树，聚焦树后按 Ctrl+E 可隐藏它。
用 `:new`、`:e 路径`、`:bn`、`:bp` 新建、打开和切换标签。`:q` 遇到未保存修改会拒绝关闭。
启动时可传入多个文件，最后一个为当前标签。切换标签会保留草稿、选区、查找词和撤销记录。
Ctrl+Q 逐份询问，取消时回到原标签，先前选择放弃的草稿仍在，已保存的文件保留写入结果。
正文中会在后台为所有有路径的标签建立文件监听。未修改的文件被外部替换后自动重载，保留滚动位置和选区，
撤销历史从新内容开始。输入提示或列表打开期间，重载推迟到返回正文。
有本地修改、文件被删除或无法读取时，保留内存内容并用 `!` 标记冲突。保存时按 o 覆盖、
r 重载或 Esc 取消。若提示后磁盘又有变化，按 o 会显示 `Changed again`，取消保存和退出，
保留草稿。核对磁盘内容后可再按 Ctrl+S。若状态栏提示 `F5 Check disk`，可用 F5 主动检查。
三种视图都支持 C、Python、JavaScript（含 JSX）、Rust、Go、JSON、Bash、YAML、TOML 围栏代码高亮，
文首闭合的 YAML 和 TOML 元数据也会着色。预览时用边框和 `frontmatter` 标签标出文档头，
宽度足够时显示 YAML 或 TOML。源码模式和混合模式编辑文档头时隐藏边框。
首次打开或修改时先显示普通代码，后台解析完成后自动刷新。
预览中的一至三级标题分别带 █、▌、▎ 标记，续行与标题文字对齐。四至六级标题用字形区分。
围栏代码在两侧留白中显示边框，进入编辑范围后显示原始围栏。可用宽度不超过八列时隐藏边框。
未知语言或超过 1 MiB 的片段保留普通代码样式。默认使用 256 色高亮，切换主题后沿用主题配色。

预览和混合模式下，表格会利用正文两侧的可用空间，按列对齐，长单元格默认自动换行。
只读预览可用 `--tables=compact` 把超出列宽的文字折成省略号，保留 `<br>` 强制换行。
省略号会标出隐藏的选区和搜索命中。有内容被省略时，表格下方会提示按 Enter 展开。
每列至少需要六格（含左右留白），另计竖线。空间不足时整张表折为一行提示。
按 Enter 查看完整表格，用 `$` 移到最右侧，按 q 返回。`--tables=wrap` 恢复自动换行。
Shift+F8 → Tab → Tables 可切换并保存 `config.toml` 的 `table_mode`，启动参数只覆盖本次运行。
混合模式下移入表格会展开整张表的源码。代码块和展开的表格保留源码行，超宽时仅当前块横向跟随光标。

普通预览中，光标在 Markdown 表格内时默认按 `i` 直接打开单元格编辑器，`I` 进入源码模式。
`use_hybrid_by_default = false` 也会交换这两个表格快捷键。
常规混合模式下，光标放在 Markdown 表格中按 Ctrl+R 可编辑单元格。底栏选中当前单元格的源码，
直接输入即可替换，也能用方向键、Home、End、Shift 扩选和 Ctrl+V 粘贴单行文字。
Tab / Shift+Tab 切换前后单元格，上下键切换行并跳过对齐分隔行。切换单元格时更新草稿预览。
Enter 提交整张表的修改，Esc 放弃草稿。返回正文后按一次 Ctrl+Z 可撤销整组修改。
需要文字竖线时用 `\|`，换行用 `<br>`。各行列数一致时，`Ctrl+N` 在下方插行，`Ctrl+D` 删除当前数据行，
`Ctrl+G` 在右侧插列，`Ctrl+K` 删除当前列，`Ctrl+L` 在左对齐、居中、右对齐之间循环。
表头和最后一列不能删除。HTML 表格请直接修改源码。

启用 Merman 后，语言名为 `mermaid` 的围栏代码块在预览中显示图表。混合模式下进入图表可编辑原文，
离开后后台重新绘制。支持流程图、时序图、状态图、类图、ER 图、思维导图、甘特图、饼图、
Git 分支图和时间线等。Kitty、Sixel 和 iTerm2 模式优先渲染 PNG，失败时尝试字符图。普通终端优先使用字符图，
遇到字符接口不支持的类型（如桑基图、雷达图）会用彩色半块字符显示 PNG 缩略图。
可用 `XIE_FONT` 和 `XIE_SYMBOL_FONT` 指定主字体和符号字体文件。Windows 默认尝试微软雅黑
和 Segoe UI Symbol。未链接 Merman、渲染失败或超限时保留源码，状态栏提示 `Mermaid source`。
Mermaid、图片和图形公式共用 32 个缓存位置。切换标签或返回预览时，正文和输出协议相同的
Mermaid 图表可复用已完成的结果。当前文档优先，空间不足时先淘汰其他文档中最久未用的图表。
同一文档中有超过 32 个不同对象时，优先加载光标附近的图表、图片和公式。
远处内容可能暂时显示源码或文字公式。移回时自动恢复图表、公式和本地图片。
图表输入和字符输出各限 1 MiB，字符图最多 8192 行。
PNG 输出沿用本地图片的大小和像素上限。
图中各行按比例映射到源码字符位置，复制得到 Markdown 原文。

在单独一行写 `![示例](images/example.png)` 或 `![[images/example.png]]` 可预览
相对笔记路径的本地 PNG、JPEG、BMP。图片在后台加载，单文件最多 32 MiB，单边最多
8192 像素，面积最多 16777216 像素。缓存缩略图最长边不超过 512 像素。
修改图片后可按 F5 重新读取。读取失败会显示原文和 `Image failed`。
网络图片默认保留原文。只读预览移到对应行按 Enter 加载或重试，出现图像后再按 Enter 全屏查看。
手动加载的网络图片优先于排队中的自动任务。切换到源码或缓存被替换后，若只显示地址，
需要再按一次 Enter 才会重新下载。
Shift+F8 → Tab → Remote images 可切换到自动加载，按 Enter 生效，Esc 取消。
网络设置仅对本次运行有效，支持 `XIE_REMOTE_IMAGES=auto`，下载限制与桌面端相同。

默认用彩色半块字符显示。在 `TERM=xterm-kitty` 且未检测到 tmux 或 screen 时自动使用
Kitty 图形协议。直接运行在 `TERM=xterm-sixel` 时使用 Sixel，`TERM_PROGRAM` 为 `iTerm.app` 或 `WezTerm` 时使用 iTerm2 内联 PNG。
其他 POSIX 终端启动时会查询直接传输 RGB 图像的能力，收到成功回复后自动切换。
未设置 TERM、dumb、Linux 控制台、tmux 和 screen 跳过查询。Windows 控制台只做环境判断。
自动模式检测到 TMUX、STY，或 TERM 以 tmux、screen 开头时，优先使用字符显示，
即使 TERM_PROGRAM 仍显示 WezTerm 或 iTerm.app。图片或图表可见时，底栏提示
`tmux: text` 或 `screen: text`。当前文档的 Mermaid 图表在后台渲染时，底栏提示 `Rendering Mermaid`。
可用 `--graphics=kitty`、`--graphics=sixel`、`--graphics=iterm` 或 `--graphics=text` 指定输出方式并跳过查询。
Sixel 使用 64 色，终端未报告像素尺寸时按每格 8×16 像素估算，图片可能与正文错位。
iTerm2 和 Sixel 每帧重发可见区域，较慢的远程连接可选字符模式。
若终端不支持该协议或复用器过滤了控制序列，请切回字符显示。

只读预览中按 Enter 可全屏查看光标所在的图表或图片，否则打开首个可见的表格、图表或图片。
在正文或全屏图片中按 F8，可用系统默认应用打开原图。Windows 使用文件关联，
macOS 使用 `/usr/bin/open`，Linux 需要 `/usr/bin/xdg-open` 和可用的桌面会话。
本地原图须为带匹配文件签名的 PNG、JPEG 或 BMP，网络图片交给默认浏览器。
表格按内容自然宽度显示。若固定表头后放不下一行正文，表头会随正文一起滚动。
左右键横移一格，按住 Shift 横移十格。全屏表格中，Shift+滚轮跳到上一列或下一列。
默认 wrap 模式下 h/l 跳列，H/L 横移半个窗口。compact 模式下 h/l 横移一格，H/L 横移十格。
单击表格外的空白或底栏即可返回。宽表在预览状态栏提示 Enter Full table。
图片和图表中 h/l 横移一格，H/L 横移十格，Shift+滚轮横移三格。
上下键或 j/k 逐行滚动，d/u 或 PageDown/PageUp 移动半页，滚轮上下移动。
0 和 $ 到最左和最右，gg 回左上角，G 到底部。
Esc、q 或 Enter 返回原文，期间的外部文件更新会在返回后处理。

在 Shift+F8 → Tab → Math 中用左右键选择公式模式，Enter 保存到 `config.toml` 的 `math_mode`，Esc 取消。
也可以在启动时用以下选项临时覆盖，不影响普通图片和 Mermaid。

| 选项 | 公式显示 |
| --- | --- |
| `--math=auto`（默认） | 图形可用时绘制独立和行内公式 |
| `--math=image` | 只绘制独立的 `$$...$$` 公式和数学围栏，行内公式保持文字 |
| `--math=unicode` | 使用 Unicode 排版，无法转换时显示源码 |

独立的 `$$...$$` 公式在预览时用边框标出范围，空间足够时显示 `math`。
强制图片模式无法绘图时，边框或状态栏会提示原因。进入源码编辑后边框消失。

绘制公式图片需要启用 RaTeX 和 Kitty、Sixel 或 iTerm2 图形输出。独立公式可按 Enter
全屏查看。正文和表格中的行内公式沿用文字占用的列数。全屏表格也显示图形公式。
公式跨软换行、与正文选区相交或被水平滚动裁切时保留文字显示。
图形公式使用白底，以便在深色终端阅读。加载字体或排版失败时仍可查看 Unicode 结果或源码。

终端预览和混合模式支持用 Unicode 显示常用数学符号。用 `$...$` 写行内公式，`$$...$$` 写独立公式，
也可把两端的 `$$` 单独放在一行。支持希腊字母、常用上下标、分数、根号、求和、积分和极限等。
例如 `$x_1^2 + \alpha$` 显示为 x₁² + α。独立的 `$$\frac{a^2}{b_1}$$` 在宽度足够时上下排列，
行内分数使用括号和斜线。混合模式进入公式所在编辑范围后显示源码。
文字模式会将 `$\mathbb{R}$` 显示为 ℝ，将 `$\mathbf{A}+\boldsymbol{\alpha}$` 显示为 𝐀+𝛂。
拉丁字母支持 `\mathbb`、`\mathbf`、`\mathit`、`\mathcal`、`\mathscr`、`\mathfrak`、`\mathsf` 和 `\mathtt`。
希腊字母支持粗体和斜体，`\bm` 与 `\boldsymbol` 均按粗体处理。用 `\mathrm{...}` 恢复普通字形。
实际显示取决于终端字体是否包含这些 Unicode 字符。
矩阵可用 `matrix`、`pmatrix`、`bmatrix`、`Bmatrix`、`vmatrix` 或 `Vmatrix`。
独立公式中用 `&` 分列、`\\` 分行。终端按字符宽度对齐各列，宽矩阵随光标横移。
行内矩阵用逗号分列、分号分行。例如 `$\begin{pmatrix}1&2\\3&4\end{pmatrix}$` 显示为 `(1, 2; 3, 4)`。
还支持 `cases` 分段、`aligned` 和 `gathered` 多行排版，以及单个字符的 `\vec`、`\hat`、`\bar`。

文字模式还支持 `smallmatrix`、`split`、`align`、`gather`、`alignedat` 和 `alignat`。
`align`、`gather`、`alignat` 可以加星号，均不生成公式编号。`alignedat` 与 `alignat`
在环境名后用 `{2}` 这样的参数指定对齐列对数，列对之间不会自动添加空格。
每个逻辑行的单元格须写在同一源码行内。单元格内可继续嵌套最多八层环境，内层采用行内矩阵的紧凑显示。
例如 `$$\begin{cases}\begin{pmatrix}1&2\\3&4\end{pmatrix}&x>0\\0&x=0\end{cases}$$`
的第一行会显示矩阵 `(1, 2; 3, 4)` 和条件 `x>0`。暂不支持跨行参数。

终端、桌面和网页端都支持文档内数学宏。Unicode 排版与 RaTeX 图片共用同一套定义。
修改定义后，引用它的公式会随重新排版更新。在代码围栏外单独写一行定义，例如

```tex
\newcommand{\pair}[2]{(#1,#2)}
```

将上面的定义行复制到围栏外，再在同一文档中写 `$\pair{x}{y}$` 即可显示 `(x,y)`。定义行可放在调用之后。
只含有效 `\newcommand` 定义的 TeX 围栏保留为代码示例，里面的定义不会在正文生效。
宏名只用英文字母，最多 9 个参数。第一个参数可设默认值，其余参数用花括号包围。
例如定义 `\newcommand{\power}[2][2]{#2^#1}` 后，`$\power{x}$` 显示平方，`$\power[3]{x}$` 显示立方。
显式写 `[]` 会传入空值。允许嵌套调用，同名定义取第一个。
不支持跨行定义或外部宏包。缺少必选参数、方括号未闭合、递归或展开超限时保留公式源码。
终端出现 `Math source` 表示当前可见公式有未能转换的部分，保留源码。

POSIX 终端支持括号粘贴，一次粘贴可整体撤销。

已在 Windows ConPTY 和 Ubuntu WSL 的伪终端测试。另在 Xvfb 中用 xterm 407（Sixel）、
Kitty 0.45.0 和 WezTerm 20240203（iTerm2 内联图片协议）核对过中文换行、选区、流程图和公式。
Kitty 和 WezTerm 可自动识别，滚动离开图片再返回时能恢复显示。尚未在 macOS 的 iTerm2 应用中验证。
中文宽度按码点估算。
真实输入法、不同终端字体、macOS 和大文档性能尚未验收。

新版本的功能范围与交付阶段见 [设计索引](docs/design/README.md)。开发约束、检查命令和评审流程见
[AGENTS.md](AGENTS.md)。
