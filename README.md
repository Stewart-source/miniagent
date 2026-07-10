# mini-agent
古法Agent 终端：一个基于 ncurses 的本地工具调用程序。
没有真正的模型，但有对话区、状态栏、输入区，能读文件、写文件、跑命令，
并把一切记成 JSONL 流水账。

## 依赖
- 类 Unix 环境（Linux / macOS / WSL）
- gcc、make、git
- ncursesw：`sudo apt install libncurses-dev libncursesw5-dev`
- `file`(1)：用于判定文本文件（缺失时退回 NUL 字节启发式）
- `script`(1)：用于 `/exec_input`（util-linux 自带）

## 构建与运行

```bash
make
./mini-agent
```

## 界面

从上到下：对话区、状态栏、输入区（固定 3 行）。

- 状态栏：绿色当前目录（家目录缩写为 `~`）+ 秒级时钟，浅色背景
- 对话区：显示 User / Assistant / Tool 三种消息，消息间空一行
- 输入区：以 `> ` 开头，自动换行，支持中文

## 按键

| 按键            | 作用 |
| --- |             --- |
| Enter | 提交输入 |
| Ctrl+J | 输入换行（多行输入） |
| Backspace | 删除一个字符 |
| Ctrl+C | 清空输入区（不退出） |
| PageUp / PageDown | 对话区上下滚动 |
| Home / End | 回到最早 / 最新消息 |

## 命令

```
/exit                  退出程序
/read <file> [<lines>] 读取文本文件; lines 形如 20 或 40-60
                       未指定行数且文件超 100 行拒绝; 指定超 500 行拒绝
                       非文本文件(file --mime-type 判定)拒绝
/write <file> <content> 追加一行内容(不存在则新建), 自动补换行
/exec <cmd>            执行非交互命令, 合并捕获 stdout/stderr,
                       超时 10 秒后杀掉整个进程组, 输出截断 16KB
/exec_input <cmd>      交互式执行: 临时切出 ncurses,
                       用 script(1) 记录会话后回填对话区
```

普通文本输入统一得到固定回复（经 Markdown 渲染）：

```
## `429` Too many Requests

**服务器繁忙，请稍后再试。**
```

## Markdown 渲染规则

- `# ` / `## ` 开头：整行绿色（保留 #）
- `**text**` / `__text__`：去记号，红色显示
- `` `code` ``：去反引号，蓝色显示

## 历史记录

所有消息追加写入 `log/history.jsonl`，一行一个 JSON 对象，字符串正确转义：

```json
{"role":"user","message":"/read README.md 20"}
{"role":"assistant","message":"Tool_Use read_file","tool_call":{"tool":"read_file","params":{"file":"README.md","lines":20}}}
{"role":"tool","message":"File README.md Read success, Line 1-20","tool":"read_file","result":{"ok":true,"data":{"file":"README.md","start_line":1,"end_line":20,"text":"..."}}}
```

程序启动时读取最近 50 条历史回显到对话区（不重放工具），
损坏的 JSON 行会被跳过并提示条数。

错误码：`not_found` `permission_denied` `not_text` `too_many_lines`
`invalid_argument` `timeout`。

## 模块划分

```
src/main.c      入口
src/app.c       全局状态与主循环
src/tui.c       ncurses 绘制: 对话区/状态栏/输入区
src/input.c     宽字符输入缓冲
src/markdown.c  Markdown 子集渲染 + 按显示宽度折行
src/command.c   /read /write /exec /exec_input /exit 解析与分发
src/tools.c     read_file / write_file / exec_cmd 实现
src/history.c   JSONL 历史写入与启动重建
src/util.c      内存/字符串/路径/JSON 转义辅助
```

