#include "app.h"

#include <limits.h>
#include <locale.h>
#include <ncursesw/curses.h>
#include <signal.h>
#include <stdlib.h>
#include <wctype.h>

#include "command.h"
#include "history.h"
#include "input.h"
#include "tui.h"
#include "util.h"

void app_init(App *a)
{
    a->msgs = NULL;
    a->nmsgs = a->cap = 0;
    a->scroll = 0;
    a->running = true;
}

void app_free(App *a)
{
    for (size_t i = 0; i < a->nmsgs; i++)
        free(a->msgs[i].text);
    free(a->msgs);
    a->msgs = NULL;
    a->nmsgs = a->cap = 0;
}

void app_add_message(App *a, Role role, const char *text)
{
    if (a->nmsgs == a->cap) {
        a->cap = a->cap ? a->cap * 2 : 16;
        a->msgs = xrealloc(a->msgs, a->cap * sizeof(Message));
    }
    a->msgs[a->nmsgs].role = role;
    a->msgs[a->nmsgs].text = xstrdup(text);
    a->nmsgs++;
}

const char *role_display(Role role)
{
    switch (role) {
    case ROLE_USER:      return "User";
    case ROLE_ASSISTANT: return "Assistant";
    case ROLE_TOOL:      return "Tool";
    }
    return "?";
}

/* 输入是否全是空白 */
static int input_blank(const char *s)
{
    for (; *s; s++)
        if (*s != ' ' && *s != '\t' && *s != '\n' && *s != '\r')
            return 0;
    return 1;
}

static void submit(App *a, InputBuf *in)
{
    char *text = input_to_utf8(in);
    input_clear(in);
    if (!input_blank(text))
        command_handle(a, text);
    free(text);
}

int app_run(void)
{
    setlocale(LC_ALL, "");
    signal(SIGPIPE, SIG_IGN);

    App a;
    InputBuf in;
    app_init(&a);
    input_init(&in);
    tui_init();

    /* 历史重建: 只回显, 不重放工具 */
    int bad = 0;
    history_load(&a, 50, &bad);
    if (bad > 0) {
        char *note = xasprintf("(history: %d corrupted line%s ignored)",
                               bad, bad > 1 ? "s" : "");
        app_add_message(&a, ROLE_ASSISTANT, note);
        free(note);
    }

    while (a.running) {
        tui_draw(&a, &in);

        wint_t wch;
        int rc = wget_wch(stdscr, &wch);
        if (rc == ERR)
            continue; /* 超时醒来: 刷新时钟 */

        if (rc == KEY_CODE_YES) {
            switch (wch) {
            case KEY_RESIZE:
                break;
            case KEY_BACKSPACE:
                input_backspace(&in);
                break;
            case KEY_ENTER:
                submit(&a, &in);
                break;
            case KEY_PPAGE:
                a.scroll += tui_chat_height();
                break;
            case KEY_NPAGE:
                a.scroll -= tui_chat_height();
                if (a.scroll < 0)
                    a.scroll = 0;
                break;
            case KEY_HOME:
                a.scroll = INT_MAX / 2; /* tui_draw 会收缩到最早消息 */
                break;
            case KEY_END:
                a.scroll = 0;
                break;
            default:
                break;
            }
        } else {
            switch (wch) {
            case 3: /* Ctrl+C: 清空输入区 */
                input_clear(&in);
                break;
            case L'\r': /* Enter: 提交 */
                submit(&a, &in);
                break;
            case L'\n': /* Ctrl+J: 换行 */
                input_push(&in, L'\n');
                break;
            case 127:
            case 8:
                input_backspace(&in);
                break;
            default:
                if (iswprint(wch) || wch == L'\t')
                    input_push(&in, (wchar_t)wch);
                break;
            }
        }
    }

    tui_shutdown();
    input_free(&in);
    app_free(&a);
    return 0;
}
