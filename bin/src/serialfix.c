/*
 * libserialfix: lets Wine drive a serial port at non-standard baud rates on macOS.
 *
 * macOS only takes "traditional" speeds through tcsetattr(); anything else
 * (10400 baud for a K-line, for example) has to be set with the IOSSIOSPEED
 * ioctl. Wine does not know about that ioctl. This library is inserted into
 * Wine (DYLD_INSERT_LIBRARIES) and wraps tcsetattr()/tcgetattr():
 *
 *   tcsetattr with a speed the driver rejects -> apply the other settings at a
 *   standard placeholder speed, then set the real speed with IOSSIOSPEED.
 *
 *   tcgetattr -> report the custom speed back, so Wine's read-modify-write of
 *   the port settings keeps it.
 *
 * It goes together with bin/patch_ntdll.py, which stops Wine rejecting unknown
 * speeds before it ever calls tcsetattr.
 *
 * Log: set SERIALFIX_LOG=/path/to/file to record every speed change.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <termios.h>
#include <unistd.h>
#include <IOKit/serial/ioss.h>

#define PLACEHOLDER_SPEED B9600
#define MAX_PORTS 16

struct port_state { dev_t dev; speed_t custom; };
static struct port_state ports[MAX_PORTS];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static void logf_(const char *fmt, ...)
{
    const char *path = getenv("SERIALFIX_LOG");
    char line[512];
    struct timeval tv;
    struct tm tm;
    va_list ap;
    int fd, n;

    if (!path || !*path) return;
    gettimeofday(&tv, NULL);
    localtime_r(&tv.tv_sec, &tm);
    n = snprintf(line, sizeof(line), "%02d:%02d:%02d.%03d [%d] ", tm.tm_hour, tm.tm_min, tm.tm_sec,
                 (int)(tv.tv_usec / 1000), (int)getpid());
    va_start(ap, fmt);
    n += vsnprintf(line + n, sizeof(line) - n - 1, fmt, ap);
    va_end(ap);
    if (n > (int)sizeof(line) - 2) n = sizeof(line) - 2;
    line[n++] = '\n';
    fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) { (void)!write(fd, line, n); close(fd); }
}

/* Only character devices (real serial ports) are tracked. */
static int port_dev(int fd, dev_t *dev)
{
    struct stat st;
    if (fstat(fd, &st) || !S_ISCHR(st.st_mode)) return 0;
    *dev = st.st_rdev;
    return 1;
}

static speed_t get_custom(dev_t dev)
{
    speed_t ret = 0;
    int i;
    pthread_mutex_lock(&lock);
    for (i = 0; i < MAX_PORTS; i++)
        if (ports[i].custom && ports[i].dev == dev) { ret = ports[i].custom; break; }
    pthread_mutex_unlock(&lock);
    return ret;
}

static void set_custom(dev_t dev, speed_t speed)
{
    int i, free_slot = -1;
    pthread_mutex_lock(&lock);
    for (i = 0; i < MAX_PORTS; i++) {
        if (ports[i].custom && ports[i].dev == dev) { ports[i].custom = speed; goto done; }
        if (!ports[i].custom && free_slot < 0) free_slot = i;
    }
    if (speed && free_slot >= 0) { ports[free_slot].dev = dev; ports[free_slot].custom = speed; }
done:
    pthread_mutex_unlock(&lock);
}

/* Speeds the macOS serial layer takes through tcsetattr(). */
static int is_standard(speed_t s)
{
    switch (s) {
    case 0: case 50: case 75: case 110: case 134: case 150: case 200: case 300: case 600:
    case 1200: case 1800: case 2400: case 4800: case 7200: case 9600: case 14400: case 19200:
    case 28800: case 38400: case 57600: case 76800: case 115200: case 230400:
        return 1;
    }
    return 0;
}

static int fix_tcsetattr(int fd, int actions, const struct termios *t)
{
    struct termios copy;
    speed_t want;
    dev_t dev;
    int err, taken_as_is;

    if (!t || !port_dev(fd, &dev)) return tcsetattr(fd, actions, t);
    want = t->c_ospeed;

    if (is_standard(want)) {
        int ret = tcsetattr(fd, actions, t);
        if (ret == 0 && get_custom(dev)) {
            logf_("fd %d: back to standard speed %lu baud", fd, (unsigned long)want);
            set_custom(dev, 0);
        }
        return ret;
    }

    /* Non-standard speed. The driver may take it as it is (when that custom
     * speed is already active, or on a pty); otherwise apply the other
     * settings at a placeholder speed first. */
    taken_as_is = (tcsetattr(fd, actions, t) == 0);
    if (!taken_as_is) {
        err = errno;
        if (err != EINVAL) { errno = err; return -1; }
        copy = *t;
        copy.c_ispeed = copy.c_ospeed = PLACEHOLDER_SPEED;
        if (tcsetattr(fd, actions, &copy) != 0) {
            logf_("fd %d: tcsetattr failed even at a standard speed: %s", fd, strerror(errno));
            errno = err;
            return -1;
        }
    }
    if (ioctl(fd, IOSSIOSPEED, &want) != 0) {
        err = errno;
        if (!(taken_as_is && err == ENOTTY)) {   /* ENOTTY: not a real serial port (a pty) */
            logf_("fd %d: IOSSIOSPEED %lu baud FAILED: %s", fd, (unsigned long)want, strerror(err));
            errno = err;
            return -1;
        }
    }
    if (get_custom(dev) != want)
        logf_("fd %d: custom speed %lu baud set%s", fd, (unsigned long)want,
              taken_as_is ? " (driver took it directly)" : "");
    set_custom(dev, want);
    return 0;
}

static int fix_tcgetattr(int fd, struct termios *t)
{
    dev_t dev;
    speed_t custom;
    int ret = tcgetattr(fd, t);

    if (ret == 0 && t && port_dev(fd, &dev) && (custom = get_custom(dev)))
        t->c_ispeed = t->c_ospeed = custom;
    return ret;
}

#define INTERPOSE(replacement, original) \
    __attribute__((used)) static const struct { const void *r; const void *o; } interpose_##original \
    __attribute__((section("__DATA,__interpose"))) = { (const void *)&replacement, (const void *)&original }

INTERPOSE(fix_tcsetattr, tcsetattr);
INTERPOSE(fix_tcgetattr, tcgetattr);
