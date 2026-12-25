long g_600c0c;
long g_600004;
float g_600008[4];
extern long g_600018;                                   // no file defines it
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
