# v0.3.0 记录

- [x] Windows MinGW 完整版按需加载两组依赖。重链后首次短文编辑 886.86 → 85.06 ms，1 MB 三次 40.94/44.27/40.21 ms，10 MB 两次 89.82/84.18 ms。并发索引 200 键提交 P95 4.65 ms。阶段耗时、资源与渲染对照见 SPEC §7.1。
- [x] Windows 完整门禁通过。CTest 47 通过，独立窗口站剪贴板跳过。[常规 CI](https://github.com/Coh1e/www-editor/actions/runs/50599182052/job/156130004642) 三项剪贴板均通过。三种图形协议各 34 张图表通过，关闭按需加载的静态版也通过导出。Linux WSL 25/25。
- [x] [六平台应用包](https://github.com/Coh1e/www-editor/actions/runs/50599182609) 通过。macOS Intel 的 desktop-watch 首次约 3 秒后失败，日志未定位断言，同一提交重跑通过，保留为待复核项。解压后验证 Windows 150%/200% 坐标和渲染导出、Linux x64 Xvfb 144/192 DPI、Chrome Headless 中文首屏。CI 覆盖浏览器输入和 IndexedDB。
- [x] 按用户最新要求仅发布预发行版。GitHub 七个资产摘要和公开下载均逐个比对通过。六个应用压缩包另核对了包内文件与各自的 SHA-256。未改动 xie-render-v1。
