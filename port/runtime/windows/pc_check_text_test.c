/* Test how check-pc starts a part, collects its results, with a line cut short among them, and wraps the lines of its
   report; and by which of a file's attributes it knows one that Windows may have to fetch from the network.
   Stand in for the pipe and clock on 64-bit Linux and discard the other Windows calls.

   clang -std=c99 -O1 -fms-extensions -fshort-wchar -Wno-ignored-attributes -Iport/platform \
       -ffunction-sections -fdata-sections -Wl,--gc-sections port/runtime/windows/pc_check_text_test.c \
       -o build/pc_check_text_test && build/pc_check_text_test
*/

/* Use the host's standard output and formatting for the lines the parser prints. */
#define port_host_snprintf snprintf
#define port_host_fputs fputs
#define main check_pc_main
#include "pc_check.c"
#undef main
#include "pc_check_base.c"

#undef stdout
extern FILE *stdout;
FILE *port_windows_c_library_stdout(void) { return stdout; }

#define CHECK(condition) do { if (!(condition)) return __LINE__; } while (0)

/* On the first poll the child is running. Unless stuck, its last bytes arrive with its exit status.
   Supply them one at a time so a full buffer still has to drain the pipe. */
static const char *pending;
static int polls, elapsed_ms, stuck;
enum { OUTPUT_HANDLE = 1, ERROR_HANDLE = 2, INPUT_HANDLE = 3 };
static int inherited[4];

intptr_t _get_osfhandle(int file) { return file; }

int SetHandleInformation(void *handle, unsigned long mask, unsigned long flags)
{
	if (mask == HANDLE_INHERITABLE && flags == HANDLE_INHERITABLE)
		inherited[(uintptr_t)handle] = 1;
	return 1;
}

int GetExitCodeProcess(void *process, unsigned long *status)
{
	polls++;
	pending = polls == 1 ? "a\r" : "\nbcdef";
	*status = stuck || polls == 1 ? STILL_RUNNING : 7;
	return 1;
}

int PeekNamedPipe(void *pipe, void *data, unsigned long size, unsigned long *got, unsigned long *there, unsigned long *left)
{
	*there = (unsigned long)strlen(pending);
	return 1;
}

int _read(int file, void *data, unsigned int size)
{
	if (!size || !*pending)
		return 0;
	*(char *)data = *pending++;
	return 1;
}

int port_host_clock_gettime(clockid_t clock, struct timespec *now)
{
	now->tv_sec = elapsed_ms / 1000;
	now->tv_nsec = elapsed_ms % 1000 * 1000000L;
	return 0;
}

int port_host_nanosleep(const struct timespec *wait, struct timespec *left)
{
	elapsed_ms += (int)(wait->tv_sec * 1000 + wait->tv_nsec / 1000000);
	return 0;
}

/* Check the command and handles, the final read, truncation before CR removal and the parent's timeout. */
static int test_part_output(void)
{
	enum { PART_LIMIT_SECONDS = 1, PARENT_ALLOWANCE_SECONDS = 10 };
	static const port_wide program[] = L"a b.exe", expected[] = L"\"a b.exe\" --part memory";
	port_wide line[64];
	struct port_start_up start;
	unsigned long status;
	char text[6];
	struct part_output out = {text, sizeof(text), 0};
	build_part_command(line, program, sizeof(program) / sizeof(program[0]) - 1, "memory");
	CHECK(!memcmp(line, expected, sizeof(expected)));
	prepare_handles(&start, INPUT_HANDLE, OUTPUT_HANDLE, ERROR_HANDLE);
	CHECK(start.input == (void *)INPUT_HANDLE && start.output == (void *)OUTPUT_HANDLE && start.errors == (void *)ERROR_HANDLE);
	CHECK(inherited[INPUT_HANDLE] && inherited[OUTPUT_HANDLE] && inherited[ERROR_HANDLE]);
	memset(inherited, 0, sizeof(inherited));
	prepare_handles(&start, -1, OUTPUT_HANDLE, -1);
	CHECK(!start.input && !start.errors && inherited[OUTPUT_HANDLE]);
	CHECK(!inherited[INPUT_HANDLE] && !inherited[ERROR_HANDLE]);

	CHECK(collect_output(NULL, 0, &out, &status, PART_LIMIT_SECONDS) == 0);
	CHECK(status == 7 && polls == 2 && !*pending && out.used == sizeof(text) - 1);
	remove_carriage_returns(text, out.used);
	CHECK(!strcmp(text, "a\nbc"));

	stuck = 1;
	elapsed_ms = polls = 0;
	out.used = 0;
	out.size = 1;
	CHECK(collect_output(NULL, 0, &out, &status, PART_LIMIT_SECONDS) == 1);
	CHECK(elapsed_ms == (PART_LIMIT_SECONDS + PARENT_ALLOWANCE_SECONDS) * 1000 &&
		status == STILL_RUNNING && !*pending && !*text);
	return 0;
}

