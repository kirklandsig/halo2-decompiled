/* One of the files of a made-up game for the check of names that lie inside another
   object (../records.py). By the addresses in the names, g_60xxyy here lies yy bytes into
   the record g_60xx00 of INSIDE_RECORDS there; g_600c0c lies in g_port_test_storage. The
   link has to put most of them at those bytes (INSIDE_WANTED says which), so that this
   file sees what the other one writes.

   The PORT_TEST_ macros change names, tables or how they are used. records.py says what
   the link has to make of it. */
long g_600c0c;
long g_600004;
float g_600008[4];
extern long g_600018;                                   // only INSIDE_WEAK defines it, weakly
bool g_600103 = false;
long g_600204 = 2;
#ifdef PORT_TEST_TABLE
__attribute__((aligned(16)))
#endif
long g_600304[4] = { 0, 11, 0, 0 };
#ifndef PORT_TEST_NO_LAST
long g_600308 = 11;
#endif
char g_600408;
long g_600520[16];
#ifdef PORT_TEST_WRONG_CONSTANT
extern const long g_600604 = 3;
#else
extern const long g_600604 = 2;
#endif
long g_600b04[4] = { 0, 0, 0, 8 };                      // its own start value reaches the next name
long g_600b0c;
extern "C" { long g_600704; }
long g_600904 = 6;
#ifdef PORT_TEST_WRONG_NUMBER
long g_600a0c = 6;
#endif
#ifdef PORT_TEST_WRONG_ADDRESS
long *g_600a04 = g_600520;
#endif
#ifdef PORT_TEST_WRONG_OWN
static long g_600a08; long port_test_inside_own() { return g_600a08++; }
#endif
#ifdef PORT_TEST_WRONG_PLACE
__attribute__((aligned(16))) long g_600a04[3];
#endif
#ifdef PORT_TEST_TABLE_WHOLE
void port_test_inside_whole() { __asm__("movaps %%xmm0, %0" : "=m"(g_600304)); }
#endif
#ifdef PORT_TEST_TABLE_THROUGH
void port_test_inside_through(long *p) { __asm__("movaps %%xmm0, (%0)" : : "a"(p) : "memory"); }
#endif
void *port_test_inside_table();
/* whether a name has what the other file wrote or its own start value; which: the bit it
   gets in what the program prints (8 is INSIDE_MAIN's own) */
long port_test_inside_read(long which)
{
	switch (which)
	{
	case 0: return g_600004 == 41;
	case 1: return g_600008[2] == 2.5f;
	case 2: return g_600018 == 43;
	case 3: return g_600103;
	case 4: return g_600204 == 2;
	case 5: return g_600704 == 44;
	case 6: return g_600304[1] == 11;
	case 7: return g_600904 == 6;
	case 10: return g_600c0c == 47;
	case 9: return g_600b04[0] == 1 && &g_600b0c == (long *)port_test_inside_table() + 3 &&
		((long *)port_test_inside_table())[4] == 8;
	}
	return 0;
}
void port_test_inside_set() { g_600204 = 20; g_600308 = 30; g_600904 = 60; g_600408 = 9; g_600520[0] = 9; }
