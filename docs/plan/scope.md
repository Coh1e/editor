# 目标与范围

以 [设计索引](../design/README.md) 和 [leboiko/markdown-reader](https://github.com/leboiko/markdown-reader) 的功能并集为目标，先实现功能，暂不以体积为优先。先 TUI，再桌面 GUI 和 WASM，最后做渲染依赖的 CI 预编译与发布。自写应用代码用 C11，第三方库可经 C ABI 使用。桌面不用 WebView，浏览器用 Emscripten，不手写 JS。后续用户指令已恢复 GUI 和 WASM 范围。
