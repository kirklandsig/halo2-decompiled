/* The records of the decals: making them, keeping them in lists by layer and cluster, fading them, and
   deleting them. */

#ifndef DECAL_RECORDS_H
#define DECAL_RECORDS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_decal_limit = 1024,
	k_decal_cluster_limit = 512,
	k_decal_recent_placement_count = 24,
};

/* When a decal is drawn and how it changes the picture (decal_layer_set_render_state). The first two and
   _decal_layer_inverse_alpha cover it. */
enum e_decal_layer
{
	_decal_layer_before_lights = 0,  /* so that the lights shine on it */
	_decal_layer_after_lights = 1,
	_decal_layer_double_multiply = 2,  /* a middle gray changes nothing */
	_decal_layer_multiply = 3,
	_decal_layer_maximum = 4,  /* the brighter of the two */
	_decal_layer_inverse_alpha = 5,  /* covers where the alpha of its bitmap is low */
	_decal_layer_test = 6,  /* plain red, in front of everything */
	k_decal_layer_count = 7,
};

/* The flags of a decal's tag */
enum
{
	k_decal_chain_shares_choices_flag = 1,  /* the next decal of the chain takes the same random choices */
	_decal_color_interpolation_bit = 1,  /* two bits, the flags of color_interpolate */
	k_decal_follows_direction_flag = 8,  /* turned along the direction of the hit */
	k_decal_snaps_direction_flag = 0x20,  /* that turn is one of eight */
	k_decal_keeps_proportions_flag = 0x100,  /* those of its bitmap */
};

/* The tag of a decal. A random value between its two limits is taken for the radius, the color and the two times. */
struct s_decal_tag_settings
{
	union { word flags; byte low_flags; };
	short wrap_mode;  /* g_decal_wrap_settings_table */
	short layer;  /* e_decal_layer */
	word nearby_limit;  /* how many alike may be close together, or 0 for any number */
	byte unknown08[4];
	long next_tag_index;  /* the next decal of the chain, placed together with this one, or NONE */
	real minimum_radius;
	real maximum_radius;
	real nearby_scale;  /* of the radius within which they count as close */
	color3f color_from;
	color3f color_to;
	real lifetime_lower;
	real lifetime_upper;
	real fade_time_lower;
	real fade_time_upper;
	byte unknown44[0x8c - 0x44];
	long bitmap_index;
	byte unknown90[0xa4 - 0x90];
	real pixels_per_unit;
};
CHECK_SIZE(s_decal_tag_settings, 0xa8);
CHECK_OFFSET(s_decal_tag_settings, flags, 0x0);
CHECK_OFFSET(s_decal_tag_settings, low_flags, 0x0);
CHECK_OFFSET(s_decal_tag_settings, wrap_mode, 0x2);
CHECK_OFFSET(s_decal_tag_settings, layer, 0x4);
CHECK_OFFSET(s_decal_tag_settings, nearby_limit, 0x6);
CHECK_OFFSET(s_decal_tag_settings, next_tag_index, 0xc);
CHECK_OFFSET(s_decal_tag_settings, minimum_radius, 0x10);
CHECK_OFFSET(s_decal_tag_settings, maximum_radius, 0x14);
CHECK_OFFSET(s_decal_tag_settings, nearby_scale, 0x18);
CHECK_OFFSET(s_decal_tag_settings, color_from, 0x1c);
CHECK_OFFSET(s_decal_tag_settings, color_to, 0x28);
CHECK_OFFSET(s_decal_tag_settings, lifetime_lower, 0x34);
CHECK_OFFSET(s_decal_tag_settings, lifetime_upper, 0x38);
CHECK_OFFSET(s_decal_tag_settings, fade_time_lower, 0x3c);
CHECK_OFFSET(s_decal_tag_settings, fade_time_upper, 0x40);
CHECK_OFFSET(s_decal_tag_settings, bitmap_index, 0x8c);
CHECK_OFFSET(s_decal_tag_settings, pixels_per_unit, 0xa4);

/* The end of the same tag, which the drawing code reads from an address of its own */
enum { k_decal_texture_settings_offset = 0x6c };
struct s_decal_texture_settings
{
	byte unknown00[0x20];
	long bitmap_index;
};
CHECK_SIZE(s_decal_texture_settings, 0x24);
CHECK_OFFSET(s_decal_texture_settings, bitmap_index, 0x20);

/* A vertex as the vertex cache holds it, with u, v and the luminance in 32 bits (vector3d_pack) */
struct s_decal_quad_vertex
{
	point3f position;
	dword uv_and_luminance;
};
CHECK_SIZE(s_decal_quad_vertex, 0x10);

enum
{
	k_decal_is_cache_protected_flag = 1,
	k_decal_is_permanent_flag = 2,
};

