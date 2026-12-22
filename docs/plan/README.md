# www-editor 功能并集与验收进度

## www-editor 迁移

以 [Web 优先的目标](../design/README.md) 和[能力清单](markdown.md)为准。旧版本的验收记录作为比对依据。

- [x] 对照旧前端，保留网页编辑功能和原生库接口。终端专用交互不再提供。
- [x] 验证混合编辑、文档头、跨段替换、撤销、表格和 Wiki 补全。快速重开笔记窗口时忽略上一轮延迟的关闭事件。
- [x] 两个入口和保存通过 Chrome、Edge 回归。Windows 系统拼音选词、取消与退格、授权写回和从磁盘重开通过。Linux Chrome 通过 GTK Unicode 输入、退格和取消，未测 Linux 拼音候选。
- [x] 核对文档工具、跨标签寄存器、命名写入、查找和导航、离线会话恢复。Windows 含 SDL 宿主构建 CTest 27/27，基础原生构建 8/8，Emscripten 核心 6/6。桌面标签筛选对完整路径做模糊匹配，macOS runner 目录也能匹配 UNTITLED。Windows SDL 在普通目录和模拟 runner 路径下均通过 desktop-tabs。[e14d470 原生 CI](https://github.com/Coh1e/www-editor/actions/runs/50965459991)中 macOS Intel 和 ARM 各通过 26/26，Windows 通过 27/27，三者均覆盖 desktop-tabs。
- [x] 移除 TUI 和 CLI 入口，仓库改为 Coh1e/www-editor。组合站点、离线重启、便携 EXE 和 ZIP 验证通过。EXE 服务实测 /editor/ 返回 200，/xie/ 返回 404。[www-explorer v0.6.0](https://github.com/Coh1e/www-explorer/releases/tag/v0.6.0) 已集成 `f536e60` 并上线。官网和正式便携版均通过中文文件名、Frontmatter、编辑与预览切换、保存重开和公式渲染验收。
  - Explorer 的 `EDITOR_SHA` 已更新为 `e14d4707e12f0804c8fda2a8a8e87fe3079dcd92`。[main 组合 CI 第 2 次运行](https://github.com/Coh1e/www-explorer/actions/runs/50963267021/attempts/2)确认检出该提交，Web 构建、两组 CTest（3/3、4/4）、浏览器联调、Windows 便携版测试及 EXE、ZIP 校验均通过。发布步骤已跳过，线上仍为 v0.6.0。

## 历史版本
[v0.3.0](https://github.com/Coh1e/www-editor/releases/tag/v0.3.0) 为预发行版，标签指向 626da72。按用户决定保留 [v0.2.0](https://github.com/Coh1e/www-editor/releases/tag/v0.2.0) 为 Latest。仍需实机验收。

## Explorer 独立阅读入口

- [x] 构建只读 WASM 阅读器，支持 GitHub 风格渲染和只读源码切换。
- [x] 验证同源新标签页交接、当前目录内的图片与链接、越界授权和离线使用。Edge 已验证相对链接和图片、越界提示、重启后离线渲染及中英切换。

## v0.3.0 后续

- [x] 复核功能并集并补齐滚轮焦点、文件树状态色和 Mermaid 字符图布局，详见[功能对照](comparison.md)及第 1 项。WSL Linux 26/26，WASM Node 22/22，Windows 完整门禁含 30 秒 fuzz 通过，三种协议各 34 图通过。
- Windows 链接 WASM 时 ConPTY 一次未等到 bottom，单跑连续 3 次通过。另有一次启动 0.05 秒无诊断退出，发现有按 PID 命名的遗留目录，未能追溯当次 PID。测试改为原子创建独立目录，重名时换后缀并保留旧数据，其他错误打印路径与错误码。

- [x] 修复浏览器 IndexedDB 检查偶发提前结束。旧探针在 Chrome 虚拟时间截止时读标题，曾读到 restoring。缩短虚拟预算可复现，原预算本机 5 轮未复现。现在使用 SDK emrun 接收事务完成回调，跨进程核对提交、恢复和写入冲突。反转正文比较后明确拒绝 restore mismatch。并行链接时一次浏览器启动超时，分开后完整 Chrome 连续 5 轮通过。
- [x] 浏览器增加“下载”和 Ctrl+Shift+M，独立于 Ctrl+S 和库内另存。Node 测试覆盖未保存草稿、预览、选区和重复按键。Chrome for Testing 159 连续 5 轮实际下载计划.md 并比对 UTF-8 BOM、中文、Emoji 和 CRLF。Chrome Headless Shell 没有在指定目录落盘，下载检查使用完整版 Chrome。 使用校验过的 xie-render-v1 正式包后 WASM CTest 22/22。增加阶段诊断后又通过两轮跨进程存储和下载，以及 IME DOM 检查。
- [ ] 实机由用户执行，见[浏览器验收 B1 至 B4](manual/browser.md)。旧版 v0.3.0 和 755087f 的测试包不含下载功能。

## 待办与恢复顺序

1. [x] **逐项核对功能并集。** 对照 9bb3c72 的 README、action.rs、app、config.rs、state.rs、mermaid.rs 和 SPEC §1 至 §6。实现与平台范围见[功能对照](comparison.md)。
   - 文件树与正文的滚轮不再接管键盘焦点。PTY 交叉滚动后检查 F1，desktop-tree 检查分数滚动和焦点。树节点及祖先按仓库状态着色，保留 M/+。参考版单击文件复用当前标签，xie 按 §4 保留原标签，Enter/l/右方向键复用干净标签。
   - 对照 app/search.rs 和 file_ops.rs。路径命中切换或新开，不重置已开文件的光标。正文命中定位并展开祖先。会话保存标签、活动项、滚动位置，另存选区和视图。已有测试覆盖重复打开、无效路径和跨进程恢复。
   - 图表文本布局加入设置、配置持久化和缓存匹配。横向流程图验证宽窄窗口和强制布局的实际文本，状态图验证不接受自动布局时的回退。TUI 的布局选项不影响 SDL、WASM 或导出。
2. [ ] **复核平台边界。** 按 [W 组](manual/windows.md)和 [M 组](manual/macos.md)验证 Windows Terminal 与 iTerm2。自动测试没有观察真实键盘、系统输入法候选框和物理显示。
3. [ ] **单独验收 GUI 与 WASM。** 按 [D 组](manual/desktop.md)和 [B 组](manual/browser.md)检查原生桌面与浏览器。网页笔记库另存与下载到本机是两个不同操作。
4. [x] **Windows TUI 启动和首次编辑。** 本轮样本达到 SPEC §7.1 对应预算。10 MB 标签切换与相对链接提交 P95 为 0.544/0.467 ms，1 MB Wiki 跳转 4.700 ms。保留终端接收与物理显示的区别，后者仍需实机。
5. [ ] **完成 M8 实机验收。** 按第 2、3 项补实机验证。755087f 通过 Windows Core、TUI、无头 IME 和 Linux TUI 各 10 分钟长测。Windows Core 完成 34,677,377 次编辑与 541,835 次索引重建，句柄 63 → 63。TUI 10,430,880 次编辑、54,336 次索引比较，句柄 79 → 79。无头 IME 1,949,842 轮，句柄 145 → 151。Linux TUI 20,829,648 次编辑，108,512 次索引比较，文件描述符 3 → 3。
   - [x] 755087f 修复 macOS 首次磁盘快照可早于 FSEvents 流启动的竞态。见 SPEC §4 中的目录注册说明和 [Intel 运行日志](https://github.com/Coh1e/www-editor/actions/runs/50602684164/job/156140964664)。对照组确认启动函数先返回，测试通过信号量控制创建流的时机，验证通知后立即改写。watch-start 和 desktop-watch 各 10 次连续通过，常规套件再各通过 1 次。Apple Silicon 与 [Intel 完整版打包测试](https://github.com/Coh1e/www-editor/actions/runs/50602705288/job/156141059942) 通过。v0.3.0 旧日志只记录 3.09 秒，不能倒推出具体丢失的事件。
   - [x] 独立修复 desktop-watch 的路径干扰。旧查询 keep 会模糊匹配完整路径，工作目录 k-e-e-p、keep 和 watch-packages 失败，k-e-e-x 通过。改用正文专属查询后四个目录均通过，Windows 与 Linux 在固定的 watch-keep 目录各连续通过 5 次。后续若失败，先按断言阶段和等待行号区分过滤与通知。
   - 755087f 的六平台测试包包含文件监视修复。原 WASM 测试的 [重跑记录](https://github.com/Coh1e/www-editor/actions/runs/50602705288/job/156143477992) 保留作对照，新的存储检查见[浏览器验收](manual/browser.md)。
6. [ ] 逐条复核验收证据后再判断目标是否完成。剩余问题和未验证项继续保留在本文件。

## 范围与验收资料

- [v0.3.0 记录](release-030.md)
- [v0.2.0 记录](release-020.md)
- [v0.1.0 下载与发行基线](release-010.md)
- [目标与范围](scope.md)
- [已交付](delivered.md)
- [恢复基线与验证证据](recovery.md)
- [功能对照与本轮验证](comparison.md)
- [实机验收清单](manual/README.md)
- [常用入口](references.md)
