#include "command.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include "history.h"
#include "tools.h"
#include "util.h"

static const char REPLY_429[] =
    "## `429` Too many Requests\n"
    "\n"
    "**服务器繁忙，请稍后再试。**";

/* 命令名是否匹配: line 以 name 开头且后面是空格或结尾 */
static int cmd_is(const char *line, const char *name, const char **args)
{
    size_t n = strlen(name);
    if (strncmp(line, name, n) != 0)
        return 0;
    if (line[n] != '\0' && line[n] != ' ')
        return 0;
    const char *p = line + n;
    while (*p == ' ')
        p++;
    *args = p;
    return 1;
}

/* 取下一个空格分隔的词, 返回 malloc 的字符串, 没有则 NULL */
static char *next_word(const char **p)
{
    while (**p == ' ')
        (*p)++;
    if (**p == '\0')
        return NULL;
    const char *s = *p;
    while (**p && **p != ' ')
        (*p)++;
    return xstrndup(s, (size_t)(*p - s));
}

/* 解析行数参数: "20" -> 1..20, "40-60" -> 40..60; 失败返回 0 */
static int parse_lines(const char *spec, int *start, int *end)
{
    char *dash = strchr(spec, '-');
    char *ep;
    if (dash) {
        long a = strtol(spec, &ep, 10);
        if (ep != dash || a < 1)
            return 0;
        long b = strtol(dash + 1, &ep, 10);
        if (*ep != '\0' || b < a)
            return 0;
        *start = (int)a;
        *end = (int)b;
    } else {
        long n = strtol(spec, &ep, 10);
        if (*ep != '\0' || n < 1)
            return 0;
        *start = 1;
        *end = (int)n;
    }
    return 1;
}

/* assistant 的普通回复: 上屏并写入历史 */
static void assistant_say(App *a, const char *text)
{
    app_add_message(a, ROLE_ASSISTANT, text);
    history_log("assistant", text);
}

/* assistant 的工具调用: 上屏 + 记录 tool_call */
static void assistant_tool_use(App *a, const char *disp,
                               const char *tool, const char *params_json)
{
    app_add_message(a, ROLE_ASSISTANT, disp);
    history_log_tool_call(tool, params_json);
}

/* ---------------- /read ---------------- */

static void cmd_read(App *a, const char *args)
{
    char *file = next_word(&args);
    if (!file) {
        assistant_say(a, "Usage: /read <file> [<lines>]");
        return;
    }
    char *spec = next_word(&args);

    int start = 0, end = 0;
    bool whole = (spec == NULL);
    bool bad_spec = (spec && !parse_lines(spec, &start, &end));

    char *use = whole || bad_spec
        ? xasprintf("Tool_Use [read_file] file=%s", file)
        : xasprintf("Tool_Use [read_file] file=%s lines=%d-%d",
                    file, start, end);
    char *efile = json_escape(file);
    char *params;
    if (whole)
        params = xasprintf("{\"file\":\"%s\"}", efile);
    else if (bad_spec) {
        char *espec = json_escape(spec);
        params = xasprintf("{\"file\":\"%s\",\"lines\":\"%s\"}",
                           efile, espec);
        free(espec);
    } else if (start == 1)
        params = xasprintf("{\"file\":\"%s\",\"lines\":%d}", efile, end);
    else
        params = xasprintf("{\"file\":\"%s\",\"lines\":\"%d-%d\"}",
                           efile, start, end);
    assistant_tool_use(a, use, "read_file", params);
    free(params);
    free(use);

    ToolResult r = { 0 };
    if (bad_spec) {
        r.ok = false;
        r.err_code = "invalid_argument";
        r.err_msg = xstrdup("invalid line range");
    } else {
        r = tool_read_file(file, start, end, whole);
    }

    char *msg, *result;
    if (r.ok) {
        msg = xasprintf("File %s Read success, Line %d-%d",
                        file, r.start_line, r.end_line);
        char *disp = xasprintf("%s\n\n%s", msg, r.output);
        app_add_message(a, ROLE_TOOL, disp);
        free(disp);
        char *etext = json_escape(r.output);
        result = xasprintf(
            "{\"ok\":true,\"data\":{\"file\":\"%s\","
            "\"start_line\":%d,\"end_line\":%d,\"text\":\"%s\"}}",
            efile, r.start_line, r.end_line, etext);
        free(etext);
    } else {
        msg = xasprintf("File %s Read failed, %s", file, r.err_msg);
        app_add_message(a, ROLE_TOOL, msg);
        char *emsg = json_escape(r.err_msg);
        result = xasprintf(
            "{\"ok\":false,\"error\":{\"code\":\"%s\",\"message\":\"%s\"}}",
            r.err_code, emsg);
        free(emsg);
    }
    history_log_tool_result(msg, "read_file", result);

    free(result);
    free(efile);
    free(msg);
    tool_result_free(&r);
    free(file);
    free(spec);
}

