// fakefb: LD_PRELOAD shim that gives Nickel's "kobo" Qt platform plugin a
// framebuffer without hardware, plus a fake evdev touchscreen (see below).
//
// /dev/fb0 (and /dev/graphics/fb0) are redirected to a plain file
// (FAKEFB_PATH, default /tmp/fb0.raw) that the host serves over VNC with
// `x11vnc -rawfb`. Standard FBIOGET/PUT ioctls are answered with a Clara
// Colour-shaped 32bpp mode; every other ioctl on that fd (MTK hwtcon refresh,
// waveform, etc.) succeeds without doing anything. Refresh requests are counted
// in /tmp/fb0.refresh, which host tools can poll.
//
// Build: arm-linux-gnueabihf-gcc -shared -fPIC -O2 -o fakefb.so fakefb.c -ldl
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// The screen, from FAKEFB_SIZE (1072x1448 unless set).
static int side(int which) {
    static int d[2];
    if (!d[0]) {
        // By hand: sscanf would need a newer glibc than the Kobo's.
        const char *s = getenv("FAKEFB_SIZE");
        int w = 0, h = 0;
        for (; s && *s >= '0' && *s <= '9'; s++) w = w * 10 + *s - '0';
        if (s && *s == 'x') for (s++; *s >= '0' && *s <= '9'; s++) h = h * 10 + *s - '0';
        if (!w || !h) { w = 1072; h = 1448; }
        d[1] = h; d[0] = w;
    }
    return d[which];
}
#define XRES side(0)
#define YRES side(1)
#define BPP 32

// Every fd that refers to the fake fb0 (the plugin and Nickel each open it).
#define MAX_FDS 4096
static unsigned char fb_fds[MAX_FDS];
static unsigned long refreshes;

static int is_fb_fd(int fd) { return fd >= 0 && fd < MAX_FDS && fb_fds[fd]; }

// ---- Fake evdev touchscreen ------------------------------------------------
// /dev/input/event1 is a FIFO the host bridge writes 16-byte (32-bit ARM)
// struct input_event records into. qemu-user can't pass evdev ioctls through,
// so they're all answered here from a fixed device description.
#include <linux/input.h>
static unsigned char ev_fds[MAX_FDS];
static int is_ev_fd(int fd) { return fd >= 0 && fd < MAX_FDS && ev_fds[fd]; }
static int is_evdev_path(const char *p) {
    return p && (!strncmp(p, "/dev/input/event", 16) || !strcmp(p, "/dev/input/touchscreen"));
}

static void set_bit_in(unsigned char *buf, size_t len, unsigned bit) {
    if (bit / 8 < len) buf[bit / 8] |= 1u << (bit % 8);
}

// Like the real panel, the digitizer is landscape (long side = X); Nickel
// rotates touches by 270 degrees into the portrait UI.
static int fill_absinfo(unsigned code, struct input_absinfo *a) {
    memset(a, 0, sizeof *a);
    switch (code) {
    case ABS_X: case ABS_MT_POSITION_X: a->maximum = YRES - 1; break;
    case ABS_Y: case ABS_MT_POSITION_Y: a->maximum = XRES - 1; break;
    case ABS_PRESSURE: case ABS_MT_PRESSURE: case ABS_MT_TOUCH_MAJOR: a->maximum = 255; break;
    case ABS_MT_SLOT: a->maximum = 0; break;
    case ABS_MT_TRACKING_ID: a->maximum = 65535; break;
    default: return -1;
    }
    return 0;
}

