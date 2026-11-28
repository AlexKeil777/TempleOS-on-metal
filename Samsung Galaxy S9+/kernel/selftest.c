// selftest.c - runs as the process instead of Aiwnios ("build.py --selftest")
// and exercises every kernel service Aiwnios relies on.  Prints PASS or FAIL.
#include <dirent.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(c)                                                    \
  do {                                                              \
    if (!(c)) printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c), failures++; \
  } while (0)

static __thread int tls_var = 7;
static sigjmp_buf jb;
static volatile int got_sig;
static volatile unsigned long fault_pc, fault_addr;

static void handler(int sig, siginfo_t *si, void *uc_) {
  ucontext_t *uc = uc_;
  got_sig = sig;
  fault_pc = uc->uc_mcontext.pc;
  fault_addr = (unsigned long)si->si_addr;
  siglongjmp(jb, 1);
}

static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

int main(int argc, char **argv) {
  printf("selftest: argc=%d argv[0]=%s argv[1]=%s\n", argc, argv[0], argc > 1 ? argv[1] : "-");
  CHECK(argc == 2 && !strcmp(argv[1], "hello"));

  char buf[128];
  snprintf(buf, sizeof buf, "%.3f %g %e", 3.14159, 1e-5, 12345.678);
  CHECK(!strcmp(buf, "3.142 1e-05 1.234568e+04"));
  CHECK(fabs(sin(1.0) - 0.8414709848) < 1e-9 && pow(2, 10) == 1024 && fabs(strtod("2.5e3", 0) - 2500) < 1e-9);
  CHECK(tls_var == 7);
  tls_var = 9;
  CHECK(tls_var == 9);

  char *p = malloc(100);
  strcpy(p, "hello");
  p = realloc(p, 1 << 20);
  CHECK(!strcmp(p, "hello"));
  free(p);
  char *big = malloc(64 << 20);
  CHECK(big != NULL);
  if (big) memset(big, 1, 64 << 20), free(big);
  void *m = mmap(0, 1 << 20, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  CHECK(m != MAP_FAILED && ((char *)m)[12345] == 0);
  munmap(m, 1 << 20);

  int a[] = {5, 3, 9, 1, 7};
  qsort(a, 5, sizeof a[0], cmp);
  CHECK(a[0] == 1 && a[4] == 9);

  FILE *f = fopen("/T/test.txt", "w");
  CHECK(f != NULL);
  if (f) fprintf(f, "line %d\n", 42), fclose(f);
  f = fopen("/T/test.txt", "r");
  CHECK(f && fgets(buf, sizeof buf, f) && !strcmp(buf, "line 42\n"));
  if (f) fclose(f);
  struct stat st;
  CHECK(stat("/T/test.txt", &st) == 0 && st.st_size == 8 && S_ISREG(st.st_mode));
  CHECK(mkdir("/T/dir", 0755) == 0 && stat("/T/dir", &st) == 0 && S_ISDIR(st.st_mode));
  int rr = rename("/T/test.txt", "/T/dir/moved.txt");
  if (rr) perror("rename");
  CHECK(rr == 0);
  rr = access("/T/dir/moved.txt", F_OK);
  if (rr) perror("access");
  CHECK(rr == 0);
  CHECK(chdir("/T/dir") == 0 && getcwd(buf, sizeof buf) && !strcmp(buf, "/T/dir"));
  DIR *d = opendir(".");
  int seen = 0;
  struct dirent *e;
  while (d && (e = readdir(d)))
    if (!strcmp(e->d_name, "moved.txt")) seen = 1;
  if (d) closedir(d);
  CHECK(seen);
  rr = unlink("moved.txt");
  if (rr) perror("unlink");
  CHECK(rr == 0);
  CHECK(access("moved.txt", F_OK) != 0);
  f = fopen("/T/archive.txt", "r");  // put in the image by build.py
  CHECK(f && fgets(buf, sizeof buf, f) && !strcmp(buf, "from the image\n"));
  if (f) fclose(f);

  struct timespec t0, t1, req = {0, 20 * 1000000};
  clock_gettime(CLOCK_MONOTONIC, &t0);
  nanosleep(&req, 0);
  clock_gettime(CLOCK_MONOTONIC, &t1);
  long ms = (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000;
  CHECK(ms >= 19 && ms < 200);
  CHECK(time(0) > 1500000000);

  struct sigaction sa = {0};
  sa.sa_sigaction = handler;
  sa.sa_flags = SA_SIGINFO;
  sigaction(SIGSEGV, &sa, 0);
  sigaction(SIGILL, &sa, 0);
  sigaction(SIGTRAP, &sa, 0);
  if (!sigsetjmp(jb, 1)) *(volatile int *)0x200000008ul = 1;  // unmapped
  CHECK(got_sig == SIGSEGV && fault_addr == 0x200000008ul);
  got_sig = 0;
  if (!sigsetjmp(jb, 1)) __asm__ volatile("udf #0");
  CHECK(got_sig == SIGILL);
  got_sig = 0;
  if (!sigsetjmp(jb, 1)) __asm__ volatile("brk #1");
  CHECK(got_sig == SIGTRAP);
  got_sig = 0;
  if (!sigsetjmp(jb, 1)) *(volatile int *)0x200000008ul = 1;  // and again: the mask was restored
  CHECK(got_sig == SIGSEGV);

  printf("selftest: %s (%d failures)\n", failures ? "FAIL" : "PASS", failures);
  return failures ? 1 : 0;
}
