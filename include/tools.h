#ifndef TOOLS_H
#define TOOLS_H

#include <stdbool.h>

/* 错误码字符串: not_found / permission_denied / not_text /
   too_many_lines / invalid_argument / timeout */
typedef struct {
    bool ok;
    const char *err_code; /* 静态字符串, 失败时非空 */
    char *err_msg;        /* malloc, 人类可读的失败原因 */
    char *output;         /* malloc, 文件内容或命令输出 */

    int start_line, end_line; /* read_file 实际读到的行 */
    long bytes;               /* write_file 写入字节数 */
    int exit_code;            /* exec_cmd 退出码 */
    bool timed_out;
    bool truncated;
} ToolResult;

void tool_result_free(ToolResult *r);

/* 读取文件. whole 为真时读整个文件(超过 100 行拒绝);
   否则读第 start 到 end 行(超过 500 行拒绝) */
ToolResult tool_read_file(const char *path, int start, int end, bool whole);

/* 追加一行内容到文件末尾, 自动补换行 */
ToolResult tool_write_file(const char *path, const char *content);

/* 执行非交互命令, 合并捕获 stdout/stderr, 超时杀掉整个进程组 */
ToolResult tool_exec_cmd(const char *cmd, int timeout_sec);

/* 交互式执行: 临时切出 ncurses, 用 script(1) 记录会话 */
ToolResult tool_exec_input(const char *cmd);

#endif
