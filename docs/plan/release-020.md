# v0.2.0 记录

- [x] 对照固定版 markdown-reader 的 src/app/mod.rs、key_handlers.rs 与 src/config.rs。树滚轮均按三行移动，点树目录切换展开，标签栏及标签列表支持单击。补齐终端正文与路径搜索单击确认。xie 通过 tabs_reference 或 tabs_open 复用已开标签。项目会话按根目录恢复，跳过不可用路径，另保存选区与模式。显式文件启动保持临时会话。新增 Mermaid 设置的保存和取消，仍使用 Merman 单一文本后端。
- [ ] 分端验证输入法、剪贴板及高 DPI。Linux WSL 定向回归 25/25。对 Linux x64 发行包另用 Xvfb 144/192 DPI 执行编辑与坐标检查。Windows 发行包验证 150% 和 200% 输入区域与鼠标换算。[本版 Windows CI](https://github.com/Coh1e/www-editor/actions/runs/50588714709/job/156097679725) 三项剪贴板测试实际通过。本机隔离窗口站不可用。真实候选框、跨屏缩放和 iTerm2 留待有实机时验收。
- [x] 复现随包 README 的预览降级。v0.1.0 的行索引 1080 对应只含 `\newcommand` 的 TeX 示例。已改用共享宏解析规则识别定义并保留代码，普通图形、混合内容与错误路径各自回归。
- [ ] 优化冷启动和大文件首次编辑。Windows Release 删除未用节与符号，首轮投影预留行数组，10 MB 首次编辑和内存改善，冷启动及 1 MB 预算仍不达标。见 §7.1。
- [x] 按 M8 复跑长测、回归及资源检查。[常规 CI](https://github.com/Coh1e/www-editor/actions/runs/50588714709)和[六平台构建](https://github.com/Coh1e/www-editor/actions/runs/50588714753)通过。发布后匿名下载六个应用包与 SHA256SUMS，Windows 首次传输超时后重试成功，七份文件摘要全部匹配。Windows 包打开 README 后不再误报，Chrome Headless Shell 打开 Web 包可见中文、任务框与表格。

## v0.2.0 验收数据

Windows 完整 check.ps1 通过，本地 CTest 45 项通过、隔离剪贴板 1 项跳过。下列长测均为 600 秒，Windows 按 CMake 目标的相同程序和参数执行，Linux 使用 tui-fuzz-10m。

| 路径 | 完成量 | 资源 |
| --- | --- | --- |
| Windows Core | 45,463,297 次编辑、710,365 次索引重建 | 私有内存峰值 8.0 MB，句柄 63 → 63 |
| Windows TUI | 15,303,552 次编辑、79,712 次索引比较 | 598 次采样，峰值 2,805,760 字节，句柄 108 → 108 |
| Windows 无头 IME | 2,465,692 轮，1,231,575 次提交、1,234,117 次取消 | 私有内存峰值 20.5 MB，句柄 145 → 151 |
| Linux TUI | 21,027,504 次编辑、109,536 次索引比较 | 598 次采样，峰值 8,032,256 字节，文件描述符 3 → 3 |
