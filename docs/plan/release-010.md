# v0.1.0 下载与发行基线

- [x] 确认现有 xie-render-v1 仅包含渲染库，保留不变。应用使用独立版本 v0.1.0。
- [x] 复用已发布依赖，打包原生桌面、终端、命令行阅读器及浏览器单文件，附带字体、许可和 README。Windows x64、Linux x64 本地解压后已验证命令行和桌面图形，Web 压缩包校验通过。
- [x] master 提交 [7e4507c](https://github.com/Coh1e/www-editor/commit/7e4507cc4aafe09c9c86f716f4117b094cde68dc) 的[常规检查](https://github.com/Coh1e/www-editor/actions/runs/50562419062)和[应用构建](https://github.com/Coh1e/www-editor/actions/runs/50562419861)均通过。应用构建参数为 `reuse_release=true`、`publish=false`、`app_version=0.1.0`，渲染库发布任务跳过。
- [x] v0.1.0 标签指向 7e4507c，已设为 Latest。Windows x64、macOS Intel 和 Apple Silicon、Linux x64 和 ARM64、Web 共六份应用包与 [SHA256SUMS](https://github.com/Coh1e/www-editor/releases/download/v0.1.0/SHA256SUMS) 已逐个比对 GitHub 草稿摘要，发布后不带凭据重新下载，七份文件与本地逐字节摘要一致。各包均含 README 与许可。

Windows 发行包在仅有系统 PATH 的环境通过命令行中文章节提取。SDL 无头截图确认中文流程图和公式可显示。打开 README 时底栏出现过 Preview unavailable，具体触发内容待查。Web 包的 xie.html 用 Chrome Headless Shell 直接打开，首次截取过早得到空白帧，延长等待后确认中文、任务框与表格。签名、公证、真实高 DPI、输入法及系统剪贴板不在已通过范围内。
