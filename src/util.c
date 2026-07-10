#include "util.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) {
        fprintf(stderr, "mini-agent: out of memory\n");
        exit(1);
    }
    return p;
}

void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n ? n : 1);
    if (!q) {
        fprintf(stderr, "mini-agent: out of memory\n");
        exit(1);
    }
    return q;
}

char *xstrdup(const char *s)
{
    return xstrndup(s, strlen(s));
}

char *xstrndup(const char *s, size_t n)
{
    char *p = xmalloc(n + 1);
    memcpy(p, s, n);
    p[n] = '\0';
    return p;
}

char *xasprintf(const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0)
        n = 0;
    char *p = xmalloc((size_t)n + 1);
    vsnprintf(p, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    return p;
}

char *path_tilde(const char *path)
{
    const char *home = getenv("HOME");
    if (home && *home) {
        size_t hl = strlen(home);
        /* 去掉 home 末尾多余的 '/' */
        while (hl > 1 && home[hl - 1] == '/')
            hl--;
        if (strncmp(path, home, hl) == 0 &&
            (path[hl] == '\0' || path[hl] == '/'))
            return xasprintf("~%s", path + hl);
    }
    return xstrdup(path);
}

char *json_escape(const char *s)
{
    /* 最坏情况: 每个字符变成 \uXXXX (6 字节) */
    size_t cap = strlen(s) * 6 + 1;
    char *out = xmalloc(cap);
    size_t o = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        switch (*p) {
        case '"':  out[o++] = '\\'; out[o++] = '"';  break;
        case '\\': out[o++] = '\\'; out[o++] = '\\'; break;
        case '\n': out[o++] = '\\'; out[o++] = 'n';  break;
        case '\r': out[o++] = '\\'; out[o++] = 'r';  break;
        case '\t': out[o++] = '\\'; out[o++] = 't';  break;
        case '\b': out[o++] = '\\'; out[o++] = 'b';  break;
        case '\f': out[o++] = '\\'; out[o++] = 'f';  break;
        default:
            if (*p < 0x20)
                o += (size_t)sprintf(out + o, "\\u%04x", *p);
            else
                out[o++] = (char)*p;
        }
    }
    out[o] = '\0';
    return out;
}

/* 把 unicode 码点编码为 UTF-8, 返回写入的字节数 */
static size_t utf8_encode(unsigned long cp, char *out)
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

static int hex4(const char *p, unsigned long *out)
{
    unsigned long v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9')      v |= (unsigned long)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned long)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned long)(c - 'A' + 10);
        else return -1;
    }
    *out = v;
    return 0;
}

char *json_get_string(const char *json, const char *key)
{
    char pat[64];
    snprintf(pat, sizeof pat, "\"%s\"", key);

    const char *p = json;
    while ((p = strstr(p, pat)) != NULL) {
        const char *q = p + strlen(pat);
        p++; /* 下次从后一位继续找 */
        while (*q == ' ' || *q == '\t')
            q++;
        if (*q != ':')
            continue;
        q++;
        while (*q == ' ' || *q == '\t')
            q++;
        if (*q != '"')
            continue;
        q++;

        char *out = xmalloc(strlen(q) + 1);
        size_t o = 0;
        while (*q && *q != '"') {
            if (*q != '\\') {
                out[o++] = *q++;
                continue;
            }
            q++;
            switch (*q) {
            case '"':  out[o++] = '"';  q++; break;
            case '\\': out[o++] = '\\'; q++; break;
            case '/':  out[o++] = '/';  q++; break;
            case 'n':  out[o++] = '\n'; q++; break;
            case 'r':  out[o++] = '\r'; q++; break;
            case 't':  out[o++] = '\t'; q++; break;
            case 'b':  out[o++] = '\b'; q++; break;
            case 'f':  out[o++] = '\f'; q++; break;
            case 'u': {
                unsigned long cp;
                if (hex4(q + 1, &cp) != 0) {
                    free(out);
                    return NULL;
                }
                q += 5;
                /* 代理对 */
                if (cp >= 0xD800 && cp <= 0xDBFF &&
                    q[0] == '\\' && q[1] == 'u') {
                    unsigned long lo;
                    if (hex4(q + 2, &lo) == 0 &&
                        lo >= 0xDC00 && lo <= 0xDFFF) {
                        cp = 0x10000 +
                             ((cp - 0xD800) << 10) + (lo - 0xDC00);
                        q += 6;
                    }
                }
                o += utf8_encode(cp, out + o);
                break;
            }
            default:
                free(out);
                return NULL; /* 非法转义, 视为损坏 */
            }
        }
        if (*q != '"') { /* 字符串未闭合 */
            free(out);
            return NULL;
        }
        out[o] = '\0';
        return out;
    }
    return NULL;
}
