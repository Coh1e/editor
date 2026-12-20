# 常用入口

按 [AGENTS.md](../../AGENTS.md) 刷新 Windows PATH，并按 README 选择生成器。已有 build 沿用原生成器。不要把本机旧的手动库路径当成新环境的默认配置。

- 本地门禁用 `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools/check.ps1`，应用集成另跑 `ctest --test-dir build --output-on-failure`。
- 原生完整版用 `cmake -S . -B build -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，再运行 `cmake --build build`。终端图表检查用 `cmake --build build --target tui-chart-gallery`。
- 浏览器用 `emcmake cmake -S . -B build/web -G Ninja -DXIE_DESKTOP=ON -DXIE_PREBUILT=ON`，构建后运行 CTest 及 `browser-ime-check`、`browser-store-check`、`browser-download-check`。需 SDK emrun 和完整版 Chrome 或 Chromium。
