/* TEST ONLY: makes a pty look enough like a serial port for a dry run.
 * Fakes the modem-line and break ioctls a pty lacks, and logs them with times. */
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <unistd.h>

static void note(const char *what)
{
    const char *path = getenv("PTYTEST_LOG");
    char line[128];
    struct timeval tv;
    int fd, n;
    if (!path) return;
    gettimeofday(&tv, NULL);
    n = snprintf(line, sizeof(line), "%ld.%03d %s\n", (long)tv.tv_sec, (int)(tv.tv_usec / 1000), what);
    fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { (void)!write(fd, line, n); close(fd); }
}

static int fix_ioctl(int fd, unsigned long req, ...)
{
    va_list ap;
    void *arg;
    int ret, err;
    va_start(ap, req);
    arg = va_arg(ap, void *);
    va_end(ap);
    ret = ioctl(fd, req, arg);
    if (ret == 0) return 0;
    err = errno;
    if (err != ENOTTY) { errno = err; return ret; }
    switch (req) {
    case TIOCMGET: *(int *)arg = TIOCM_DTR | TIOCM_RTS | TIOCM_CTS | TIOCM_DSR; return 0;
    case TIOCMSET: case TIOCMBIS: case TIOCMBIC: case TIOCSDTR: case TIOCCDTR: return 0;
    case TIOCSBRK: note("BREAK on"); return 0;
    case TIOCCBRK: note("BREAK off"); return 0;
    }
    errno = err;
    return ret;
}

__attribute__((used)) static const struct { const void *r; const void *o; } interpose_ioctl
    __attribute__((section("__DATA,__interpose"))) = { (const void *)&fix_ioctl, (const void *)&ioctl };
