/* One of the files of a made-up game for the check of names that lie inside another
   object (../records.py). By the addresses in the names, g_60xxyy here lies yy bytes into
   the record g_60xx00 of INSIDE_RECORDS there; g_600c0c lies in g_port_test_storage. The
   link has to put most of them at those bytes (INSIDE_WANTED says which), so that this
   file sees what the other one writes.

   The PORT_TEST_ macros change names, tables or how they are used. records.py builds the
   file with them and says what the link has to make of it:
   - PORT_TEST_NO_LAST leaves out the definition of g_600308. A second macro replaces
     its remaining use with g_600520[1]. The link must accept that.
   - PORT_TEST_WRONG_CONSTANT gives g_600604 another value than the record has. The link
     must report it and keep the two apart.
   - PORT_TEST_WRONG_NUMBER adds a name with another start value than the record's,
     PORT_TEST_WRONG_ADDRESS one whose start value is an address, and PORT_TEST_WRONG_OWN
     a variable of this file alone. The link must refuse to join each.
   - PORT_TEST_TABLE asks for 16-byte alignment of g_600304, which lies 4 bytes into its
     record. The link must refuse it, unless its list of known names joins it and no
     instruction needs the alignment. PORT_TEST_TABLE_WHOLE and PORT_TEST_TABLE_THROUGH
     add such an instruction, on the table itself and through a pointer.
   - PORT_TEST_SMALL_TABLE asks for the same alignment of a table of 12 bytes. The link
     must accept that. */
long g_600c0c;
long g_600004;
float g_600008[4];
extern long g_600018;                                   // INSIDE_WEAK defines it weakly. The separate link uses lacked.cpp.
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
#ifdef PORT_TEST_SMALL_TABLE
__attribute__((aligned(16))) long g_600a04[3];
#endif
#ifdef PORT_TEST_TABLE_WHOLE
void port_test_inside_whole() { __asm__("movaps %%xmm0, %0" : "=m"(g_600304)); }
#endif
#ifdef PORT_TEST_TABLE_THROUGH
void port_test_inside_through(long *p) { __asm__("movaps %%xmm0, (%0)" : : "a"(p) : "memory"); }
#endif
/* the address of the record g_600b00 (INSIDE_RECORDS) */
void *port_test_inside_record();
/* Return 1 if a name has what the other file wrote, or its own start value, and 0 if not.
   which is the bit that the answer gets in what the program prints (8 is INSIDE_MAIN's own).
   Case 9 asks three things of the record g_600b00: whether the table g_600b04 has what was
   written through the record, whether g_600b0c lies 12 bytes into it, and whether the
   table's last start value, 8, is in it. */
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
	case 9: return g_600b04[0] == 1 && &g_600b0c == (long *)port_test_inside_record() + 3 &&
		((long *)port_test_inside_record())[4] == 8;
	}
	return 0;
}
/* Write through the names. INSIDE_MAIN then prints the records' sum, which must have the 20, 30
   and 60, and g_600400[8], which must not have the 9: g_600408 stays apart from that record. */
void port_test_inside_set() { g_600204 = 20; g_600308 = 30; g_600904 = 60; g_600408 = 9; g_600520[0] = 9; }
