# 恢复基线与验证证据

仓库为 `Coh1e/www-editor`，分支 `master`。写入本文件前本地 HEAD 与 origin/master 均为 `8cb841e69dfcd0cc7403c95ce35a3702fb7883bd`，工作区干净，没有待保存的功能改动。其后的收尾提交仅新增本文件。恢复时先执行 `git status --short --branch`、`git log -5 --oneline` 和 `git log -1 -- docs/plan`，以实际仓库为准。构建缓存、临时截图和日志在本地 build 下，不属于交付源码。

| 提交或环境 | 已验证范围 |
|---|---|
| `8e9ac6d` 发布标签 | [应用 CI](https://github.com/Coh1e/www-editor/actions/runs/50183517152) 和 [发布工作流](https://github.com/Coh1e/www-editor/actions/runs/50183534486) 通过。六平台消费端、汇总校验、公开匿名下载、离线缓存复用通过。后续应用改动未重发依赖库。 |
| `c4b3d8a` | [发布说明及检查](https://github.com/Coh1e/www-editor/actions/runs/50188033784) 通过。 |
| `d798802` | [章节提取 CI](https://github.com/Coh1e/www-editor/actions/runs/50190143648) 通过。两个原生入口核对 Unicode 标题、实体、子节和 CRLF。 |
| `8cb841e` | [Windows 和两种 Mac 的 CI](https://github.com/Coh1e/www-editor/actions/runs/50192380383) 通过。Windows 本地完整版两个导出入口及无渲染库的基础版阅读器通过。无 Rust 的 WASM 构建 21/21 项通过，Node 另实测标准输入文本导出。 |
| 终端与浏览器 | WSL Xvfb 下核对 xterm 407、Kitty 0.45.0、WezTerm 的中文、图表、公式和缩放。Kitty 和 WezTerm 另核对滚动与返回。Chrome Headless Shell 验证过 IME DOM 和 IndexedDB 跨进程恢复。具体环境和局限见 SPEC §5、§7、§8。 |
