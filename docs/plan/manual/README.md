# 实机验收清单

本轮使用 [898ca7f](https://github.com/Coh1e/www-editor/commit/898ca7f60f8280583c3a75cb5a3013c79bb272cc) 的[六平台测试包](https://github.com/Coh1e/www-editor/actions/runs/50611602640)。文件名中的 `0.0.0` 是测试标识。旧版 v0.3.0 缺少后续修复和浏览器下载功能。

| 平台 | GitHub Actions | 本机已核验 SHA-256 | 验收项 |
| --- | --- | --- | --- |
| Windows x64 | [下载](https://github.com/Coh1e/www-editor/actions/runs/50611602640/artifacts/17359679042) | `build/audit-packages/app-x86_64-pc-windows-gnu/xie-0.0.0-windows-x64.zip` | W1–W3、D1–D3 |
| macOS Intel | [下载](https://github.com/Coh1e/www-editor/actions/runs/50611602640/artifacts/17359978578) | `build/audit-packages/app-x86_64-apple-darwin/xie-0.0.0-macos-x64.tar.gz` | M1–M2、D1–D3 |
| macOS Apple Silicon | [下载](https://github.com/Coh1e/www-editor/actions/runs/50611602640/artifacts/17359858820) | `build/audit-packages/app-aarch64-apple-darwin/xie-0.0.0-macos-arm64.tar.gz` | M1–M2、D1–D3 |
| Linux x64 | [下载](https://github.com/Coh1e/www-editor/actions/runs/50611602640/artifacts/17359834583) | `build/audit-packages/app-x86_64-unknown-linux-gnu/xie-0.0.0-linux-x64.tar.gz` | D1–D3 |
| Linux ARM64 | [下载](https://github.com/Coh1e/www-editor/actions/runs/50611602640/artifacts/17360631009) | `build/audit-packages/app-aarch64-unknown-linux-gnu/xie-0.0.0-linux-arm64.tar.gz` | D1–D3 |
| 浏览器 WASM | [下载](https://github.com/Coh1e/www-editor/actions/runs/50611602640/artifacts/17360840422) | `build/audit-packages/app-wasm32-unknown-emscripten/xie-0.0.0-web.zip` | B1–B4 |

GitHub 下载需登录，先解开外层 ZIP，再解开其中的应用包。本机链接直接指向内层包，仅在保留本次 build 目录的工作区可用。保留字体、DLL、许可证和资源的相对位置。

**准备样例**　每组重新解压一份本机验收样例 `build/xie-acceptance.zip`，勿用真实笔记。以下路径均替换为实际样例路径。关闭 Vim 模式，终端可用 F7 切换。

- `Home.md` 含中英文长行、`A😀B`、指向 Other.md 的链接、独立公式、Mermaid 流程图和本地图片。
- `Other.md` 含 `[[Home]]`。浏览器导入用 `Import.md` 和 `sample.png`。

**记录方式**　每个环境单独记录结果。通过后勾选，失败或未验时保留空框并在末尾记录原因。共用项目按平台分别记录，不能用一台设备的结果替代其他设备。

- [W · Windows Terminal 与微软拼音](windows.md)
- [M · macOS iTerm2](macos.md)
- [D · Windows、macOS 与 Linux 原生桌面](desktop.md)
- [B · 浏览器 WASM](browser.md)
- [实机结果记录](results.md)