static int evdev_ioctl(unsigned long req, void *arg) {
    unsigned type = (req >> 8) & 0xff, nr = req & 0xff, size = (req >> 16) & 0x3fff;
    if (type != 'E') { errno = ENOTTY; return -1; }
    static const unsigned abs_codes[] = {ABS_X, ABS_Y, ABS_PRESSURE, ABS_MT_SLOT,
        ABS_MT_TOUCH_MAJOR, ABS_MT_POSITION_X, ABS_MT_POSITION_Y, ABS_MT_TRACKING_ID,
        ABS_MT_PRESSURE};
    if (nr >= 0x40 && nr < 0x40 + ABS_CNT) {                     // EVIOCGABS
        if (fill_absinfo(nr - 0x40, arg) < 0) { errno = EINVAL; return -1; }
        return 0;
    }
    if (nr >= 0x20 && nr < 0x20 + EV_CNT) {                      // EVIOCGBIT(ev)
        unsigned char *b = arg; memset(b, 0, size);
        switch (nr - 0x20) {
        case 0: set_bit_in(b, size, EV_SYN); set_bit_in(b, size, EV_KEY); set_bit_in(b, size, EV_ABS); break;
        case EV_KEY: set_bit_in(b, size, BTN_TOUCH); set_bit_in(b, size, BTN_TOOL_FINGER); break;
        case EV_ABS:
            for (unsigned i = 0; i < sizeof abs_codes / sizeof *abs_codes; i++) set_bit_in(b, size, abs_codes[i]);
            break;
        }
        return (int)size;
    }
    switch (nr) {
    case 0x01: *(int *)arg = EV_VERSION; return 0;               // EVIOCGVERSION
    case 0x02: {                                                  // EVIOCGID
        struct input_id *id = arg; id->bustype = BUS_VIRTUAL; id->vendor = 0x2237;
        id->product = 0x0001; id->version = 1; return 0; }
    case 0x06: {                                                  // EVIOCGNAME
        const char *n = "Kobo emulated touchscreen";
        size_t l = strlen(n) + 1; if (l > size) l = size;
        memcpy(arg, n, l); if (size) ((char *)arg)[size - 1] = 0; return (int)l; }
    case 0x07: case 0x08: errno = ENOENT; return -1;              // PHYS / UNIQ
    case 0x09: memset(arg, 0, size); set_bit_in(arg, size, INPUT_PROP_DIRECT); return (int)size;
    case 0x0a: {                                                  // EVIOCGMTSLOTS
        int *v = arg; unsigned n = size / sizeof(int);
        for (unsigned i = 1; i < n; i++) v[i] = (v[0] == ABS_MT_TRACKING_ID) ? -1 : 0;
        return 0; }
    case 0x18: case 0x19: case 0x1a: case 0x1b:                   // KEY/LED/SND/SW state
        memset(arg, 0, size); return (int)size;
    case 0x90: case 0x91: case 0xa0:                              // GRAB / REVOKE / SCLOCKID
    case 0x03: case 0x04:                                         // GREP / SREP
        return 0;
    }
    if (getenv("FAKEFB_DEBUG")) fprintf(stderr, "fakefb: unhandled evdev ioctl 0x%lx\n", req);
    errno = EINVAL;
    return -1;
}

static const char *fb_path(void) {
    const char *p = getenv("FAKEFB_PATH");
    return p && *p ? p : "/tmp/fb0.raw";
}

static int is_fb(const char *path) {
    return path && (!strcmp(path, "/dev/fb0") || !strcmp(path, "/dev/graphics/fb0"));
}

static void fill_var(struct fb_var_screeninfo *v) {
    memset(v, 0, sizeof *v);
    v->xres = v->xres_virtual = XRES;
    v->yres = YRES;
    v->yres_virtual = YRES;
    v->bits_per_pixel = BPP;
    // XRGB8888 little-endian: B,G,R,X in memory.
    v->red   = (struct fb_bitfield){16, 8, 0};
    v->green = (struct fb_bitfield){8, 8, 0};
    v->blue  = (struct fb_bitfield){0, 8, 0};
    v->transp = (struct fb_bitfield){24, 0, 0};
    v->height = 125;  // mm, ~6" panel
    v->width = 93;
    v->pixclock = 10000;
    v->rotate = 0;
}

static void fill_fix(struct fb_fix_screeninfo *f) {
    memset(f, 0, sizeof *f);
    strncpy(f->id, "hwtcon", sizeof f->id);
    f->smem_start = 0;
    f->smem_len = XRES * YRES * (BPP / 8);
    f->type = FB_TYPE_PACKED_PIXELS;
    f->visual = FB_VISUAL_TRUECOLOR;
    f->line_length = XRES * (BPP / 8);
}

