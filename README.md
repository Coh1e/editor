# www-editor

[项目文档](docs/README.md)

## 使用

Markdown 默认实时编辑。其他文本直接打开源码，支持 Ctrl+F 查找和替换、Ctrl+G 跳行、Ctrl+S 保存、Ctrl+Shift+S 另存为。配置、脚本和源码按常见词法着色，不执行文件内容。TXT、日志和超过 256000 个 UTF-16 码元的文本不着色。独立入口可打开无扩展名的 UTF-8 文本和带 BOM 的 UTF-16 文本。混合 LF 与 CRLF 的文件在行数不变时按原顺序保留行尾，增删行时按核心默认行尾保存。

使用 Emscripten 运行 `emcmake cmake -S . -B build/web -DEDITOR_WEB=ON` 和 `cmake --build build/web`，通过本地 HTTP 服务打开构建目录。默认实时编辑，点击段落或列表项只展开当前位置的源码。文首 YAML 和 TOML 独立显示，点击可编辑。顶栏在只读预览和实时编辑之间切换。Ctrl+1、Ctrl+2、Ctrl+3 分别进入实时编辑、全文源码、只读预览。Ctrl+S 优先写回，无法写入时可下载副本。外部修改会阻止覆盖。浏览器本地草稿受存储配额限制。

在混合模式点击普通表格编辑单元格，Enter 整表提交，Esc 取消。Ctrl+F 在源码中查找和替换。源码模式可启用 Vim。预览按 i 临时编辑，可撤销本次临时修改。用「笔记」选择目录或浏览 Explorer 传入的目录，在输入两个左方括号后按 Ctrl+Space 补全笔记名。

## 文件与会话

从 www-explorer 打开文件时，编辑器在同源的 `/editor/` 页面中接收文件和所在目录的句柄。独立使用时可以直接打开文件或选择笔记目录。文件句柄受浏览器授权限制。文件没有本地修改时，回到窗口或定时检查会重新读取外部更新。有本地修改时保留草稿，写入前比对磁盘内容。

在设置中恢复上一次会话的标签、选区、滚动位置和显示方式。恢复时会跳过没有读取权限的文件。旧版浏览器笔记库保持独立。不要把本地草稿当作备份。

## 源码模式

Ctrl+F 查找和替换，Esc 关闭查找框。普通文本用 Ctrl+G 跳行。Markdown 可在设置中输入行号。编辑表格、任务项或多行缩进后可撤销。Vim 使用共享寄存器，支持可视选择、复制粘贴、搜索和标签命令。

| 操作 | Vim 命令 |
| --- | --- |
| 打开、创建、切换标签 | `:e 路径`、`:new`、`:bn`、`:bp` |
| 保存、保存并关闭 | `:w`、`:wq`、`:x` |
| 在授权目录另存新 Markdown | `:w 文件.md`、`:wq 文件.md` |
| 关闭、强制关闭、退出所有标签 | `:q`、`:q!`、`:qa` |
| 行号与模式 | `:set nu`、`:set nonu`、`:set novim` |

## 构建

Web 构建输出 `index.html`、`editor.js`、`app.js` 和 `app.wasm`。如需公式和 Mermaid，在兼容的 Emscripten 工具链中添加 `-DEDITOR_PREBUILT=ON`，或用 `-DEDITOR_RENDER_BUNDLE=<归档绝对路径>` 指定带校验文件的渲染库。对应的 `preview.js`、`preview.bin` 和许可说明随站点打包。渲染库的历史版本标签仍是 `xie-render-v1`。

```sh
cmake -S . -B build/core -DEDITOR_CORE_ONLY=ON
cmake --build build/core
ctest --test-dir build/core --output-on-failure
```

原生工程可链接 `editor_core`、`editor_reader` 和 `editor_tools`，分别复用编辑会话、文档读取、链接检查与 HTML 导出。Windows 原生构建保留 `editor-win32`。可选 SDL3 宿主用 `-DEDITOR_DESKTOP=ON` 构建 `editor-desktop`。TUI 和独立命令行阅读器已移除。

[验收清单](docs/plan/markdown.md) · [迁移前的版本说明](https://github.com/Coh1e/www-editor/blob/d84ff0d4b89b0df87f318a4e66b53e8a0c07e3a0/README.md)
