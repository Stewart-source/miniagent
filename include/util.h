#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>

/* 内存分配失败直接退出, 避免到处判空 */
void *xmalloc(size_t n);
void *xrealloc(void *p, size_t n);
char *xstrdup(const char *s);
char *xstrndup(const char *s, size_t n);

/* printf 风格拼接, 返回 malloc 的字符串 */
char *xasprintf(const char *fmt, ...)
    __attribute__((format(printf, 1, 2)));

/* 把 path 中的家目录前缀替换为 ~, 返回 malloc 的字符串 */
char *path_tilde(const char *path);

/* JSON 字符串转义(不含两侧引号), 返回 malloc 的字符串 */
char *json_escape(const char *s);

/* 从一行 JSON 对象文本中取出字符串字段的值(已反转义).
   只做本项目历史文件所需的最小解析, 找不到或损坏返回 NULL */
char *json_get_string(const char *json, const char *key);

#endif
