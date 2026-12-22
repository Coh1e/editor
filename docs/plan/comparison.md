# 功能对照与本轮验证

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
| 预编译依赖 | [1b22f16 六平台复测](https://github.com/Coh1e/www-editor/actions/runs/50560078338) 全通过。renderers.yml 设 reuse_release=true、publish=false，跳过 Rust 生产与发布。 | 新增 Mermaid 模式在此提交之后，验收证据分开记录。 |

- [x] 复测 Unicode 章节和文本导出。Windows 两个命令行入口、WSL Linux 9/9 项及上述六个平台通过。WASM 用 Node 和标准输入，浏览器另验 DOM 和 IndexedDB。
- [x] 复测索引与保存异常。Windows 通过 tui-index-bench，第三轮 10000 条目 28.70 ms，冲突与撤销见上表。
- [ ] 真实系统剪贴板。Windows 私有窗口站创建失败，具名错误 5、自动命名错误 183。内存和传输测试通过，未修改用户剪贴板。
- [ ] 启动仍超标。并行长测时 Windows 重链后短文 CreateProcess 1554.04 ms，1 MB 常规和提前输入分别为 62.71 和 55.55 ms。详见 SPEC §7.1。

## 稳定性记录

应用代码 d641ea8 之后只改发行脚本和文档。Windows 再次执行三项 600 秒测试，均按 CMake 目标的命令直接运行，退出码均为 0。

| 路径 | 核对量 | 资源 |
| --- | --- | --- |
| Core | 41,582,081 次编辑、649,721 次索引重建 | 私有内存峰值 7.6 MB，句柄 63 → 63 |
| TUI | 14,517,552 次编辑、75,616 次索引比较 | 598 次采样，私有内存峰值 2,818,048 字节，句柄 108 → 108 |
| 无头 IME | 2,299,570 轮，含 1,151,075 次提交和 1,148,495 次取消 | 私有内存峰值 20.7 MB，句柄 145 → 151 |

WSL Linux 的 tui-fuzz-10m 通过，19,847,280 次编辑、103,392 次索引比较，文件描述符保持 4。Windows 长测结束后单独测 1 MB 启动到首键提交，三轮分别为 64.15、50.92、59.71 ms，仍高于 50 ms。

增加 mermaid_mode 后 Windows 完整 check.ps1 通过，CTest 44 项通过，1 项剪贴板隔离测试跳过。三种协议各 34 种图表通过。WSL Linux 9/9 项通过。

[1b22f16 常规 CI](https://github.com/Coh1e/www-editor/actions/runs/50560077756) 通过。Windows 首轮 600 秒验收中，Core 做了 40,325,825 次编辑、630,092 次索引重建，私有内存峰值 8.0 MB，句柄 63 → 63。TUI 做了 14,788,320 次编辑、77,024 次索引比较，598 次采样中句柄保持 108。无头 IME 完成 2,282,164 轮，私有内存峰值 21.7 MB，句柄 146 → 152。该轮早于 mermaid_mode。

同一 build 目录不要并发启动多个 CMake 配置。首次并行启动导致两个目标配置冲突、查询头文件重复生成。已串行重跑 preset 恢复，首轮 Core 和 TUI 用目标对应程序及相同参数重跑成功。
