/* Expanding the two endpoint colors of a compressed texture block. */

#ifndef COMPRESSED_BLOCK_COLOR_H
#define COMPRESSED_BLOCK_COLOR_H

#include "base_definitions.h"

/* The texture decoder keeps the palette in blue, green, red, alpha order. */
struct S3TC_COLOR
{
	byte b;
	byte g;
	byte r;
	byte a;
};

/* Expands a packed RGB565 color into three eight-bit channels by repeating the high bits. Alpha is
   undefined. */
void __fastcall s3tc_expand_rgb565(const word *rgb, S3TC_COLOR *out);

#endif
