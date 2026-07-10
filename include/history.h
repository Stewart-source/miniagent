#ifndef HISTORY_H
#define HISTORY_H

#include "app.h"

#define HISTORY_PATH "log/history.jsonl"

/* 追加一条 {"role":..,"message":..} */
void history_log(const char *role, const char *message);

/* 追加 assistant 的工具调用记录, params_json 是构造好的 JSON 对象文本 */
void history_log_tool_call(const char *tool, const char *params_json);

/* 追加 tool 的结果记录, result_json 是构造好的 JSON 对象文本 */
void history_log_tool_result(const char *message, const char *tool,
                             const char *result_json);

/* 启动时读取最近 max_msgs 条历史进对话区(不重放工具).
   返回读入条数; bad_lines 非空时写入损坏行数 */
int history_load(App *a, int max_msgs, int *bad_lines);

#endif
