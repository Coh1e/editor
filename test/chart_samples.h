#pragma once

/* Merman examples grouped by availability of native text output. */
static const char *const chart_raster[] = {
        "cynefin-beta\n  clear\n    \"Checklist\"\n  complex\n    \"Design\"",
        "eventmodeling\ntf 01 ui Editor\ntf 02 cmd Save\ntf 03 evt Saved",
        "info",
        "ishikawa-beta\n  Slow\n    Disk\n      Queue\n    CPU\n      Load",
        "quadrantChart\n  x-axis \"❤\" --> \"Other\"\n  A: [0.2, 0.3]",
        "radar-beta\n  axis A,B,C\n  curve test{1,2,3}",
        "railroad-beta\nrule = terminal(\"x\");",
        "sankey-beta\n\nDraft,Published,8",
        "treemap-beta\n  \"Notes\"\n    \"Draft\": 3\n    \"Done\": 4",
        "venn-beta\nset A\nset B\nunion A,B",
        "wardley-beta\nanchor Reader [0.92, 0.85]\ncomponent Note [0.7, 0.5]\nReader -> Note"
};

static const char *const chart_ascii[] = {
        "flowchart LR\nA[开始] --> B[完成]",
        "sequenceDiagram\nAlice->>Bob: hello",
        "stateDiagram-v2\n[*] --> Ready\nReady --> Done",
        "classDiagram\nAnimal <|-- Dog",
        "erDiagram\nUSER ||--o{ NOTE : writes",
        "mindmap\n  root\n    child",
        "gantt\ndateFormat YYYY-MM-DD\nsection Work\nWrite :a, 2025-01-01, 3d",
        "pie\n  \"Draft\" : 3\n  \"Final\" : 1",
        "gitGraph\n  commit\n  branch topic\n  commit",
        "timeline\n  2025 : Write\n  2026 : Read",
        "agentflow-beta TB\nflow notes[\"Notes\"]\n  a[\"Read\"]@{ shape: input }\n  b[\"Edit\"]@{ shape: task }\n  a --> b\nend",
        "architecture-beta\nservice notes(server)[Notes]",
        "block\n  a[\"Notes\"]",
        "C4Context\nPerson(a, \"Writer\")\nSystem(b, \"Editor\")\nRel(a, b, \"Uses\")",
        "journey\ntitle Writing\nsection Draft\n  Write: 5: Author",
        "kanban\n  Inbox\n    Draft\n  Published\n    Guide",
        "packet-beta\n  0-7: \"Size\"",
        "requirementDiagram\nrequirement save {\n  id: 1\n  text: Atomic save\n  risk: high\n  verifymethod: test\n}",
        "swimlane-beta LR\nA[Write] --> B[Read]",
        "treeView-beta\n\"Notes\"\n    \"Draft\"",
        "usecase-beta\nactor A(\"Writer\")\nsystemBoundary \"Notes\"\n  B(\"Save\")\nend\nA --> B",
        "xychart\n  x-axis [a, b]\n  y-axis 0 --> 8\n  bar [2, 6]",
        "zenuml\n  Writer->Editor: Save\n  Editor-->Writer: Done"
};
