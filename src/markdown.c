#include "markdown.h"

#include <ncursesw/curses.h>
#include <stdlib.h>
#include <string.h>
#include <wctype.h>

#include "tui.h"
#include "util.h"

static int char_width(wchar_t ch)
{
    int w = wcwidth(ch);
    return w < 1 ? 1 : w;
}

static void push_line(MDoc *d, size_t *cap, const MChar *src, size_t len)
{
    if (d->nlines == *cap) {
        *cap = *cap ? *cap * 2 : 8;
        d->lines = xrealloc(d->lines, *cap * sizeof(MLine));
    }
    MLine *l = &d->lines[d->nlines++];
    l->len = len;
    l->chars = NULL;
    if (len) {
        l->chars = xmalloc(len * sizeof(MChar));
        memcpy(l->chars, src, len * sizeof(MChar));
    }
}

/* 追加一个字符, 顺便把 tab 展开、控制字符替换掉 */
static void emit(MChar *out, size_t *on, wchar_t ch, int attr)
{
    if (ch == L'\t') {
        for (int i = 0; i < 4; i++)
            out[(*on)++] = (MChar){ L' ', attr };
        return;
    }
    if (ch != L' ' && !iswprint(ch))
        ch = L'?';
    out[(*on)++] = (MChar){ ch, attr };
}

/* 渲染一个逻辑行并按 width 折行加入 doc */
static void render_line(MDoc *d, size_t *cap, const wchar_t *s, size_t len,
                        int width, int markdown)
{
    /* tab 展开最多 4 倍 */
    MChar *out = xmalloc((len * 4 + 4) * sizeof(MChar));
    size_t on = 0;

    int heading = markdown &&
        ((len >= 2 && s[0] == L'#' && s[1] == L' ') ||
         (len >= 3 && s[0] == L'#' && s[1] == L'#' && s[2] == L' '));

    if (!markdown) {
        for (size_t i = 0; i < len; i++)
            emit(out, &on, s[i], 0);
    } else {
        /* 标题行整行绿色, 但仍然剥掉 ** __ ` 记号 */
        int head_attr = COLOR_PAIR(CP_HEAD) | A_BOLD;
        int bold = 0, code = 0;
        for (size_t i = 0; i < len;) {
            if (!code && i + 1 < len &&
                ((s[i] == L'*' && s[i + 1] == L'*') ||
                 (s[i] == L'_' && s[i + 1] == L'_'))) {
                bold = !bold;
                i += 2;
                continue;
            }
            if (s[i] == L'`') {
                code = !code;
                i++;
                continue;
            }
            int attr;
            if (heading)
                attr = head_attr;
            else if (code)
                attr = COLOR_PAIR(CP_CODE);
            else if (bold)
                attr = COLOR_PAIR(CP_BOLD) | A_BOLD;
            else
                attr = 0;
            emit(out, &on, s[i], attr);
            i++;
        }
    }

    /* 按显示宽度折行 */
    size_t i = 0;
    do {
        size_t j = i;
        int col = 0;
        while (j < on) {
            int w = char_width(out[j].ch);
            if (col + w > width)
                break;
            col += w;
            j++;
        }
        if (j == i && j < on)
            j++; /* 单个字符都放不下时至少前进, 避免死循环 */
        push_line(d, cap, out + i, j - i);
        i = j;
    } while (i < on);

    free(out);
}

/* UTF-8 转宽字符; 遇到非法序列按单字节替换, 保证不会失败 */
static wchar_t *to_wide(const char *utf8, size_t *outlen)
{
    size_t n = mbstowcs(NULL, utf8, 0);
    if (n != (size_t)-1) {
        wchar_t *w = xmalloc((n + 1) * sizeof(wchar_t));
        mbstowcs(w, utf8, n + 1);
        *outlen = n;
        return w;
    }
    /* 兜底: 逐字节转换 */
    size_t bl = strlen(utf8);
    wchar_t *w = xmalloc((bl + 1) * sizeof(wchar_t));
    for (size_t i = 0; i < bl; i++)
        w[i] = (unsigned char)utf8[i] < 0x80 ? (wchar_t)utf8[i] : L'?';
    w[bl] = L'\0';
    *outlen = bl;
    return w;
}

MDoc md_render(const char *utf8, int width, int markdown)
{
    if (width < 1)
        width = 1;

    MDoc doc = { NULL, 0 };
    size_t cap = 0;

    size_t wl;
    wchar_t *w = to_wide(utf8, &wl);

    wchar_t *p = w;
    for (;;) {
        wchar_t *nl = wcschr(p, L'\n');
        size_t len = nl ? (size_t)(nl - p) : wcslen(p);
        render_line(&doc, &cap, p, len, width, markdown);
        if (!nl)
            break;
        p = nl + 1;
    }

    free(w);
    return doc;
}

void md_free(MDoc *doc)
{
    for (size_t i = 0; i < doc->nlines; i++)
        free(doc->lines[i].chars);
    free(doc->lines);
    doc->lines = NULL;
    doc->nlines = 0;
}
