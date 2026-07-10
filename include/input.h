#ifndef INPUT_H
#define INPUT_H

#include <stddef.h>
#include <wchar.h>

/* 输入缓冲区: 宽字符, 只支持在末尾追加/删除 */
typedef struct {
    wchar_t *buf;
    size_t len, cap;
} InputBuf;

void input_init(InputBuf *in);
void input_free(InputBuf *in);
void input_clear(InputBuf *in);
void input_push(InputBuf *in, wchar_t ch);
void input_backspace(InputBuf *in);

/* 转成 UTF-8, 返回 malloc 的字符串 */
char *input_to_utf8(const InputBuf *in);

#endif
