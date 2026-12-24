#ifndef UNKNOWN_01DCC0_H
#define UNKNOWN_01DCC0_H
// The 0x98-byte entries of the table at 0x4b4b58 (src/unknown_01dcc0.cpp).
// Entry 18 holds the timed effect's target: retail reads its data and flag95
// fields at 0x4b5690 and 0x4b569d.

struct s_unknown_01dcc0
{
	byte unknown00[4];
	long sub_header[5];                         /* +0x04 */
	long elements[4][6];                        /* +0x18, 24-byte elements */
	long element_count;                         /* +0x78 */
	byte unknown7c[4];
	long width;                                 /* +0x80 */
	long height;                                /* +0x84 */
	void *data;                                 /* +0x88 */
	byte unknown8c[8];
	bool flag94;
	byte flag95;
	byte unknown96[2];
};

extern s_unknown_01dcc0 g_4b4b58[39];

#endif
