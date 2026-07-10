#include "tools.h"

#include <errno.h>
#include <fcntl.h>
#include <ncursesw/curses.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "util.h"

#define MAX_OUTPUT (16 * 1024) /* 命令输出/超长内容截断上限 */

void tool_result_free(ToolResult *r)
{
    free(r->err_msg);
    free(r->output);
    r->err_msg = NULL;
    r->output = NULL;
}

static ToolResult fail(const char *code, const char *msg)
{
    ToolResult r = { 0 };
    r.ok = false;
    r.err_code = code;
    r.err_msg = xstrdup(msg);
    return r;
}

/* ---------------- 文本文件判定 ---------------- */

/* 兜底方案: 前 1KB 含 NUL 字节视为二进制 */
static int looks_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    unsigned char buf[1024];
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    for (size_t i = 0; i < n; i++)
        if (buf[i] == '\0')
            return 0;
    return 1;
}

/* 用 file --mime-type -b 判断; file 不可用时退回启发式 */
static int is_text_file(const char *path)
{
    int fds[2];
    if (pipe(fds) != 0)
        return looks_text(path);

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return looks_text(path);
    }
    if (pid == 0) {
        dup2(fds[1], STDOUT_FILENO);
        close(fds[0]);
        close(fds[1]);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0)
            dup2(devnull, STDERR_FILENO);
        execlp("file", "file", "--mime-type", "-b", path, (char *)NULL);
        _exit(127);
    }
    close(fds[1]);

    char mime[128] = { 0 };
    size_t got = 0;
    ssize_t n;
    while (got < sizeof mime - 1 &&
           (n = read(fds[0], mime + got, sizeof mime - 1 - got)) > 0)
        got += (size_t)n;
    close(fds[0]);

    int status = 0;
    waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return looks_text(path); /* file 跑失败, 退回启发式 */

    mime[strcspn(mime, "\n")] = '\0';
    return strncmp(mime, "text/", 5) == 0 ||
           strcmp(mime, "inode/x-empty") == 0 ||
           strcmp(mime, "application/json") == 0;
}

/* ---------------- read_file ---------------- */

ToolResult tool_read_file(const char *path, int start, int end, bool whole)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        if (errno == ENOENT || errno == ENOTDIR)
            return fail("not_found", "not found");
        if (errno == EACCES)
            return fail("permission_denied", "permission denied");
        return fail("invalid_argument", strerror(errno));
    }
    if (!S_ISREG(st.st_mode))
        return fail("invalid_argument", "not a regular file");
    if (access(path, R_OK) != 0)
        return fail("permission_denied", "permission denied");

    if (!whole) {
        if (start < 1 || end < start)
            return fail("invalid_argument", "invalid line range");
        if (end - start + 1 > 500)
            return fail("too_many_lines", "more than 500 lines requested");
    }

    if (!is_text_file(path))
        return fail("not_text", "not a text file");

    FILE *f = fopen(path, "r");
    if (!f) {
        if (errno == EACCES)
            return fail("permission_denied", "permission denied");
        return fail("invalid_argument", strerror(errno));
    }

    size_t cap = 4096, len = 0;
    char *out = xmalloc(cap);
    out[0] = '\0';

    char *line = NULL;
    size_t lcap = 0;
    int lineno = 0, first = 0, last = 0;
    ssize_t n;
    ToolResult r = { 0 };

    while ((n = getline(&line, &lcap, f)) != -1) {
        lineno++;
        if (whole && lineno > 100) {
            free(line);
            free(out);
            fclose(f);
            return fail("too_many_lines", "file has more than 100 lines");
        }
        if (!whole && lineno < start)
            continue;
        if (!whole && lineno > end)
            break;

        if (!first)
            first = lineno;
        last = lineno;
        while (len + (size_t)n + 1 > cap) {
            cap *= 2;
            out = xrealloc(out, cap);
        }
        memcpy(out + len, line, (size_t)n);
        len += (size_t)n;
        out[len] = '\0';
    }
    free(line);
    fclose(f);

    /* 去掉结尾换行, 显示更整齐 */
    if (len && out[len - 1] == '\n')
        out[--len] = '\0';

    r.ok = true;
    r.output = out;
    r.start_line = first;
    r.end_line = last;
    return r;
}

/* ---------------- write_file ---------------- */

ToolResult tool_write_file(const char *path, const char *content)
{
    FILE *f = fopen(path, "a");
    if (!f) {
        if (errno == EACCES || errno == EPERM || errno == EROFS)
            return fail("permission_denied", "permission denied");
        if (errno == ENOENT || errno == ENOTDIR)
            return fail("not_found", "directory not found");
        if (errno == EISDIR)
            return fail("invalid_argument", "is a directory");
        return fail("invalid_argument", strerror(errno));
    }

    if (fputs(content, f) == EOF || fputc('\n', f) == EOF) {
        fclose(f);
        return fail("invalid_argument", "write error");
    }
    if (fclose(f) != 0)
        return fail("invalid_argument", "write error");

    ToolResult r = { 0 };
    r.ok = true;
    r.bytes = (long)strlen(content) + 1; /* 含补上的换行 */
    return r;
}

