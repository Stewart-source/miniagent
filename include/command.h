#ifndef COMMAND_H
#define COMMAND_H

#include "app.h"

/* 处理一条用户提交: 普通文本 -> 429 回复;
   /exit /read /write /exec /exec_input -> 对应动作 */
void command_handle(App *a, const char *line);

#endif
