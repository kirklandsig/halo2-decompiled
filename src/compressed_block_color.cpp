// @flags /O2 /Ob1 /Gr
/* Expands endpoint colors of S3TC compressed texture blocks. */

#include "compressed_block_color.h"

// Expands a packed RGB565 color into three eight-bit channels by repeating the high bits. Alpha is undefined.
// @retail 0x223e70
void s3tc_expand_rgb565(const word *rgb, S3TC_COLOR *out)
{
	S3TC_COLOR color;
	word packed = *rgb;
	color.b = (byte)packed;
	packed >>= 5;
	color.g = (byte)packed;
	packed >>= 6;
	color.r = (byte)packed;
	color.b <<= 3;
	color.g <<= 2;
	color.r <<= 3;
	color.b |= color.b >> 5;
	color.g |= color.g >> 6;
	color.r |= color.r >> 5;
	*out = color;
}