/* A decal (g_decals).
   is_cache_protected, is_permanent  the vertex cache must not throw it out
   layer, cluster_index   its layer and its cluster; cluster_index is NONE in the unassigned list
   vertex_block_index its block in the vertex cache
   lifetime         in seconds, 0 for no end; it fades over the last fade_time of them
   first_index      the first of its group, which is a decal and its copies in other clusters */
struct s_decal_datum
{
	short salt;
	union
	{
		byte flags;
		struct
		{
			byte is_cache_protected : 1;
			byte is_permanent : 1;
			byte : 6;
		};
	};
	char layer;
	long vertex_block_index;
	short last_view_index;
	short cluster_index;
	point3f position;
	long creation_time;
	real lifetime;
	real fade_time;
	union
	{
		dword color;
		struct
		{
			byte unknown24[3];
			byte alpha;
		};
	};
	byte unknown28;
	union { byte bitmap_index; signed char signed_bitmap_index; };
	short quad_count;
	long tag_index;
	long previous_index;
	long next_index;
	long first_index;
	long next_in_group_index;
};
CHECK_SIZE(s_decal_datum, 0x40);
CHECK_OFFSET(s_decal_datum, vertex_block_index, 0x4);
CHECK_OFFSET(s_decal_datum, last_view_index, 0x8);
CHECK_OFFSET(s_decal_datum, position, 0xc);
CHECK_OFFSET(s_decal_datum, creation_time, 0x18);
CHECK_OFFSET(s_decal_datum, lifetime, 0x1c);
CHECK_OFFSET(s_decal_datum, fade_time, 0x20);
CHECK_OFFSET(s_decal_datum, color, 0x24);
CHECK_OFFSET(s_decal_datum, alpha, 0x27);
CHECK_OFFSET(s_decal_datum, bitmap_index, 0x29);
CHECK_OFFSET(s_decal_datum, signed_bitmap_index, 0x29);
CHECK_OFFSET(s_decal_datum, quad_count, 0x2a);
CHECK_OFFSET(s_decal_datum, tag_index, 0x2c);
CHECK_OFFSET(s_decal_datum, next_index, 0x34);
CHECK_OFFSET(s_decal_datum, first_index, 0x38);

/* An attempt to place a decal. The latest count toward the limit on similar decals nearby, even those that fail later.
   expires is in game seconds, with 0 for never. */
struct s_decal_recent_placement
{
	long tag_index;  /* or 0 for an empty entry */
	point3f position;
	real radius;
	point3f requested_position;
	long placement_pass_kind;  /* e_decal_placement_pass */
	real expires;
	dword frame;
};
CHECK_SIZE(s_decal_recent_placement, 0x2c);

/* The decals in the game state: a list for each layer and cluster and one for the decals in no cluster.
   protected_count is the number of decals with is_cache_protected. */
struct s_decal_globals
{
	long layer_cluster_heads[k_decal_layer_count][k_decal_cluster_limit];
	long unassigned_index;
	long protected_count;
	long permanent_count;
	s_decal_recent_placement recent_placements[k_decal_recent_placement_count];
};
CHECK_SIZE(s_decal_globals, 0x3c2c);
CHECK_OFFSET(s_decal_globals, recent_placements, 0x380c);

/* Allocates the decal records and the decal lists of the game state, and sets up the vertex cache. */
void decals_allocate_pool(void);

/* Forgets the decal records and releases the vertex buffer and the vertex cache. */
void decals_free_vertex_memory(void);

/* Empties all lists and frees every decal for a new map. */
void decals_initialize_for_new_map(void);

/* Unmarks all kept and permanent decals, empties the vertex cache, which deletes them, and closes the
   records. */
void decals_end_map(void);

/* Makes a copy of a decal that belongs to the same group and links it into another cluster. The
   caller chains the copies by next_in_group_index. */
long __stdcall decal_copy_to_cluster(long cluster_index, long source_index);

/* Moves the decals of the unassigned list into the clusters that their positions lie in, when a part of
   the level has been loaded. One that lies in no cluster stays in the list. */
void decals_update_locations(void);

/* Deletes the decals placed by the level and moves all others from the cluster lists to the unassigned
   list. */
void decals_leave_structure_bsp(void);

void __stdcall decals_update_clusters(long old_cluster_mask, long new_cluster_mask, long cluster_count);

/* Links a decal to its layer, cluster and vertex cache block. */
long __fastcall decal_create(
	long vertex_block_index, long first_index, short cluster_index, short layer, bool permanent);

/* Starts a new frame of the vertex cache and ages and fades every decal group. */
void __fastcall decals_frame_update(void);

/* Clears the kept marks and deletes every decal group that is not permanent. */
void __fastcall decals_delete_all_temporary(void);

/* Deletes permanent groups whose first decal is in this cluster, or in the unassigned list for -1. */
void __fastcall decals_delete_permanent_in_cluster(short cluster_index);

/* Deletes a decal and the copies that follow it in its group. */
void __fastcall decal_delete_group(long decal_index);

extern s_decal_globals *g_decal_globals;

#endif
