/* This is the game's side of check_bridge (../linux_names.py). It tests the bridge: the
   jumps and renames that join the game's Linux names to the port's Microsoft names in a
   link with Linux names. The game calls three functions that the port defines under
   Microsoft names only (bridge_port_test.c). The other way round, the port calls the
   game's operator delete and operator delete[] and fills a global of the game's.
   The program prints the three results, and "same" behind them. Another word there says
   what went wrong:
   - DIFF: the stack pointer moved across a call.
   - BACK: the port's call of operator delete reached the wrong function.
   - SIDE: a call of operator delete[] reached the wrong function.
   - DATA: a global was not filled, or was filled where it must not be.
   PORT_TEST_BRIDGE_CPP is 1 if the bridge can read C++ names on this PC, which takes
   llvm-undname, and 0 if not. With 0 the third result is 0 and only DIFF is tested. */
extern "C" int __cdecl write(int fd, const void *data, unsigned long size);
extern "C" unsigned long __stdcall port_test_bridge_s(unsigned long a, unsigned long b);
// the compiler's own word: port/compat/msvc.h leaves __fastcall out for GCC
extern "C" __attribute__((fastcall)) unsigned long port_test_bridge_f(unsigned long a, unsigned long b, unsigned long c);
// the port's has two arguments, so this one must not be bridged: only its address is kept
extern "C" unsigned long __stdcall port_test_bridge_bad(unsigned long a);
unsigned long __stdcall port_test_bridge_cpp(unsigned long a, char const *b);
extern "C" unsigned long __cdecl port_test_bridge_release(void *block);
extern "C" unsigned long __cdecl port_test_bridge_release_array(void *block);
extern "C" unsigned long __cdecl port_test_bridge_own_release_array(void *block);
extern "C" unsigned long __cdecl port_test_bridge_fill(int both);
long port_test_bridge_level = 3;
double port_test_bridge_wide = 1.5;
#define PORT_TEST_SP(v) __asm__ __volatile__("movl %%esp, %0" : "=r"(v))
unsigned long (__stdcall *volatile port_test_bridge_kept)(unsigned long);

enum { first_result_at = 18, status_at = 33 };
/* Each delete records its own code plus one for a nonnull block. */
enum { game_delete_result = 0x51, game_array_delete_result = 0x61, second_array_delete_result = 0x71 };

/* Replace "same" with the four letters of the failure, keeping the newline. */
static void port_test_bridge_status(char *line, const char *status)
{
	for (int i = 0; i < 4; i++)
		line[status_at + i] = status[i];
}

extern "C" int __cdecl port_test_bridge_main(int argc, char **argv) __asm__("main");
extern "C" int __cdecl port_test_bridge_main(int argc, char **argv)
{
	unsigned long sp0, sp1, sp2, sp3, sp4, sp5;
	unsigned long r1, r2, r3;
	// The test never passes this many arguments. Keep the references for the linker without exercising them.
	const bool keep_link_only_references = argc > 99;
	(void)argv;
	if (keep_link_only_references)
		port_test_bridge_kept = port_test_bridge_bad;
	PORT_TEST_SP(sp0);
	r1 = port_test_bridge_s(5, 7);
	PORT_TEST_SP(sp1);
	PORT_TEST_SP(sp2);
	r2 = port_test_bridge_f(2, 3, 4);
	PORT_TEST_SP(sp3);
	PORT_TEST_SP(sp4);
	r3 = PORT_TEST_BRIDGE_CPP ? port_test_bridge_cpp(9, "abc") : 0;
	PORT_TEST_SP(sp5);
	char line[] = "port test: bridge 0000 0000 0000 same\n";
	unsigned long v[3] = { r1, r2, r3 };
	for (int i = 0; i < 3; i++)
		for (int k = 0; k < 4; k++)
			line[first_result_at + i * 5 + 3 - k] = "0123456789abcdef"[(v[i] >> (4 * k)) & 15];
	if (sp0 != sp1 || sp2 != sp3 || sp4 != sp5)
		port_test_bridge_status(line, "DIFF");
	// the other way round: the game names operator delete, never called here,
	// and the port releases a block by the Microsoft name of that
	static char block[8];
	if (keep_link_only_references)
		operator delete(block);
	if (PORT_TEST_BRIDGE_CPP && port_test_bridge_release(block) != game_delete_result)
		port_test_bridge_status(line, "BACK");
	// the array form, which a second port file defines under its Microsoft name
	// itself: the first port file's call goes to the game's function, and the
	// second file's call stays with its own
	if (keep_link_only_references)
		operator delete[](block);
	if (PORT_TEST_BRIDGE_CPP && (port_test_bridge_release_array(block) != game_array_delete_result ||
	                             port_test_bridge_own_release_array(block) != second_array_delete_result))
		port_test_bridge_status(line, "SIDE");
	// a global of this file that the port fills with 0x29 by its Microsoft name, and one that
	// the port takes for a number of another size, which is left alone
	if (PORT_TEST_BRIDGE_CPP && (port_test_bridge_fill(keep_link_only_references) != 1 || port_test_bridge_level != 0x29 ||
	                             port_test_bridge_wide != 1.5))
		port_test_bridge_status(line, "DATA");
	write(1, line, sizeof(line) - 1);
	return 0;
}
