// Crash protection.
//
// NickelHook's failsafe only covers the first few seconds after the library
// loads. Almost everything this mod does happens later, when Home is built and
// drawn, so a bug there (or a bad home.json, or a firmware change) could crash
// Nickel on every boot. This file guards against that:
//
//  - Each start adds one to .adds/nickelgrid/.starts. Once Home has run for
//    NHUI_GOOD_SECS, or Nickel quits cleanly, the count goes back to 0.
//  - A start that finds NHUI_MAX_STARTS starts that never got that far goes
//    into safe mode: it writes .adds/nickelgrid/safe-mode (saying why) and
//    turns the mod off for as long as that file is there. Installing a
//    different build of the mod also ends safe mode, so a fix gets tried
//    straight away. Builds are told apart by the library's size and date:
//    installing keeps the date the build was made, which can be older than
//    the crash, so "newer" would not do.
//  - An empty .adds/nickelgrid/disable turns the mod off on purpose, keeping
//    it installed and its settings as they are.
//
// Off means loaded but inert: this runs before NickelHook sets any hook, and
// then there are none to set (nhui_off, nhui_check_first in nickelgrid.cc).

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <QCoreApplication>
#include <QObject>
#include <QTimer>

#include <NickelHook.h>
#include "safety.h"

#define NHUI_DIR        "/mnt/onboard/.adds/nickelgrid"
#define NHUI_STARTS     NHUI_DIR "/.starts"
#define NHUI_SAFE_MODE  NHUI_DIR "/safe-mode"
#define NHUI_DISABLE    NHUI_DIR "/disable"
#define NHUI_SAFE_BUILD NHUI_DIR "/.safe-mode-build" // which build safe mode turned off
#define NHUI_MAX_STARTS 3
#define NHUI_GOOD_SECS  45

bool nhui_off = false;

static int nhui_read_starts() {
    // Parsed by hand: fscanf and strtol bind to glibc 2.38 symbols here, and
    // the firmware has 2.35.
    const int fd = open(NHUI_STARTS, O_RDONLY);
    if (fd < 0)
        return 0;
    char buf[16] = {0};
    const ssize_t len = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (len < 1 || buf[0] < '0' || buf[0] > '9')
        return 1; // damaged, likely by a crash or a flat battery: count one bad start
    int n = 0;
    for (ssize_t i = 0; i < len && buf[i] >= '0' && buf[i] <= '9' && n < 1000; i++)
        n = n * 10 + (buf[i] - '0');
    return n;
}

// Small writes, flushed to the card straight away: the next start may come
// after a crash or a pulled battery.
static void nhui_write_file(const char *path, const char *text) {
    char tmp[PATH_MAX];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    const int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        nh_log("safety: could not write %s: %s", path, strerror(errno));
        return;
    }
    const size_t len = strlen(text);
    const bool ok = write(fd, text, len) == (ssize_t)len;
    const bool flushed = !fsync(fd);
    if (close(fd) || !flushed || !ok || rename(tmp, path)) {
        nh_log("safety: could not write %s", path);
        unlink(tmp);
    }
}

static void nhui_write_starts(int n) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d\n", n);
    nhui_write_file(NHUI_STARTS, buf);
}

// "<size> <date>" of this library file, or "" if it cannot be found. While
// NickelHook's failsafe is armed the file has been moved from imageformats/
// to <parent>/<name>.failsafe.
static void nhui_build_id(char *out, size_t n) {
    out[0] = 0;
    Dl_info info;
    if (!dladdr((void *)&nhui_build_id, &info) || !info.dli_fname)
        return;
    struct stat st;
    if (stat(info.dli_fname, &st)) {
        char a[PATH_MAX], b[PATH_MAX], path[PATH_MAX];
        snprintf(a, sizeof(a), "%s", info.dli_fname);
        snprintf(b, sizeof(b), "%s", info.dli_fname);
        snprintf(path, sizeof(path), "%s/%s.failsafe", dirname(dirname(a)), basename(b));
        if (stat(path, &st))
            return;
    }
    snprintf(out, n, "%lld %lld\n", (long long)st.st_size, (long long)st.st_mtime);
}

static bool nhui_same_file_text(const char *path, const char *text) {
    const int fd = open(path, O_RDONLY);
    if (fd < 0)
        return false;
    char buf[64] = {0};
    const ssize_t len = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    return len > 0 && !strcmp(buf, text);
}

void nhui_safety_init() {
    struct stat st;
    // A new install has no folder yet, and the first start counts too.
    if (!stat("/mnt/onboard/.kobo", &st)) {
        mkdir("/mnt/onboard/.adds", 0755);
        mkdir(NHUI_DIR, 0755);
    }
    if (!stat(NHUI_DISABLE, &st)) {
        nhui_off = true;
        nh_log("safety: %s exists, the mod is off (delete it and restart to turn it back on)", NHUI_DISABLE);
        return;
    }

    char build[64];
    nhui_build_id(build, sizeof(build));
    if (!stat(NHUI_SAFE_MODE, &st)) {
        if (build[0] && !nhui_same_file_text(NHUI_SAFE_BUILD, build)) {
            nh_log("safety: a different build is installed, leaving safe mode");
            unlink(NHUI_SAFE_MODE);
            unlink(NHUI_SAFE_BUILD);
            nhui_write_starts(0);
        } else {
            nhui_off = true;
            nh_log("safety: in safe mode, the mod is off (delete %s or install a different build to try again)", NHUI_SAFE_MODE);
            return;
        }
    }

    const int n = nhui_read_starts();
    if (n >= NHUI_MAX_STARTS) {
        nhui_off = true;
        char msg[512];
        snprintf(msg, sizeof(msg),
                 "NickelGrid turned itself off: Nickel stopped %d times in a row before\n"
                 "Home had run for %d seconds, so it may be crashing because of this mod.\n"
                 "\n"
                 "Your layout and settings are kept. To try again, delete this file and\n"
                 "restart the Kobo, or install a different build of the mod.\n",
                 n, NHUI_GOOD_SECS);
        nhui_write_file(NHUI_SAFE_MODE, msg);
        nhui_write_file(NHUI_SAFE_BUILD, build);
        nhui_write_starts(0);
        nh_log("safety: %d starts in a row never got going, entering safe mode", n);
        return;
    }
    nhui_write_starts(n + 1);
    nh_log("safety: start %d of %d allowed before safe mode", n + 1, NHUI_MAX_STARTS);
}

void nhui_safety_home_shown() {
    static bool armed = false;
    if (armed || nhui_off || !QCoreApplication::instance())
        return;
    armed = true;
    QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, [] {
        nhui_write_starts(0);
    });
    QTimer::singleShot(NHUI_GOOD_SECS * 1000, QCoreApplication::instance(), [] {
        nhui_write_starts(0);
        nh_log("safety: Home ran for %ds, this start counts as good", NHUI_GOOD_SECS);
    });
}
