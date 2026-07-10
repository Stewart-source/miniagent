#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
    ROLE_USER,
    ROLE_ASSISTANT,
    ROLE_TOOL
} Role;

typedef struct {
    Role role;
    char *text; /* UTF-8, 可含多行 */
} Message;

typedef struct App {
    Message *msgs;
    size_t nmsgs, cap;
    int scroll; /* 对话区从底部向上滚动的行数 */
    bool running;
} App;

void app_init(App *a);
void app_free(App *a);
void app_add_message(App *a, Role role, const char *text);
const char *role_display(Role role); /* "User" / "Assistant" / "Tool" */

/* 程序主循环, 返回退出码 */
int app_run(void);

#endif
