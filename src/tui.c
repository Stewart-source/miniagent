#include "tui.h"

#include <limits.h>
#include <ncursesw/curses.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "markdown.h"
#include "util.h"

void tui_init(void)
{
    initscr();
    raw();    /* Ctrl+C 作为普通按键送达, 不产生 SIGINT */
    noecho();
    nonl();   /* 区分 Enter(\r) 与 Ctrl+J(\n) */
    keypad(stdscr, TRUE);
    wtimeout(stdscr, 250); /* 定期醒来刷新时钟 */
    curs_set(1);

    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(CP_HEAD, COLOR_GREEN, -1);
        init_pair(CP_BOLD, COLOR_RED, -1);
        init_pair(CP_CODE, COLOR_BLUE, -1);
        init_pair(CP_BAR, COLOR_BLACK, COLOR_WHITE);
        init_pair(CP_BARDIR, COLOR_GREEN, COLOR_WHITE);
    }
}

void tui_shutdown(void)
{
    endwin();
}

int tui_chat_height(void)
{
    int h = LINES - INPUT_ROWS - 1;
    return h < 1 ? 1 : h;
}

/* 在 (y, x0) 处绘制一个带属性的行 */
static void draw_mline(int y, int x0, const MLine *l)
{
    int x = x0;
    for (size_t i = 0; i < l->len; i++) {
        if (x >= COLS)
            break;
        wchar_t ws[2] = { l->chars[i].ch, L'\0' };
        cchar_t cc;
        attr_t attr = (attr_t)l->chars[i].attr;
        setcchar(&cc, ws, attr, (short)PAIR_NUMBER(attr), NULL);
        mvadd_wch(y, x, &cc);
        int w = wcwidth(l->chars[i].ch);
        x += w < 1 ? 1 : w;
    }
}

/* 对话区: 每条消息 = 角色行 + 正文 + 空行分隔 */
static void draw_chat(App *a)
{
    int h = tui_chat_height();
    int width = COLS > 0 ? COLS : 1;

    size_t nm = a->nmsgs;
    MDoc *heads = xmalloc(nm * sizeof(MDoc));
    MDoc *bodies = xmalloc(nm * sizeof(MDoc));
    long total = 0;

    for (size_t i = 0; i < nm; i++) {
        char *h1 = xasprintf("%s:", role_display(a->msgs[i].role));
        heads[i] = md_render(h1, width, 0);
        free(h1);
        for (size_t k = 0; k < heads[i].nlines; k++)
            for (size_t c = 0; c < heads[i].lines[k].len; c++)
                heads[i].lines[k].chars[c].attr |= A_BOLD;

        bodies[i] = md_render(a->msgs[i].text, width,
                              a->msgs[i].role == ROLE_ASSISTANT);
        total += (long)heads[i].nlines + (long)bodies[i].nlines;
        if (i + 1 < nm)
            total += 1; /* 消息之间空一行 */
    }

    /* 收缩滚动量 */
    long max_scroll = total - h;
    if (max_scroll < 0)
        max_scroll = 0;
    if (a->scroll > max_scroll)
        a->scroll = (int)max_scroll;
    if (a->scroll < 0)
        a->scroll = 0;

    long top = total - h - a->scroll; /* 屏幕第 0 行对应的全局行号 */

    long idx = 0;
    for (size_t i = 0; i < nm; i++) {
        for (size_t k = 0; k < heads[i].nlines; k++, idx++)
            if (idx >= top && idx < top + h)
                draw_mline((int)(idx - top), 0, &heads[i].lines[k]);
        for (size_t k = 0; k < bodies[i].nlines; k++, idx++)
            if (idx >= top && idx < top + h)
                draw_mline((int)(idx - top), 0, &bodies[i].lines[k]);
        if (i + 1 < nm)
            idx++; /* 空行 */
    }

    for (size_t i = 0; i < nm; i++) {
        md_free(&heads[i]);
        md_free(&bodies[i]);
    }
    free(heads);
    free(bodies);
}

static void draw_status(void)
{
    int row = LINES - INPUT_ROWS - 1;
    if (row < 0)
        return;

    attron(COLOR_PAIR(CP_BAR));
    mvhline(row, 0, ' ', COLS);
    attroff(COLOR_PAIR(CP_BAR));

    char cwd[PATH_MAX];
    if (!getcwd(cwd, sizeof cwd))
        snprintf(cwd, sizeof cwd, "?");
    char *disp = path_tilde(cwd);

    int dirmax = COLS - 11; /* 给右侧时间留位置 */
    if (dirmax > 0) {
        attron(COLOR_PAIR(CP_BARDIR) | A_BOLD);
        mvaddnstr(row, 1, disp, dirmax);
        attroff(COLOR_PAIR(CP_BARDIR) | A_BOLD);
    }
    free(disp);

    char tbuf[16];
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    strftime(tbuf, sizeof tbuf, "%H:%M:%S", &tmv);
    if (COLS >= 10) {
        attron(COLOR_PAIR(CP_BAR));
        mvaddstr(row, COLS - 9, tbuf);
        attroff(COLOR_PAIR(CP_BAR));
    }
}

/* 输入区: 3 行, 以 "> " 开头, 自动换行, 只显示最后几行 */
static void draw_input(const InputBuf *in)
{
    int top = LINES - INPUT_ROWS;
    if (top < 0)
        top = 0;
    int width = COLS - 2;
    if (width < 1)
        width = 1;

    mvaddstr(top, 0, "> ");

    /* 把缓冲区按 '\n' 和显示宽度切成行, 记录每行起点与长度 */
    size_t nlines = 0, cap = 8;
    struct { size_t start, len; } *ls = xmalloc(cap * sizeof(*ls));

    size_t start = 0;
    int col = 0;
    for (size_t i = 0; i <= in->len; i++) {
        int brk = 0;
        int w = 0;
        if (i == in->len) {
            brk = 1;
        } else if (in->buf[i] == L'\n') {
            brk = 1;
        } else {
            w = wcwidth(in->buf[i]);
            if (w < 1)
                w = 1;
            if (col + w > width)
                brk = 2; /* 软换行: 当前字符属于下一行 */
        }
        if (brk) {
            if (nlines == cap) {
                cap *= 2;
                ls = xrealloc(ls, cap * sizeof(*ls));
            }
            ls[nlines].start = start;
            ls[nlines].len = i - start;
            nlines++;
            start = (brk == 1) ? i + 1 : i;
            col = 0;
            if (brk == 2)
                col = w;
        } else {
            col += w;
        }
    }

    /* 只显示最后 INPUT_ROWS 行 */
    size_t first = nlines > INPUT_ROWS ? nlines - INPUT_ROWS : 0;
    int cy = top, cx = 2;
    for (size_t li = first; li < nlines; li++) {
        int y = top + (int)(li - first);
        int x = 2;
        for (size_t i = 0; i < ls[li].len; i++) {
            wchar_t ch = in->buf[ls[li].start + i];
            wchar_t ws[2] = { ch, L'\0' };
            cchar_t cc;
            setcchar(&cc, ws, A_NORMAL, 0, NULL);
            mvadd_wch(y, x, &cc);
            int w = wcwidth(ch);
            x += w < 1 ? 1 : w;
        }
        cy = y;
        cx = x;
    }

    free(ls);
    move(cy, cx); /* 光标始终回到输入区末尾 */
}

void tui_draw(App *a, const InputBuf *in)
{
    erase();
    draw_chat(a);
    draw_status();
    draw_input(in);
    refresh();
}