/* ---------------- /write ---------------- */

static void cmd_write(App *a, const char *args)
{
    char *file = next_word(&args);
    if (!file || *args == '\0') {
        assistant_say(a, "Usage: /write <file> <content>");
        free(file);
        return;
    }
    const char *content = args + 1; /* 跳过 file 后第一个空格 */

    char *use = xasprintf("Tool_Use [write_file] file=%s", file);
    char *efile = json_escape(file);
    char *econtent = json_escape(content);
    char *params = xasprintf("{\"file\":\"%s\",\"content\":\"%s\"}",
                             efile, econtent);
    assistant_tool_use(a, use, "write_file", params);
    free(params);
    free(econtent);
    free(use);

    ToolResult r = tool_write_file(file, content);

    char *msg, *result;
    if (r.ok) {
        msg = xasprintf("File %s Write success", file);
        result = xasprintf(
            "{\"ok\":true,\"data\":{\"file\":\"%s\",\"bytes\":%ld}}",
            efile, r.bytes);
    } else {
        msg = xasprintf("File %s Write failed, %s", file, r.err_msg);
        char *emsg = json_escape(r.err_msg);
        result = xasprintf(
            "{\"ok\":false,\"error\":{\"code\":\"%s\",\"message\":\"%s\"}}",
            r.err_code, emsg);
        free(emsg);
    }
    app_add_message(a, ROLE_TOOL, msg);
    history_log_tool_result(msg, "write_file", result);

    free(result);
    free(efile);
    free(msg);
    tool_result_free(&r);
    free(file);
}

/* ---------------- /exec 与 /exec_input ---------------- */

static void cmd_exec(App *a, const char *cmd, bool interactive)
{
    if (*cmd == '\0') {
        assistant_say(a, interactive ? "Usage: /exec_input <cmd>"
                                     : "Usage: /exec <cmd>");
        return;
    }

    char *use = xasprintf("Tool_Use [exec_cmd] cmd=%s", cmd);
    char *ecmd = json_escape(cmd);
    char *params = xasprintf("{\"cmd\":\"%s\",\"timeout\":10}", ecmd);
    assistant_tool_use(a, use, "exec_cmd", params);
    free(params);
    free(use);

    ToolResult r = interactive ? tool_exec_input(cmd)
                               : tool_exec_cmd(cmd, 10);

    char *msg, *result;
    if (r.timed_out) {
        msg = xstrdup("Command timeout after 10s");
        result = xstrdup("{\"ok\":false,\"error\":{\"code\":\"timeout\","
                         "\"message\":\"command timeout\"}}");
    } else if (!r.ok && r.err_code && !r.output) {
        msg = xasprintf("Command failed, %s", r.err_msg);
        char *emsg = json_escape(r.err_msg);
        result = xasprintf(
            "{\"ok\":false,\"error\":{\"code\":\"%s\",\"message\":\"%s\"}}",
            r.err_code, emsg);
        free(emsg);
    } else {
        msg = xasprintf("Command exited with code %d", r.exit_code);
        char *eout = json_escape(r.output ? r.output : "");
        result = xasprintf(
            "{\"ok\":%s,\"data\":{\"cmd\":\"%s\",\"exit_code\":%d,"
            "\"output\":\"%s\",\"output_truncated\":%s}}",
            r.ok ? "true" : "false", ecmd, r.exit_code, eout,
            r.truncated ? "true" : "false");
        free(eout);
    }

    char *disp;
    if (r.output && r.output[0] && !r.timed_out)
        disp = xasprintf("%s\n\n%s%s", msg, r.output,
                         r.truncated ? "\n[output truncated]" : "");
    else
        disp = xstrdup(msg);
    app_add_message(a, ROLE_TOOL, disp);
    history_log_tool_result(msg, "exec_cmd", result);

    free(disp);
    free(result);
    free(ecmd);
    free(msg);
    tool_result_free(&r);
}

/* ---------------- 分发 ---------------- */

void command_handle(App *a, const char *line)
{
    a->scroll = 0; /* 有新消息时回到底部 */
    app_add_message(a, ROLE_USER, line);
    history_log("user", line);

    if (line[0] != '/') {
        assistant_say(a, REPLY_429);
        return;
    }

    const char *args;
    if (cmd_is(line, "/exit", &args)) {
        a->running = false;
    } else if (cmd_is(line, "/read", &args)) {
        cmd_read(a, args);
    } else if (cmd_is(line, "/write", &args)) {
        cmd_write(a, args);
    } else if (cmd_is(line, "/exec_input", &args)) {
        cmd_exec(a, args, true);
    } else if (cmd_is(line, "/exec", &args)) {
        cmd_exec(a, args, false);
    } else {
        char *msg = xasprintf("Unknown command: %s", line);
        assistant_say(a, msg);
        free(msg);
    }
}
