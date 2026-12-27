/* Each S3TC decoder reads one pixel of a compressed texture block. S3TC is the block compression that
   Direct3D calls DXT. A block covers 4 by 4 pixels. Column and row both run from 0 through 3. */

#ifndef S3TC_H
#define S3TC_H

#define k_s3tc_block_dimension 4
#define k_s3tc_block_pixel_count 16

struct S3TCBlockRGB;
struct S3TC_COLOR;
struct S3TCBlockRGBA_explicit;
struct S3TCBlockRGBA_interpolated;

/* Writes the color that the pixel's two-bit index selects from the block's palette of four. The block stores
   two endpoint colors, the ends of the palette, and the fourth color is transparent when the first endpoint
   is no greater than the second. A null block clears 16 colors instead of writing one, so pixel must have
   room for k_s3tc_block_pixel_count. */
void __fastcall s3tc_decode_dxt1_pixel(S3TCBlockRGB const *block, S3TC_COLOR *pixel, short column, short row);

/* Takes the color from the DXT1 decoder and replaces its alpha with the four DXT3 alpha bits repeated twice. */
void __fastcall s3tc_decode_dxt3_pixel(
	S3TCBlockRGBA_explicit const *block, S3TC_COLOR *pixel, short column, short row);

/* Takes the color from the DXT1 decoder and selects the alpha from a separate palette of eight values. If the
   first alpha is no greater than the second, the last two entries give full transparency and full opacity. */
void __fastcall s3tc_decode_dxt5_pixel(
	S3TCBlockRGBA_interpolated const *block, S3TC_COLOR *pixel, short column, short row);

#endif
