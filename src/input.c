#include "input.h"

#include <stdlib.h>
#include <string.h>

#include "util.h"

void input_init(InputBuf *in)
{
    in->buf = NULL;
    in->len = in->cap = 0;
}

void input_free(InputBuf *in)
{
    free(in->buf);
    in->buf = NULL;
    in->len = in->cap = 0;
}

void input_clear(InputBuf *in)
{
    in->len = 0;
}

void input_push(InputBuf *in, wchar_t ch)
{
    if (in->len == in->cap) {
        in->cap = in->cap ? in->cap * 2 : 64;
        in->buf = xrealloc(in->buf, in->cap * sizeof(wchar_t));
    }
    in->buf[in->len++] = ch;
}

void input_backspace(InputBuf *in)
{
    if (in->len > 0)
        in->len--;
}

char *input_to_utf8(const InputBuf *in)
{
    /* UTF-8 中一个宽字符最多 4 字节 */
    size_t cap = in->len * 4 + 1;
    char *out = xmalloc(cap);
    size_t o = 0;
    mbstate_t st;
    memset(&st, 0, sizeof st);
    for (size_t i = 0; i < in->len; i++) {
        size_t n = wcrtomb(out + o, in->buf[i], &st);
        if (n == (size_t)-1) {
            out[o++] = '?';
            memset(&st, 0, sizeof st);
        } else {
            o += n;
        }
    }
    out[o] = '\0';
    return out;
}
