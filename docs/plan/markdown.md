# www-editor 能力与验收清单

旧版基线沿用[功能对照](comparison.md)、[桌面用例](manual/desktop.md)和[浏览器用例](manual/browser.md)。Win32 归档对照 legacy-gui，SDL3 与 TUI 对照迁移前的 d84ff0d。下表只记录新入口，不把旧版通过记录带入新版本。

| 迁移项 | 来源与新位置 | 验收场景 | 当前证据 |
| --- | --- | --- | --- |
| 文本和编码 | edit、fileio → C 会话 | 空文件、拒绝 NUL、中文和 Emoji 字节边界、BOM 和 CRLF 连续保存 | 原生与 WASM test_session |
| 分块与输入 | blocks、view → C 分块和网页输入框 | 段落展开、跨段替换、组合期间不重排、光标映射 | Chrome 和 Edge 通过跨段替换及撤销，Windows 系统拼音、Linux GTK Unicode 输入通过 |
| 撤销、缩进、任务 | edit → C 会话 | 勾选后撤销、输入后重做、多行缩进一次撤销 | Chrome 与 test_session |
| 模式和目录 | Web 阅读器 → 网页 | 混合、源码和只读往返，目录、字号、换行、音频底栏、相对链接和图片 | Chrome、Edge 组合测试通过目录、音频栏、图片、链接、模式、字号和换行 |
| 本地文件与草稿 | browser_store、session → 网页 | 同源交接、独立打开、写回、拒绝权限、下载副本、外部冲突、重开恢复 | 临时目录和下载 Blob 已测，已验下载落盘，Windows Edge 实机授权写回重开通过 |
| 标签与会话 | desktop-tabs、desktop-session → 网页和独立 C 会话 | 切换后各自保留视图、滚动、选区、草稿、历史，关闭有修改的标签时警告 | Chrome、Edge 离线重启恢复多标签、活动选区及磁盘正文，撤销历史仅保存在当前进程 |
| 查找和导航 | search、desktop-outline → 核心和网页 | 正反查找、替换、行号与锚点跳转、返回原位置 | Chrome、Edge 已验反查、替换、撤销、行号跳转和返回。锚点定位由 test_reader 核对 |
| 表格 | desktop-table、tui/table → 核心和网页 | 单元格修改、增删行列、取消不改文档，提交后一次撤销 | Chrome 已验整表提交和撤销，转义竖线与代码退回源码 |
| Vim 和临时编辑 | vim、tui/main → 核心和网页 | 模式、寄存器、搜索、命令、预览临时编辑取消后恢复原选区和撤销分支 | test_session 覆盖寄存器转移及重做分支。Chrome、Edge 覆盖可视复制粘贴、临时编辑取消、行号、标签切换、打开和具名保存退出 |
| 项目与知识关联 | desktop-tree、completion、relations → 核心和网页 | 授权目录内文件树、操作与检索、Wiki 补全、入链、双向导航和局部关联图 | Chrome 已验目录列表、Wiki 别名、越界拒绝和入链。已加入路径消歧和局部关联图，待完整比对 |
| 扩展预览与设置 | desktop-formula、desktop-diagram、desktop-image → 网页 | 对照公式、Mermaid、图片、主题、渲染选项和设置恢复 | 增强构建已验公式、Mermaid、主题、渲染开关和离线重启 |
| 无界面处理 | reader、check_links、export → 便携库 | 以旧版 check_links.cmake、export.cmake 的样本比对链接、章节和 HTML | 两端 test_reader 通过锚点与宿主解析回调、章节、HTML；test_markdown_tools 验证相对子目录、编码链接、重复标题、缺失目标、Unicode 章节与 HTML 转义 |

终端键盘协议、终端图片协议和窗口启动机制随前端移除。保留其承载的编辑语义。浏览器截获的快捷键需有可操作的替代入口。删除旧实现前须补全未验项，特别是跨平台输入法、离线重启和旧站点缓存升级。
