# AGENTS.md

xie 是 Windows 原生 Markdown 写作工具。重写按 [SPEC.md](SPEC.md) §8 推进，先做独立 TUI，
GUI 暂停开发。当前仓库仍构建旧版 GUI。不得把规划中的接口、命令或性能预算当成已有结果。

## 文档与迁移

- 项目只维护三份主文档。`SPEC.md` 定义产品、术语、架构、决策理由和验收。
  本文定义工程约束和工作流程。[README.md](README.md) 说明可用版本的构建、运行、配置和快捷键。
- 改动行为或架构时在 SPEC 对应章节更新规则、理由和验收场景。平台行为依赖实测时记录环境、
  试验结果和取舍。沿用规格术语，不另建术语表、ADR、计划或交接文档。
- 旧版归档标签 `legacy-gui` 指向 `c9ddd2a`，包含旧 GUI、Core、测试及历史文档。
  旧代码注释中的 GLOSSARY、ADR 和手工清单按该版本查阅，例如 `git show legacy-gui:GLOSSARY.md`。
  逐模块评估代码和测试，保留有效的回归场景。无需让新 Core 兼容旧 GUI，不维护第二套旧工程。
- 产品行为以 SPEC 为准，当前能否运行以源码、CMake 和实际验证为准。交付功能时同步 README，
  不提前公布尚未实现的安装步骤、参数或配置项。

## 工程边界

- 使用 C11 和 CMake。依赖仅用 C，优先静态链接或随仓库提供源码，保留第三方许可证。
  检查 Tree-sitter 语言解析器及外部扫描器，禁止 C++、Rust 翻译单元。Markdown 基础解析器待 M0 验证。
- 目标目录按实际需要建立。`src/app/` 负责启动装配，`src/core/` 持有编辑与文档语义，
  `src/tui/` 负责终端输入、测量、布局与绘制，`src/platform/` 提供系统能力。共享内容处理属于
  Core 层。由 TUI 真实需求驱动接口，不为暂停的 GUI 预建空模块。
- Core 必须可无头测试，禁止直接依赖平台 API、`windows.h`、COM 头或终端头。
  逻辑位置用 UTF-8 源码字节偏移，显示文本偏移、终端单元格和像素坐标不能直接代用。
- 主线程独占文档写入。耗时任务使用版本化快照，应用结果前校验文档身份与版本。
  合并或取消过期任务，避免按键复制全文。事件驱动、按需重绘，空闲休眠。
- 工具和新增检查走 CMake target。不要新增检查用 PowerShell 脚本，也不向现有
  `check.ps1`、`commit.ps1`、`push.ps1` 添加检查逻辑。

## 代码与测试

- 优先按唯一文本锚点定点修改，检查 diff，避免无关重写。调用限长 API 时解释容量上限或分批读取。
- 为每条断言给出会失败的输入。先验证对象存在，避免空集合跳过检查或辅助函数顺带修复被测状态。
  新增测试接口时用变异验证确认断言覆盖目标路径。依赖时间或执行顺序的测试注入时钟或调度顺序。
- 按 SPEC §7 分开验证 Core、TUI 和未来 GUI。保留无头 fuzz 与资源检查，真实终端另验中文输入、
  软换行、选区、缩放、快捷键、图形降级和退出恢复。旧 GUI 的截图、基准和组合测试不能证明 TUI 达标。
- 改动按键、布局、绘制或索引路径时提供同环境的前后测量，区分提交输出与实际显示延迟。
  标注未运行、跳过和未达标项。M0 先验证技术选择和测量方法。

## 当前构建与验证

以下命令对应迁移前的 Win32 GUI 和现有 Core。迁移目标时同步更新命令和 CI。

要求 `gcc` / `mingw32-make` / `cmake` 在 PATH 上（Scoop 的 `mingw-winlibs` 会把它们加进用户 PATH）。
**每个工具调用都是新进程**，直接调 `cmake` / `gcc` 前先刷新 PATH（`tools/check.ps1` 自己会从
注册表重读，跑它不用刷）：

```powershell
$env:PATH = [Environment]::GetEnvironmentVariable('Path','User') + ';' + [Environment]::GetEnvironmentVariable('Path','Machine') + ';' + $env:PATH
```

别在 CMake 里写死编译器路径。

```powershell
cmake --preset default
cmake --build build
cmd /c "build\xie.exe --smoke"   # 无窗口自检；GUI 子系统用 cmd 取真实退出码
```

**只有一个构建目录 `build`**：`tools/check.ps1` 用同一个 preset 构建它。运行前确认本次构建与检查成功。

默认构建会顺带跑 `utf8-check`：源码被外部工具改坏编码时，下一次 `cmake --build build` 就红，
不用等门禁。

