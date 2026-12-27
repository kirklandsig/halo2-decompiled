/* Test how check-pc reads results from its pipe, including a part cut off mid-line.
   On 64-bit Linux, let the linker discard the Windows calls outside the parser.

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

int main(void)
{
	const struct part example = {"memory", "", "", 30, NULL};
	char lines[] = "driver noise\npc-check:\npc-check:P\npc-check:P \npc-check:B \npc-check:A 3 holder\n"
		"pc-check:P one\npc-check:F two\npc-check:N three\npc-check:S four\npc-check:? five\n"
		"pc-check:W \npc-check:W only here\npc-check:B 22\npc-check:P six";
	char partial[] = "pc-check:A 1 holder";
	char truncated[] = "pc-check:W\nnoise";

	note_again(partial);
	CHECK(taken_at_first.starts == 1 && taken_at_first.most == 1 && !*taken_at_first.who);
	tell_part(&example, lines, 0, 1);
	CHECK(counts[0] == 2 && counts[1] == 1 && counts[2] == 2 && counts[3] == 1);
	CHECK(spared == 1ul << 22);
	CHECK(!strcmp(aloud, "\n\n\n  only here\n"));
	CHECK(strstr(wrong, "two") && !strstr(wrong, "one"));
	CHECK(!strstr(report, "only here") && !strstr(report, "holder"));

	/* A window-only message without its separator must leave the next line alone. */
	tell_part(&example, truncated, 0, 1);
	CHECK(!strcmp(aloud, "\n\n\n  only here\n\n\n"));
	return 0;
}
