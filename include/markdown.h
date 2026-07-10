#ifndef MARKDOWN_H
#define MARKDOWN_H

#include <stddef.h>
#include <wchar.h>

/* 一个带 ncurses 属性的显示字符 */
typedef struct {
    wchar_t ch;
    int attr;
} MChar;

/* 一个折行后的屏幕行 */
typedef struct {
    MChar *chars;
    size_t len;
} MLine;

typedef struct {
    MLine *lines;
    size_t nlines;
} MDoc;

/* 把 UTF-8 文本渲染为显示宽度不超过 width 的屏幕行数组.
   markdown 非零时应用 标题/加重/行内代码 三条规则 */
MDoc md_render(const char *utf8, int width, int markdown);
void md_free(MDoc *doc);

#endif
