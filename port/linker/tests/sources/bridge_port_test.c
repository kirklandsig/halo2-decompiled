/* This is the port's side of check_bridge (../linux_names.py), which tests both directions
   of the bridge. The bridge is the jumps and renames that join the game's Linux names to
   the port's Microsoft names in a link with Linux names.
   It defines the functions that bridge_game_test.cpp calls through the bridge under
   their Microsoft names only, as the runtime's PORT_EXPORT does.
   In the other direction, it calls the game's delete functions by their Microsoft
   names and tests which globals the bridge connects when the two sides disagree
   about a global's size. */
unsigned long __attribute__((stdcall)) bridge_s(unsigned long a, unsigned long b) __asm__("_port_test_bridge_s@8");
unsigned long __attribute__((stdcall)) bridge_s(unsigned long a, unsigned long b) { return a * 16 + b; }
unsigned long __attribute__((fastcall)) bridge_f(unsigned long a, unsigned long b, unsigned long c)
	__asm__("@port_test_bridge_f@12");
unsigned long __attribute__((fastcall)) bridge_f(unsigned long a, unsigned long b, unsigned long c)
{
	return a * 256 + b * 16 + c;
}
/* The game declares this one with a single argument, so the bridge must leave it alone. It is never called. */
unsigned long __attribute__((stdcall)) bridge_bad(unsigned long a, unsigned long b) __asm__("_port_test_bridge_bad@8");
unsigned long __attribute__((stdcall)) bridge_bad(unsigned long a, unsigned long b) { return a + b; }
unsigned long __attribute__((stdcall)) bridge_cpp(unsigned long a, char const *b)
	__asm__("?port_test_bridge_cpp@@YGKKPBD@Z");
unsigned long __attribute__((stdcall)) bridge_cpp(unsigned long a, char const *b)
{
	return a * 256 + (unsigned char)b[2];
}
/* Test that a call by the Microsoft name reaches the game's operator delete.
   The game's delete is port_game__ZdlPv below, which records 0x50. Its delete[]
   is port_game__ZdaPv, which records 0x60. Each adds 1 for a nonnull block. The caller returns that record so the test can tell which
   function ran.
   The page allocator in port/library calls delete by its Microsoft name in
   a link with Microsoft names. This file defines the game's delete as
   port/link/game_runtime.c does, with its prefix and the Linux name. */
static unsigned long bridge_released;
void port_game__ZdlPv(void *block) { bridge_released = 0x50 + (block != 0); }
extern void bridge_ms_delete(void *block) __asm__("??3@YAXPAX@Z");
unsigned long port_test_bridge_release(void *block) { bridge_ms_delete(block); return bridge_released; }
/* the array form: the game's, defined the same way, and this file's call by the Microsoft
   name, which a second port file defines too (BRIDGE_SECOND, ../linux_names.py) */
void port_game__ZdaPv(void *block) { bridge_released = 0x60 + (block != 0); }
extern void bridge_ms_delete_array(void *block) __asm__("??_V@YAXPAX@Z");
unsigned long port_test_bridge_release_array(void *block) { bridge_ms_delete_array(block); return bridge_released; }
/* a global of the game's that this file fills by its Microsoft name, and one that
   it takes for a float where the game's is a double:
   the bridge leaves that alone, and it is never written */
extern long bridge_level __asm__("?port_test_bridge_level@@3JA");
extern float bridge_wide __asm__("?port_test_bridge_wide@@3MA");
unsigned long port_test_bridge_fill(int both)
{
	bridge_level = 0x29;
	if (both)
		bridge_wide = 2.0f;
	return 1;
}