窗口类行为需人工验证，用 `git show legacy-gui:test/manual.md` 查看旧版清单。`--shot` 只覆盖自绘内容；
原生菜单 / 对话框 / IME 候选框可以用 `visual-probe` skill 截真实窗口作为证据。

### 检查、评审与交付

- `tools/check.ps1` —— 构建 + 编码/格式/死 API 检查 + `ctest` core + `--smoke`；不带参数还会跑
  `--bench` 的性能/内存/冷启动预算和 30 秒无头 fuzz（`-Fast` 跳过 bench 与 fuzz）。
  脚本未签名，直接 `.\tools\check.ps1` 会被执行策略拒绝，用：
  `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\check.ps1 [-Fast]`
- 检查都是 CMake target，可以单独跑：`cmake --build build --target smoke-check` /
  `bench-check`（写 `build\bench.txt`）/ `fuzz-check`（30 s）/ `fuzz-10m`（验收 10 分钟）/
  `ime-soak`（10 分钟无头 IME/组合 soak）。
- 10 分钟验收（`fuzz-10m`、`ime-soak`）在评审修复全部提交后跑一次；源码再改，旧日志只算草稿。
- `tools/commit.ps1 -Message "..."` —— 跑 `check.ps1 -Fast`，通过才提交；同样用
  `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\commit.ps1 -Message "..."`。
  pre-commit 钩子是 `sh` 脚本，沙箱里 `sh` 起不来（`Win32 error 5`），git 会直接拒绝提交；
  用这个脚本走同一条检查，别用 `git -c core.hooksPath=` 绕（那才是真的跳过检查）
- 收尾：提交后 `tools/push.ps1` 推送（同样用
  `powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\push.ps1`），等 CI
  （windows-latest，跑完整 `check.ps1`，含 bench）绿再关 issue；CI 红就先修，不关。
  不要直接 `git push`：沙箱里 credential helper 会经 `sh` 启动并失败，脚本注释里有原因和做法。
- 代码评审固定在一个提交上：先 commit（必要时打 tag），再开 `code-review`；两个 review
  subagent 返回前不改源码——改了行号会漂移，结论也可能已经过时。若评审期间必须改，对最终
  HEAD 再跑一次评审。修复轮没有 hard finding 即停；judgement 项记成后续 issue。只改注释 /
  文档的修复不必整轮重评。
- 变异验证（临时改坏源码再复原）后先强制重编：删对应 `.obj`，或
  `cmake --build build --clean-first`。同一秒内复原的文件 mtime 可能不新于旧目标文件，
  make 会静默复用改坏的 obj，把"修复无效"演成假象。
- 格式：`cmake --build build --target format` 按 `.clang-format` 重排所有 `.c/.h`；
  `check.ps1` 用 `--target format-check` 拒绝未格式化的文件（找不到 clang-format 时目标打印 skip）。
  CI 用 `pip install clang-format==23.1.1` 装同一版本。版本要和 `.clang-format` 匹配
  （当前 23.1.1），可用 `$env:CLANG_FORMAT` 指定。改配置或换版本时，先挑两三个代表文件
  `--dry-run` 看清差异，再全量 `format`。
- `--smoke` 无可见窗口自检（窗口键位用隐藏窗口）；`--bench` 把分段耗时写到 `bench.txt`
- `test_core --fuzz [秒]` 是无头 core fuzz（默认 600 s）：每轮断言块表平铺、撤销回原点、
  增量索引等于重建，并检查私有内存/句柄包络。`--ime-soak [秒]` 用同样的方式压组合输入路径；
  `--startup-probe` 在真实窗口里量"进程启动 → 首帧"（含设置/树/面板/菜单），≤ 300 ms 退出 0。
  以上是旧 GUI 的指标。
- `--shot out.png <选项>` —— 把一帧渲染成 PNG。**看界面用这个，不要让人去截图**；
  参数见 `src/app/main.c` 的 `--shot` 分支。
  临时截图放在 `build/`。旧版验收截图可用 `git ls-tree -r legacy-gui docs/shots` 查找。
  原生菜单 / 对话框 / IME 候选框不在 `--shot` 里，用 `visual-probe` skill。
  例：`build\xie.exe --shot build\preview.png --file test\sample-m3.md --preview`
- `F12` 打开调试覆盖层（dpi、光标坐标、选区矩形数、IME 锚点偏移）

## Issue 工作流

- 用 `gh` 管理 `Coh1e/xie` 的 GitHub Issues。创建前核对仓库。用原生子 issue 和依赖记录拆分与阻塞。
- 分流标签沿用 `needs-triage`、`needs-info`、`ready-for-agent`、`ready-for-human`、`wontfix`。
- 实现与原需求有差异时，在 issue 说明并同步 SPEC。关闭前说明验证结果，确认 CI 通过。
