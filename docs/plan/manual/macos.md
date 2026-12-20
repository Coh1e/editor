# M · macOS iTerm2

在 iTerm2 本地窗口进入程序目录，绕开 tmux 和 screen。功能键被系统接管时配合 Fn。

- [ ] **M1　图片、公式、Mermaid 与文字降级**

  1. 依次运行下列命令，每轮按 F2 到 Preview，查看公式、流程图和图片。
  2. 让图形完全滚出屏幕后滚回，改变窗口宽高和字号。每轮按 Ctrl+Q 退出后再启动下一轮。

     ```sh
     ./xie-tui /实际路径/Home.md
     ./xie-tui --graphics=iterm /实际路径/Home.md
     ./xie-tui --graphics=text /实际路径/Home.md
     ```

  **预期**　自动模式识别 iTerm2，强制图形模式显示图片、公式和流程图。文字模式显示字符图、Unicode 公式或相应降级内容。滚动和缩放后没有残影、文字遮挡或裸露的转义序列。

- [ ] **M2　输入法、快捷键与链接导航**

  1. 以默认参数打开 Home.md，切到 Source。用系统拼音选词、退格和取消，测试 Option+左右按词移动以及配合 Shift 扩展选区。
  2. 光标放在“进入第二页”链接上按 F8，再按 F11、F12。
  3. 测试 Ctrl+C/V 页内复制粘贴和 Cmd+V 外部粘贴。保存样例并退出，检查终端输入。

  **预期**　输入及选区正确，F8 打开 Other.md，F11 返回 Home.md 原位置，F12 再前进。粘贴内容完整，退出后光标和回显正常。若 Option、功能键或 OSC 52 被拦截，记录 iTerm2 设置。