/* Test the report's 17-column label and the split of a word that exceeds the remaining 79 columns. */
static int test_wrapping(void)
{
	char text[81], lines[160];
	size_t used = 0;
	add_wrapped(lines, sizeof(lines), &used, "ok", "  one   two ");
	CHECK(!strcmp(lines, "  ok             one two\n"));
	memset(text, 'x', sizeof(text) - 1);
	text[sizeof(text) - 1] = 0;
	used = 0;
	add_wrapped(lines, sizeof(lines), &used, "", text);
	CHECK(!memcmp(lines + 17, text, 79) && !strcmp(lines + 96, "\n                 x\n"));
	return 0;
}

/* A file's attributes, written out here once more so that a wrong number in pc_check_base.c is found. */
enum { NORMAL = 0x80, OFFLINE = 0x1000, RECALL_ON_OPEN = 0x40000, RECALL_ON_DATA_ACCESS = 0x400000 };

/* Run the tests above, then test how note_again and tell_part read the lines of a part.
   The letter after "pc-check:" identifies the result (pc_check.h). P means passed, F failed, N to know,
   S not checked, B an item this PC does not need, A a start that found a place taken, W words for the
   window alone. An unknown letter counts as to know. In tell_part an empty message counts only with W.
   In note_again an A followed by a space counts as a start even if the message is empty.
   The line in partial has no newline: its start counts, but the name may be cut short and is not kept.
   Return 0, or the line of the first check that fails. */
int main(void)
{
	const struct part example = {"memory", "", "", 30, NULL};
	char lines[] = "driver noise\npc-check:\npc-check:P\npc-check:P \npc-check:B \npc-check:A 3 holder\n"
		"pc-check:P one\npc-check:F two\npc-check:N three\npc-check:S four\npc-check:? five\n"
		"pc-check:W \npc-check:W only here\npc-check:B 22\npc-check:P six";
	char partial[] = "pc-check:A 1 holder";
	char truncated[] = "pc-check:W\nnoise";

	int failure = test_part_output();
	if (failure)
		return failure;
	failure = test_wrapping();
	if (failure)
		return failure;
	CHECK(!on_the_net(NOT_THERE) && !on_the_net(NORMAL));
	CHECK(on_the_net(OFFLINE) && on_the_net(RECALL_ON_OPEN) && on_the_net(RECALL_ON_DATA_ACCESS));
	note_again(partial);
	CHECK(taken_at_first.starts == 1 && taken_at_first.most == 1 && !*taken_at_first.who);
	tell_part(&example, lines, 0, 1);
	CHECK(counts[COUNT_PASSED] == 2 && counts[COUNT_FAILED] == 1 &&
		counts[COUNT_TO_KNOW] == 2 && counts[COUNT_NOT_CHECKED] == 1);
	CHECK(spared == 1ul << 22);
	CHECK(!strcmp(aloud, "\n\n\n  only here\n"));
	CHECK(strstr(wrong, "two") && !strstr(wrong, "one"));
	CHECK(!strstr(report, "only here") && !strstr(report, "holder"));

	/* A window-only message without its separator must leave the next line alone. */
	tell_part(&example, truncated, 0, 1);
	CHECK(!strcmp(aloud, "\n\n\n  only here\n\n\n"));
	return 0;
}
