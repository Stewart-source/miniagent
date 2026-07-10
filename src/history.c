#include "history.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "util.h"

static FILE *hist_open(void)
{
    mkdir("log", 0755); /* 已存在时失败也无妨 */
    return fopen(HISTORY_PATH, "a");
}

void history_log(const char *role, const char *message)
{
    FILE *f = hist_open();
    if (!f)
        return;
    char *m = json_escape(message);
    fprintf(f, "{\"role\":\"%s\",\"message\":\"%s\"}\n", role, m);
    free(m);
    fclose(f);
}

void history_log_tool_call(const char *tool, const char *params_json)
{
    FILE *f = hist_open();
    if (!f)
        return;
    fprintf(f,
            "{\"role\":\"assistant\",\"message\":\"Tool_Use %s\","
            "\"tool_call\":{\"tool\":\"%s\",\"params\":%s}}\n",
            tool, tool, params_json);
    fclose(f);
}

void history_log_tool_result(const char *message, const char *tool,
                             const char *result_json)
{
    FILE *f = hist_open();
    if (!f)
        return;
    char *m = json_escape(message);
    fprintf(f,
            "{\"role\":\"tool\",\"message\":\"%s\","
            "\"tool\":\"%s\",\"result\":%s}\n",
            m, tool, result_json);
    free(m);
    fclose(f);
}

static int role_parse(const char *s, Role *out)
{
    if (strcmp(s, "user") == 0)      { *out = ROLE_USER; return 1; }
    if (strcmp(s, "assistant") == 0) { *out = ROLE_ASSISTANT; return 1; }
    if (strcmp(s, "tool") == 0)      { *out = ROLE_TOOL; return 1; }
    return 0;
}

int history_load(App *a, int max_msgs, int *bad_lines)
{
    if (bad_lines)
        *bad_lines = 0;

    FILE *f = fopen(HISTORY_PATH, "r");
    if (!f)
        return 0;

    /* 先全部解析出来, 再取最后 max_msgs 条 */
    Message *ms = NULL;
    size_t n = 0, cap = 0;
    int bad = 0;

    char *line = NULL;
    size_t lcap = 0;
    ssize_t ln;
    while ((ln = getline(&line, &lcap, f)) != -1) {
        if (ln > 0 && line[ln - 1] == '\n')
            line[ln - 1] = '\0';
        if (line[0] == '\0')
            continue;

        char *role_s = json_get_string(line, "role");
        char *msg = json_get_string(line, "message");
        Role role;
        if (!role_s || !msg || !role_parse(role_s, &role)) {
            bad++;
            free(role_s);
            free(msg);
            continue;
        }
        if (n == cap) {
            cap = cap ? cap * 2 : 64;
            ms = xrealloc(ms, cap * sizeof(Message));
        }
        ms[n].role = role;
        ms[n].text = msg;
        n++;
        free(role_s);
    }
    free(line);
    fclose(f);

    size_t first = n > (size_t)max_msgs ? n - (size_t)max_msgs : 0;
    for (size_t i = 0; i < n; i++) {
        if (i >= first)
            app_add_message(a, ms[i].role, ms[i].text);
        free(ms[i].text);
    }
    free(ms);

    if (bad_lines)
        *bad_lines = bad;
    return (int)(n - first);
}
