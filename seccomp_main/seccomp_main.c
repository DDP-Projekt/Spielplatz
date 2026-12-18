#include "runtime/include/DDP/runtime.h"
#include <errno.h>
#include <seccomp.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <unistd.h>

// aborts the process, so that the user program never runs without its filter.
// only uses write and exit_group, which every filter allows
static void die(const char *msg) {
  static const char prefix[] = "Sandbox Fehler: ";
  (void)!write(STDERR_FILENO, prefix, sizeof(prefix) - 1);
  for (const char *p = msg; *p; p++) {
    (void)!write(STDERR_FILENO, p, 1);
  }
  (void)!write(STDERR_FILENO, "\n", 1);
  _exit(1);
}

static void install_seccomp_filter(void) {
  // install seccomp filter that only allows some syscalls
  scmp_filter_ctx ctx = seccomp_init(SCMP_ACT_ERRNO(EPERM));
  if (ctx == NULL) {
    die("seccomp_init");
  }

  const int allowed[] = {
      SCMP_SYS(exit),          SCMP_SYS(exit_group),
      SCMP_SYS(brk),           SCMP_SYS(mmap),
      SCMP_SYS(munmap),        SCMP_SYS(mremap),
      SCMP_SYS(read),          SCMP_SYS(write),
      SCMP_SYS(clock_gettime), SCMP_SYS(clock_nanosleep),
      SCMP_SYS(nanosleep),
  };
  for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++) {
    if (seccomp_rule_add(ctx, SCMP_ACT_ALLOW, allowed[i], 0) != 0) {
      die("seccomp_rule_add");
    }
  }

  // The outer filter of seccomp_exec forbids prctl, so libseccomp must not try to set
  // PR_SET_NO_NEW_PRIVS itself (seccomp_load would fail with -ECANCELED).
  // NO_NEW_PRIVS is already inherited from seccomp_exec; if it is not
  // (binary started without seccomp_exec) we try to set it ourselves, and if that fails
  // the kernel refuses the filter and we abort below.
  if (seccomp_attr_set(ctx, SCMP_FLTATR_CTL_NNP, 0) != 0) {
    die("seccomp_attr_set");
  }
  (void)prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0);

  if (seccomp_load(ctx) != 0) {
    die("seccomp_load");
  }
  seccomp_release(ctx);
}

extern int ddp_ddpmain();

int main(int argc, char *argv[]) {
  install_seccomp_filter();
  ddp_init_runtime(argc, argv);
  setvbuf(stdout, NULL, _IOLBF, 0);
  setvbuf(stderr, NULL, _IOLBF, 0);
  int ret = ddp_ddpmain();
  ddp_end_runtime();
  return ret;
}