static int open_fb(int flags) {
    typedef int (*open_t)(const char *, int, ...);
    static open_t real_open;
    if (!real_open) real_open = (open_t)dlsym(RTLD_NEXT, "open64");
    const char *p = fb_path();
    int fd = real_open(p, (flags & ~O_CREAT) | O_RDWR | O_CREAT, 0666);
    if (fd < 0) return fd;
    off_t want = (off_t)XRES * YRES * (BPP / 8);
    struct stat st;
    if (fstat(fd, &st) == 0 && st.st_size < want && ftruncate(fd, want) != 0) {
        close(fd);
        errno = EIO;
        return -1;
    }
    if (fd < MAX_FDS) fb_fds[fd] = 1;
    fprintf(stderr, "fakefb: /dev/fb0 -> %s (fd %d, %dx%d@%d)\n", p, fd, XRES, YRES, BPP);
    return fd;
}

#define WRAP_OPEN(name)                                                   \
    int name(const char *path, int flags, ...) {                         \
        typedef int (*fn_t)(const char *, int, ...);                      \
        static fn_t real;                                                 \
        if (!real) real = (fn_t)dlsym(RTLD_NEXT, #name);                  \
        if (is_fb(path)) return open_fb(flags);                           \
        mode_t mode = 0;                                                  \
        if (flags & (O_CREAT | __O_TMPFILE)) {                            \
            va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); \
        }                                                                 \
        int fd = real(path, flags, mode);                                 \
        if (fd >= 0 && fd < MAX_FDS && is_evdev_path(path)) ev_fds[fd] = 1; \
        return fd;                                                        \
    }
WRAP_OPEN(open)
WRAP_OPEN(open64)

#define WRAP_OPENAT(name)                                                 \
    int name(int dirfd, const char *path, int flags, ...) {              \
        typedef int (*fn_t)(int, const char *, int, ...);                 \
        static fn_t real;                                                 \
        if (!real) real = (fn_t)dlsym(RTLD_NEXT, #name);                  \
        if (is_fb(path)) return open_fb(flags);                           \
        mode_t mode = 0;                                                  \
        if (flags & (O_CREAT | __O_TMPFILE)) {                            \
            va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); \
        }                                                                 \
        int fd = real(dirfd, path, flags, mode);                          \
        if (fd >= 0 && fd < MAX_FDS && is_evdev_path(path)) ev_fds[fd] = 1; \
        return fd;                                                        \
    }
WRAP_OPENAT(openat)
WRAP_OPENAT(openat64)

static void note_refresh(unsigned long req) {
    refreshes++;
    FILE *f = fopen("/tmp/fb0.refresh", "w");
    if (f) { fprintf(f, "%lu 0x%lx\n", refreshes, req); fclose(f); }
}

int ioctl(int fd, unsigned long req, ...) {
    typedef int (*fn_t)(int, unsigned long, ...);
    static fn_t real;
    if (!real) real = (fn_t)dlsym(RTLD_NEXT, "ioctl");
    va_list ap;
    va_start(ap, req);
    void *arg = va_arg(ap, void *);
    va_end(ap);
    if (is_ev_fd(fd) && ((req >> 8) & 0xff) == 'E') return evdev_ioctl(req, arg);
    if (!is_fb_fd(fd)) return real(fd, req, arg);

    switch (req) {
    case FBIOGET_VSCREENINFO: fill_var(arg); return 0;
    case FBIOGET_FSCREENINFO: fill_fix(arg); return 0;
    case FBIOPUT_VSCREENINFO: fill_var(arg); return 0;  // report what we support
    case FBIOPAN_DISPLAY:
    case FBIOBLANK:
        return 0;
    default:
        if (getenv("FAKEFB_DEBUG")) fprintf(stderr, "fakefb: ioctl 0x%lx\n", req);
        note_refresh(req);  // hwtcon update / waveform / etc.
        return 0;
    }
}

int close(int fd) {
    typedef int (*fn_t)(int);
    static fn_t real;
    if (!real) real = (fn_t)dlsym(RTLD_NEXT, "close");
    if (is_fb_fd(fd)) fb_fds[fd] = 0;
    if (is_ev_fd(fd)) ev_fds[fd] = 0;
    return real(fd);
}
