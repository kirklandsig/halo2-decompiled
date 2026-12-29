/* A bitmap tag groups images into sequences for the HUD, menus and effects. Each image describes
   its pixels, the levels the texture cache can load and the texture used for drawing. */

#ifndef BITMAP_SEQUENCES_H
#define BITMAP_SEQUENCES_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "real_math_types.h"

/* What a whole bitmap tag is for (s_bitmap_tag::kind). The game's code tests only for these two. */
enum e_bitmap_kind
{
	_bitmap_kind_timed_effect = 2, /* The kind that scripts can select for a screen effect (timed_effect_set_bitmap). */
	_bitmap_kind_sprites = 3, /* Its sequences select parts of images. */
};

enum e_bitmap_type
{
	_bitmap_type_flat = 0,
	_bitmap_type_volume = 1,
	_bitmap_type_cube_map = 2,
};

/* How the pixels of a bitmap are stored. Most names list the channels with their bits, and color stands for
   red, green and blue. bitmap_read_pixel decodes the DXT formats by block and passes the others to
   bitmap_decode_pixel.
   The gaps have zero bits per pixel in the format table. */
enum e_bitmap_format
{
	_bitmap_format_alpha_8 = 0,
	_bitmap_format_gray_8 = 1,
	_bitmap_format_alpha_gray_8 = 2,  /* one value for both */
	_bitmap_format_alpha_8_gray_8 = 3,
	_bitmap_format_red_5_green_6_blue_5 = 6,
	_bitmap_format_alpha_1_color_5 = 8,
	_bitmap_format_alpha_4_color_4 = 9,
	_bitmap_format_color_8 = 10,  /* bitmap_decode_pixel returns all 32 bits unchanged */
	_bitmap_format_alpha_8_color_8 = 11,
	/* compressed in blocks of 4 by 4 pixels (s3tc.h) */
	_bitmap_format_dxt1 = 14,
	_bitmap_format_dxt3 = 15,
	_bitmap_format_dxt5 = 16,
	_bitmap_format_palette_normals = 17,  /* an index into a palette of normal vectors */
	_bitmap_format_palette = 18,
	_bitmap_format_alpha_color_floats = 19,
	_bitmap_format_color_floats = 20,
	_bitmap_format_color_half_floats = 21,
	_bitmap_format_red_8_green_8 = 22,
	_bitmap_format_green_8_blue_8 = 23,
	k_bitmap_format_count = 24,
};

enum
{
	k_bitmap_is_power_of_two_flag = 1,  /* both sides are */
	k_bitmap_is_compressed_flag = 2,
	k_bitmap_has_palette_flag = 4,
	k_bitmap_is_swizzled_flag = 8,  /* Column and row bits interleave to form the pixel index. */
	k_bitmap_linear_flag = 0x10,  /* rows one after another in memory, and texture coordinates in pixels */
	k_bitmap_has_own_color_format_flag = 0x20,  /* its 32-bit colors have a device format of their own */
	k_bitmap_waits_despite_shared_texture_flag = 0x80,  /* in texture_cache_bitmap_fetch_texture */
	k_bitmap_is_allocated_flag = 0x100,  /* made at run time */
	k_bitmap_is_cached_flag = 0x200,  /* the texture cache loads its pixels */
	k_bitmap_is_requested_flag = 0x400,  /* it is in the texture cache's list of bitmaps to load ahead */
	k_bitmap_without_pixels_flag = 0x800,  /* made without memory for its pixels */
};

struct D3DResource;

/* Describes one image in a bitmap tag or a runtime allocation. The texture cache reads the same record as
   s_bitmap_data in texture_cache_bitmaps.cpp with a texture pointer and a numeric base address.
   s_bitmap_predict_view keeps just the fields used for prefetch. The three cache levels are separate
   loads that start at full, half and quarter size. Each load can contain several mipmap levels.
   A scale is the number of times to halve width and height, so 1 asks for half size. Shared pixels are
   textures of the map that stay in memory and stand in for levels that are not loaded.
   The movie player uses just the part through base_address for its frame (s_bink_bitmap). */
struct s_bitmap_element
{
	enum { k_bitmap_level_count = 3, k_registration_axis_count = 2 };

	dword signature; /* _tag_code_bitmap */
	short width; /* Full size in pixels. */
	short height;
	char depth; /* Slices in a volume, one for a flat image. */
	byte more_flags; /* No code here identifies the bits or reads this field by name. */
	short type;
	short format;
	union
	{
		word flags;
		byte low_flags;
	};
	short registration_point[k_registration_axis_count]; /* Horizontal and vertical pivot in pixels. */
	short mipmap_count; /* Excludes the full image. */
	byte level_bias; /* In hundredths of a halving. Added to the requested scale. */
	byte cache_format; /* Tells if shared pixels alone will do while the cache prefers them.
		The value 3 marks images that are awaited with the map structure. */
	byte unknown18[4];
	long data_locations[k_bitmap_level_count]; /* Map in the top two bits and byte offset below, or NONE. */
	long block_indices[k_bitmap_level_count]; /* Cache entries, or NONE. */
	long level_sizes[k_bitmap_level_count]; /* Bytes per load. */
	long level_addresses[k_bitmap_level_count + 1]; /* The last slot has no corresponding load. */
	D3DResource *texture; /* Full-size texture. */
	void *base_address; /* Full-size pixels. The cache sets this before the read finishes. */
	real minimum_scale; /* If reduced sizes are allowed, fetch prefers shared pixels when the caller's scale
		before adjustments is at least this. */

