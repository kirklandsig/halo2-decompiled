/* port/runtime/linux/sse_refused_test.c tests the fix-up in sse_fixup.c where
   Linux refuses process_vm_readv and process_vm_writev, the two calls with
   which it reads and writes the process's memory. The fix-up completes SSE
   moves such as movaps, which fault when their address is not on a 16-byte
   boundary.

   A sandbox's rule can refuse the calls (Firejail's usual one names the
   reading call), or the kernel can be built without them. A move that is not
   aligned must still be made. A store whose end lies on a page that may not
   be written must change nothing and end the program as it would without the
   fix-up. The same checks run without a filter added by the test.

   This is host C, linked with the runtime's objects. The rule is put on a
   child of the test by seccomp, the kernel's own filter of system calls. */
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <unistd.h>

#include "../host_faults.h"
#include "../test_root.h"

enum { FILTER_INSTALL_FAILED = 77, PAGE_BYTES = 0x1000, MOVE_BYTES = 16, HALF_STORE_BYTES = MOVE_BYTES / 2 };

/* Install a filter in this process that makes both memory calls fail with the
   given error. Return true on success. */
static int refuse(int error)
{
	struct sock_filter rules[] = {
		BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(struct seccomp_data, nr)),
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_process_vm_readv, 1, 0),
		BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_process_vm_writev, 0, 1),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | error),
		BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
	};
	struct sock_fprog program = {sizeof(rules) / sizeof(rules[0]), rules};
	return prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0) == 0 && prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program) == 0;
}

/* SIG_IGN shares the handler field with the three-argument callback.
   Calling it would end the child by SIGSEGV instead of SIGABRT. */
static int ignored_signal(void)
{
	struct sigaction action = {0};
	action.sa_handler = SIG_IGN;
	action.sa_flags = SA_SIGINFO;
	sigemptyset(&action.sa_mask);
	if (sigaction(SIGABRT, &action, NULL) == 0 && port_sse_fixup_install())
		raise(SIGABRT);
	return 1;
}

static unsigned char *pages; /* two; the second is made read only */
static unsigned char *store_start; /* the store straddles the page boundary */

/* Return zero if an unaligned movaps load and store copy the right bytes. */
static int moves(void)
{
	enum { MISALIGNMENT = 8 };
	unsigned char *load = pages + 6 * MOVE_BYTES + MISALIGNMENT;
	unsigned char *store = pages + 10 * MOVE_BYTES + MISALIGNMENT;
	unsigned char out[MOVE_BYTES];
	int i;
	for (i = 0; i < MOVE_BYTES; i++)
		load[i] = (unsigned char)(i + 1);
	__asm__ volatile("movaps (%0), %%xmm3\n\tmovups %%xmm3, (%1)" : : "r"(load), "r"(out) : "xmm3", "memory");
	if (memcmp(out, load, MOVE_BYTES))
		return 1;
	__asm__ volatile("movups (%0), %%xmm2\n\tmovaps %%xmm2, (%1)" : : "r"(load), "r"(store) : "xmm2", "memory");
	return memcmp(load, store, MOVE_BYTES) != 0;
}

/* The full move must fault without changing the bytes on the writable page. */
static int store_across_page_boundary(void)
{
	static const unsigned char value[MOVE_BYTES] = {9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9};
	__asm__ volatile("movups (%0), %%xmm2\n\tmovaps %%xmm2, (%1)" : : "r"(value), "r"(store_start) : "xmm2", "memory");
	return 0;
}

/* Runs what in a child and returns the status from waitpid. Returns -1 if
   fork or waitpid fails. If error is nonzero, the child first installs a
   filter that makes both memory calls fail with that error. The child exits
   with FILTER_INSTALL_FAILED if it cannot install the filter. */
static int in_a_child(int (*what)(void), int error)
{
	int status;
	pid_t child = fork();
	if (child == 0)
	{
		if (error && !refuse(error))
			_exit(FILTER_INSTALL_FAILED);
		_exit(what());
	}
	return child > 0 && waitpid(child, &status, 0) == child ? status : -1;
}

int main(void)
{
	static const struct { int error; const char *words; } hosts[] = {
		{0, "the calls allowed"}, {EPERM, "the calls refused (a sandbox)"}, {ENOSYS, "the calls not there (a kernel without them)"}};
	enum { HOSTS = sizeof(hosts) / sizeof(hosts[0]) };
	int i, failed, ignored_status;
	test_own_root();
	pages = mmap(NULL, 2 * PAGE_BYTES, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
	mprotect(pages + PAGE_BYTES, PAGE_BYTES, PROT_READ);
	store_start = pages + PAGE_BYTES - HALF_STORE_BYTES;
	port_sse_fixup_install();
	freopen("/dev/null", "w", stderr);
	ignored_status = in_a_child(ignored_signal, 0);
	failed = !WIFSIGNALED(ignored_status) || WTERMSIG(ignored_status) != SIGABRT;
	printf("%s port_sse_fixup_install SIG_IGN with SA_SIGINFO gives SIGABRT its default action\n", failed ? "FAIL" : "PASS");
	for (i = 0; i < HOSTS; i++)
	{
		int status = in_a_child(moves, hosts[i].error), j, changed = 0;
		int good = WIFEXITED(status) && WEXITSTATUS(status) == 0;
		printf("%s port_sse_fixup_install %s: a load and a store that are not aligned%s\n", good ? "PASS" : "FAIL", hosts[i].words,
			WIFSIGNALED(status) ? " (the program was ended by a fault)" : "");
		failed |= !good;
		memset(store_start, 0, HALF_STORE_BYTES);
		status = in_a_child(store_across_page_boundary, hosts[i].error);
		for (j = 0; j < HALF_STORE_BYTES; j++)
			changed |= store_start[j];
		good = WIFSIGNALED(status) && WTERMSIG(status) == SIGSEGV && !changed;
		printf("%s port_sse_fixup_install %s: a store half on a page that may not be written\n", good ? "PASS" : "FAIL",
			hosts[i].words);
		failed |= !good;
	}
	printf("done %s\n", failed ? "with failures" : "ok");
	return failed;
}
