/* The S3TC decoders read a single pixel from a 4 by 4 block. */

#ifndef S3TC_H
#define S3TC_H

struct S3TCBlockRGB;
struct S3TC_COLOR;
struct S3TCBlockRGBA_explicit;
struct S3TCBlockRGBA_interpolated;

/* The fourth color is transparent when the first endpoint is no greater than the second. A null block
   clears all 16 output colors even though a normal call writes just one. */
void __fastcall s3tc_decode_dxt1_pixel(S3TCBlockRGB const *block, S3TC_COLOR *out, short x, short y);

/* Expands the DXT3 alpha to eight bits by repeating its four bits. */
void __fastcall DecodeBlockRGBA_explicit__single_pixel(
	S3TCBlockRGBA_explicit const *block, S3TC_COLOR *out, short x, short y);

/* The DXT5 color comes from the DXT1 decoder. If the first alpha is no greater than the second, the last
   two entries in the eight-value palette give full transparency and full opacity. */
void __fastcall DecodeBlockRGBA_interpolated__single_pixel(
	S3TCBlockRGBA_interpolated const *block, S3TC_COLOR *out, short x, short y);

#endif
