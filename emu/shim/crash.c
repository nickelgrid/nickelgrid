// Emulator only: when Nickel crashes, print where, as offsets into each
// library. Resolve them with addr2line on /opt/kobo4/libnickelgrid.debug.so.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

static void place(const char *what, uintptr_t a) {
    Dl_info i;
    if (!dladdr((void *)a, &i) || !i.dli_fname) return;
    const char *f = strrchr(i.dli_fname, '/');
    fprintf(stderr, "crash: %s %s+0x%lx %s\n", what, f ? f + 1 : i.dli_fname,
            (unsigned long)(a - (uintptr_t)i.dli_fbase), i.dli_sname ? i.dli_sname : "");
}

// Nickel sets handlers of its own; it doesn't get these four.
static int ours(int sig) { return sig == SIGSEGV || sig == SIGABRT || sig == SIGBUS || sig == SIGILL; }
static int ready;
int sigaction(int sig, const struct sigaction *a, struct sigaction *old) {
    static int (*real)(int, const struct sigaction *, struct sigaction *);
    if (!real) real = dlsym(RTLD_NEXT, "sigaction");
    return real(sig, ready && ours(sig) ? NULL : a, old);
}
sighandler_t signal(int sig, sighandler_t h) {
    struct sigaction a, old;
    memset(&a, 0, sizeof a);
    a.sa_handler = h;
    a.sa_flags = SA_RESTART;
    return sigaction(sig, &a, &old) ? SIG_ERR : old.sa_handler;
}

static void onCrash(int sig, siginfo_t *si, void *p) {
    ready = 0;
    signal(sig, SIG_DFL); // in case this crashes too
    const ucontext_t *u = p;
    fprintf(stderr, "crash: signal %d at %p\n", sig, si->si_addr);
    place("pc", u->uc_mcontext.arm_pc);
    place("lr", u->uc_mcontext.arm_lr);
    // Anything on the stack that looks like a return address (odd: Thumb).
    const uintptr_t *s = (const uintptr_t *)u->uc_mcontext.arm_sp;
    for (int i = 0, n = 0; i < 1500 && n < 40; i++)
        if (s[i] & 1) {
            Dl_info d;
            if (dladdr((void *)s[i], &d) && d.dli_fname && (strstr(d.dli_fname, "nickelgrid") || (n < 12 && strstr(d.dli_fname, "Qt5"))))
                place("  ", s[i]), n++;
        }
    _exit(1);
}

__attribute__((constructor)) static void init(void) {
    static char own[65536]; // a runaway recursion leaves no room on the normal one
    stack_t st = { .ss_sp = own, .ss_size = sizeof own };
    sigaltstack(&st, NULL);
    struct sigaction a;
    memset(&a, 0, sizeof a);
    a.sa_sigaction = onCrash;
    a.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGSEGV, &a, NULL);
    sigaction(SIGABRT, &a, NULL);
    sigaction(SIGBUS, &a, NULL);
    sigaction(SIGILL, &a, NULL);
    ready = 1;
}
