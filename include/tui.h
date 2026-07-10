#ifndef TUI_H
#define TUI_H

#include "app.h"
#include "input.h"

/* 颜色对编号 */
enum {
    CP_HEAD   = 1, /* 标题: 绿字 */
    CP_BOLD   = 2, /* 加重: 红字 */
    CP_CODE   = 3, /* 行内代码: 蓝字 */
    CP_BAR    = 4, /* 状态栏: 浅色背景 */
    CP_BARDIR = 5  /* 状态栏目录: 绿字浅背景 */
};

#define INPUT_ROWS 3 /* 输入区固定 3 行 */

void tui_init(void);
void tui_shutdown(void);

/* 对话区高度(至少 1 行) */
int tui_chat_height(void);

/* 整体重绘: 对话区 + 状态栏 + 输入区, 光标回到输入区.
   会把 a->scroll 收缩到合法范围 */
void tui_draw(App *a, const InputBuf *in);

#endif
