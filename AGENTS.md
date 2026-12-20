# AGENTS.md

xie 是 Windows 原生 Markdown 写作工具。重写按 [设计索引](docs/design/README.md) §8 推进，先做独立 TUI，
当前 GUI 与 WASM 范围及验收进度见[计划](docs/plan/README.md)。不得把规划中的接口、命令或性能预算当成已有结果。

## 文档与迁移

- 改动行为或架构时在 SPEC 对应章节更新规则、理由和验收场景。平台行为依赖实测时记录环境、
  试验结果和取舍。沿用规格术语，按领域更新对应设计和验收条件。
- 旧版归档标签 `legacy-gui` 指向 `c9ddd2a`，包含旧 GUI、Core、测试及历史文档。
  旧代码注释中的 GLOSSARY、ADR 和手工清单按该版本查阅，例如 `git show legacy-gui:GLOSSARY.md`。
  逐模块评估代码和测试，保留有效的回归场景。无需让新 Core 兼容旧 GUI，不维护第二套旧工程。
- 产品行为以 SPEC 为准，当前能否运行以源码、CMake 和实际验证为准。交付功能时同步 README，
  不提前公布尚未实现的安装步骤、参数或配置项。

## 文档与计划

从[文档索引](docs/README.md)按需查阅。设计按领域维护，协作细节放在 `docs/agents/`。整理长期文档先提案，获批后写入并检查索引和引用。

阶段目标、任务、验收依据由用户确认，再按需建立 `docs/plan/README.md`。用标题和复选框跟踪任务，无需永久编号。复杂任务单独链接。增删任务或改变排期须确认。已认可但未排期的工作放在 `docs/plan/backlog.md`。

执行中原位更新阻碍和证据，完成项保留至阶段结束。验收通过后由 `$to-docs` 处理「待沉淀」。切换阶段时保留 Backlog 和未处理条目，历史查 Git。

## 按任务查阅

- [工程边界](docs/agents/architecture.md)
- [当前构建与验证](docs/agents/build.md)
- [Issue 工作流](docs/agents/issues.md)
- [代码与测试](docs/agents/tests.md)
