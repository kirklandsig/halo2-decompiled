/* Check the stack scan in an ARM Linux crash report with a made-up stack.
   On ARM Linux run
   clang -O1 -Wno-ignored-attributes port/runtime/linux/arm_faults_test.c -pthread -o build/arm_faults_test && \
       build/arm_faults_test */
#define _GNU_SOURCE
#include <assert.h>
#include <string.h>
#include <unistd.h>

static char last_line[1024];

/* Keep the final line of the report, which lists possible callers. */
static ssize_t capture_line(int fd, const void *text, size_t length)
{
	assert(fd == 2 && length < sizeof(last_line));
	memcpy(last_line, text, length);
	last_line[length] = 0;
	return length;
}

#define write capture_line
#include "../arm_faults.c"
#undef write

enum { page_bytes = 4096, page_words = page_bytes / sizeof(uintptr_t) };
static uintptr_t words[2 * page_words] __attribute__((aligned(page_bytes)));
enum { MOST_REPORTED = 40 }; /* the handler's limit for one report */

static void set_stack_pointer(ucontext_t *context, const uintptr_t *stack)
{
#ifdef __arm__
	context->uc_mcontext.arm_sp = (uintptr_t)stack;
#else
	context->uc_mcontext.sp = (uintptr_t)stack;
#endif
}

/* Give the handler a stack pointer and count the code addresses it reports. */
static int reported(uintptr_t *stack)
{
	siginfo_t info = {0};
	ucontext_t context = {0};
	const char *next;
	int count = 0;
	set_stack_pointer(&context, stack);
	port_fault_handler(SIGABRT, &info, &context);
	assert(strstr(last_line, "on the stack:"));
	next = last_line;
	while ((next = strstr(next, " 0x")) != NULL)
	{
		count++;
		next += 3;
	}
	return count;
}

int main(void)
{
	/* The made-up stack has two pages. A code address stands in the first and
	   the last word of the first page and in the first word of the second. The
	   scan stops at the end of the page the stack pointer is in, so it never
	   reports the word on the second page. */
	uintptr_t code = (uintptr_t)reported;
	words[0] = words[page_words - 1] = words[page_words] = code;
	assert(reported(words) == 2);
	assert(reported(words + 1) == 1);
	assert(reported(words + page_words - 1) == 1);
	for (int i = 0; i < MOST_REPORTED + 1; i++)
		words[i] = code;
	assert(reported(words) == MOST_REPORTED);
	return 0;
}