/* ---------------- exec_cmd ---------------- */

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

ToolResult tool_exec_cmd(const char *cmd, int timeout_sec)
{
    int fds[2];
    if (pipe(fds) != 0)
        return fail("invalid_argument", strerror(errno));

    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return fail("invalid_argument", strerror(errno));
    }
    if (pid == 0) {
        setpgid(0, 0); /* 独立进程组, 便于超时后连孙进程一起杀 */
        dup2(fds[1], STDOUT_FILENO);
        dup2(fds[1], STDERR_FILENO);
        close(fds[0]);
        close(fds[1]);
        int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0)
            dup2(devnull, STDIN_FILENO);
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        signal(SIGPIPE, SIG_DFL);
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }
    setpgid(pid, pid); /* 父子都设, 避免竞态 */
    close(fds[1]);

    char *out = xmalloc(MAX_OUTPUT + 1);
    size_t len = 0;
    bool truncated = false, timed_out = false;
    long deadline = now_ms() + timeout_sec * 1000L;

    for (;;) {
        long remain = deadline - now_ms();
        if (remain <= 0) {
            timed_out = true;
            break;
        }
        struct pollfd pf = { fds[0], POLLIN, 0 };
        int pr = poll(&pf, 1, (int)remain);
        if (pr == 0) {
            timed_out = true;
            break;
        }
        if (pr < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        char buf[4096];
        ssize_t n = read(fds[0], buf, sizeof buf);
        if (n == 0)
            break; /* 所有写端已关闭 */
        if (n < 0) {
            if (errno == EINTR)
                continue;
            break;
        }
        size_t room = MAX_OUTPUT - len;
        size_t take = (size_t)n < room ? (size_t)n : room;
        if (take) {
            memcpy(out + len, buf, take);
            len += take;
        }
        if ((size_t)n > take)
            truncated = true; /* 超出上限的部分丢弃, 但继续排空管道 */
    }
    close(fds[0]);
    out[len] = '\0';

    ToolResult r = { 0 };
    int status = 0;
    if (timed_out) {
        kill(-pid, SIGKILL); /* 杀掉整个进程组 */
        waitpid(pid, &status, 0);
        r.ok = false;
        r.err_code = "timeout";
        r.err_msg = xstrdup("command timeout");
        r.timed_out = true;
        r.output = out;
        r.truncated = truncated;
        return r;
    }

    waitpid(pid, &status, 0);
    if (WIFEXITED(status))
        r.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        r.exit_code = 128 + WTERMSIG(status);
    else
        r.exit_code = -1;

    r.ok = (r.exit_code == 0);
    r.output = out;
    r.truncated = truncated;
    return r;
}

/* ---------------- exec_input ---------------- */

ToolResult tool_exec_input(const char *cmd)
{
    const char *logpath = "/tmp/mini_agent_exec.log";
    unlink(logpath);

    /* 暂停 ncurses, 把终端交还给子程序 */
    def_prog_mode();
    endwin();

    struct sigaction ign = { 0 }, oint, oquit;
    ign.sa_handler = SIG_IGN;
    sigaction(SIGINT, &ign, &oint);
    sigaction(SIGQUIT, &ign, &oquit);

    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGINT, SIG_DFL);
        signal(SIGQUIT, SIG_DFL);
        execlp("script", "script", "-q", "-e", "-c", cmd, logpath,
               (char *)NULL);
        _exit(127);
    }

    int status = 0;
    if (pid > 0)
        waitpid(pid, &status, 0);

    sigaction(SIGINT, &oint, NULL);
    sigaction(SIGQUIT, &oquit, NULL);

    /* 恢复 ncurses */
    reset_prog_mode();
    refresh();

    if (pid < 0)
        return fail("invalid_argument", "fork failed");

    ToolResult r = { 0 };
    if (WIFEXITED(status))
        r.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status))
        r.exit_code = 128 + WTERMSIG(status);
    else
        r.exit_code = -1;

    if (r.exit_code == 127)
        return fail("invalid_argument", "failed to run script(1)");

    /* 读取会话记录, 去掉 \r, 截断到上限 */
    char *out = xmalloc(MAX_OUTPUT + 1);
    size_t len = 0;
    FILE *f = fopen(logpath, "r");
    if (f) {
        int c;
        while ((c = fgetc(f)) != EOF) {
            if (c == '\r')
                continue;
            if (len >= MAX_OUTPUT) {
                r.truncated = true;
                break;
            }
            out[len++] = (char)c;
        }
        fclose(f);
    }
    out[len] = '\0';
    unlink(logpath);

    r.ok = (r.exit_code == 0);
    r.output = out;
    return r;
}
