# xie

xie 是一款面向中文写作的 Windows 原生 Markdown 编辑器。文档保存在本地，使用 UTF-8 Markdown 源码。

**当前可以构建和使用的是 Win32 图形版。** GUI 功能开发已暂停。新版本将优先提供独立的终端界面（TUI），
目前尚未提供终端编辑命令。下列步骤适用于现有图形版。

## 构建与启动

在 Windows 上准备 `gcc`、`mingw32-make` 和 `cmake`，确保它们在 PATH 中。
在仓库根目录打开 PowerShell。如果刚安装工具，先刷新当前进程的 PATH。

```powershell
$env:PATH = [Environment]::GetEnvironmentVariable('Path','User') + ';' + [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + $env:PATH
cmake --preset default
cmake --build build
.\build\xie.exe
```

## 第一次使用

1. 首次启动时选择一个包含 Markdown 文件的目录作为笔记根。左侧文件树会列出笔记。
2. 从文件树打开笔记，或按 `Ctrl+O` 选择文件。编辑源码后，标题中的星号表示有未保存的修改。
3. 按 `Ctrl+S` 保存。按 `Ctrl+E` 阅读只读预览，再按一次返回源码。两种视图按块同步阅读位置。

| 快捷键 | 当前图形版操作 |
|---|---|
| `Ctrl+O` / `Ctrl+S` | 打开 / 保存文件 |
| `Ctrl+P` | 在笔记根内按文件名模糊查找，回车打开 |
| `Ctrl+E` | 切换源码和只读预览 |
| `Ctrl+Z` / `Ctrl+Y` 或 `Ctrl+Shift+Z` | 撤销 / 重做 |
| `F12` | 切换调试覆盖层 |

侧栏底部显示入链、出链、未解析链接和同名冲突。点击已解析的引用可跳转到对应位置。
打开笔记根之外的文件时，文件树保持原样，反向链接面板提示该文件不在笔记根内。

图形版将笔记根、目录折叠状态、最近文件和窗口位置保存在 `%APPDATA%\xie\settings.ini`。
可从「文件 → 最近文件」重新打开最近访问的文件。

## 终端版规划

目标是在终端中直接打开单个 Markdown 文件。默认混合编辑，当前编辑范围显示源码，
其余内容保持排版。可在同一视口切换多个缓冲，通过链接、反向链接和局部关联图往返，
保留每份文档的未保存修改和编辑位置。

新版本的功能范围与交付阶段见 [SPEC.md](SPEC.md)。开发约束、检查命令和评审流程见
[AGENTS.md](AGENTS.md)。
