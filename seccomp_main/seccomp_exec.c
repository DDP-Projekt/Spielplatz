#include <seccomp.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

// aborts the process, so that the program is never executed without a sandbox
static void die(const char *msg, int rc) {
    fprintf(stderr, "Sandbox Fehler: %s (%d)\n", msg, rc);
    exit(1);
}

static void install_seccomp_filter(void) {
    // install seccomp filter that only allows some syscalls
    scmp_filter_ctx ctx = seccomp_init(SCMP_ACT_ERRNO(EPERM));
    if (ctx == NULL) {
        die("seccomp_init", 0);
    }

    const int allowed[] = {
        SCMP_SYS(exit), SCMP_SYS(exit_group), SCMP_SYS(brk), SCMP_SYS(mmap),
        SCMP_SYS(munmap), SCMP_SYS(mremap), SCMP_SYS(read), SCMP_SYS(write),
        SCMP_SYS(clock_gettime), SCMP_SYS(clock_nanosleep), SCMP_SYS(nanosleep),
        // needed to start the user program and for it to install its own (stricter) filter
        SCMP_SYS(execve), SCMP_SYS(seccomp),
        // needed by the startup code of the static user program
        SCMP_SYS(arch_prctl), SCMP_SYS(set_tid_address), SCMP_SYS(set_robust_list),
        SCMP_SYS(rseq), SCMP_SYS(uname), SCMP_SYS(getpid), SCMP_SYS(gettid), SCMP_SYS(mprotect),
    };
    for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++) {
        int rc = seccomp_rule_add(ctx, SCMP_ACT_ALLOW, allowed[i], 0);
        if (rc != 0) {
            die("seccomp_rule_add", rc);
        }
    }

    // seccomp_load also sets PR_SET_NO_NEW_PRIVS, which is inherited by the user program
    int rc = seccomp_load(ctx);
    if (rc != 0) {
        die("seccomp_load", rc);
    }
    seccomp_release(ctx);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <executable> [args...]\n", argv[0]);
        return 1;
    }
    install_seccomp_filter();
    execve(argv[1], argv + 1, NULL);
    perror("execve");
    return 1;
}