	/* The cache builds the shared texture header over the format and dimensions in the tag. */
	long hardware_common;
	dword hardware_data;
	long hardware_lock;
	union
	{
		dword hardware_format;
		struct
		{
			short shared_format;
			short shared_width;
		};
	};
	union
	{
		dword hardware_size;
		struct
		{
			short shared_height;
			short shared_depth;
		};
	};
	long last_valid_frame; /* Last cache frame for which the full-size texture is valid. */
};
CHECK_SIZE(s_bitmap_element, 0x74);
CHECK_OFFSET(s_bitmap_element, signature, 0x0);
CHECK_OFFSET(s_bitmap_element, width, 0x4);
CHECK_OFFSET(s_bitmap_element, height, 0x6);
CHECK_OFFSET(s_bitmap_element, depth, 0x8);
CHECK_OFFSET(s_bitmap_element, type, 0xa);
CHECK_OFFSET(s_bitmap_element, format, 0xc);
CHECK_OFFSET(s_bitmap_element, flags, 0xe);
CHECK_OFFSET(s_bitmap_element, low_flags, 0xe);
CHECK_OFFSET(s_bitmap_element, registration_point, 0x10);
CHECK_OFFSET(s_bitmap_element, mipmap_count, 0x14);
CHECK_OFFSET(s_bitmap_element, data_locations, 0x1c);
CHECK_OFFSET(s_bitmap_element, block_indices, 0x28);
CHECK_OFFSET(s_bitmap_element, level_sizes, 0x34);
CHECK_OFFSET(s_bitmap_element, level_addresses, 0x40);
CHECK_OFFSET(s_bitmap_element, texture, 0x50);
CHECK_OFFSET(s_bitmap_element, base_address, 0x54);
CHECK_OFFSET(s_bitmap_element, last_valid_frame, 0x70);

/* One frame in a sprite sequence. Bounds run from 0 to 1 across the whole bitmap. */
struct s_bitmap_sprite
{
	short bitmap_index; /* NONE makes the sequence lookup fall back to the frame number. */
	byte unknown02[6];
	box2f bounds;
	point2f pivot;  /* Offset from the frame's low corner in fractions of the whole bitmap's width and height. */
};
CHECK_SIZE(s_bitmap_sprite, 0x20);
CHECK_OFFSET(s_bitmap_sprite, bitmap_index, 0x0);
CHECK_OFFSET(s_bitmap_sprite, bounds, 0x8);

/* A numbered group of frames in a bitmap tag. The frames are whole images or sprites, which are parts of
   images. A run of whole images starts at first_bitmap. The tag lookup prefers a run when bitmap_count is
   positive. HUD overlays prefer sprites. Warning icons keep first_bitmap and use the sprite bounds. */
struct s_bitmap_sequence
{
	byte unknown00[0x20];
	short first_bitmap;
	short bitmap_count;
	byte unknown24[0x10];
	long sprite_count;
	s_bitmap_sprite *sprites;
};
CHECK_SIZE(s_bitmap_sequence, 0x3c);
CHECK_OFFSET(s_bitmap_sequence, first_bitmap, 0x20);
CHECK_OFFSET(s_bitmap_sequence, bitmap_count, 0x22);
CHECK_OFFSET(s_bitmap_sequence, sprite_count, 0x34);
CHECK_OFFSET(s_bitmap_sequence, sprites, 0x38);

/* The tag owns the sequences and the images their indices select. The HUD overlay reads
   sequence_count and sequences together through s_bitmap_sequence_block. */
struct s_bitmap_tag
{
	short kind;
	byte unknown02[0x38 - 2];
	short sprite_border; /* Pixels on each side. */
	byte unknown3a[2];
	long sequence_count;
	s_bitmap_sequence *sequences;
	long bitmap_count;
	s_bitmap_element *bitmaps;
};
CHECK_SIZE(s_bitmap_tag, 0x4c);
CHECK_OFFSET(s_bitmap_tag, sprite_border, 0x38);
CHECK_OFFSET(s_bitmap_tag, sequence_count, 0x3c);
CHECK_OFFSET(s_bitmap_tag, sequences, 0x40);
CHECK_OFFSET(s_bitmap_tag, bitmap_count, 0x44);
CHECK_OFFSET(s_bitmap_tag, bitmaps, 0x48);

#endif
