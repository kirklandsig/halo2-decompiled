/* Defines the settings, live records and lists for decals, the marks left on surfaces.
   Start with s_decal_tag_settings for placement choices, s_decal_datum for one live decal
   and s_decal_globals for the lists and recent placement attempts.
   A cluster is a region of the level that the renderer can test for visibility. Copies in
   neighboring clusters share the original's vertices and follow its fade one update behind.
   Each view draws the group at most once, in the layer chosen by the decal tag. */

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

/* The layer determines when the decal is drawn and how its color blends with the surface. */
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

/* The flags of a decal's tag. A chain of tags places several decals on the same hit.
   Each decal forms its own group with its copies in other clusters. */
enum
{
	k_decal_chain_shares_choices_flag = 1,  /* the next decal of the chain takes the same random choices */
	_decal_color_interpolation_bit = 1,  /* two bits, the flags of color_interpolate */
	k_decal_color_interpolation_mask = 3,  /* after the shift */
	k_decal_follows_direction_flag = 8,  /* turned along the direction of the hit */
	k_decal_snaps_direction_flag = 0x20,  /* that turn is one of eight */
	/* Height uses the bitmap height to width ratio once for a whole bitmap, twice for a sprite. */
	k_decal_scale_height_by_aspect_flag = 0x100,
};

#define k_pixel32_alpha_opaque 0xff

enum { k_decal_texture_settings_offset = 0x6c };

enum
{
	k_decal_is_cache_protected_flag = 1,
	k_decal_is_permanent_flag = 2,
};

/* The tag of a decal. A random value between its two limits is taken for the radius, the color and the two times. */
struct s_decal_tag_settings
{
	union
	{
		word flags;
		byte low_flags;
	};
	short wrap_mode;  /* selects distance and angle limits for extending the decal onto neighboring faces
	                     in g_decal_wrap_settings_table */
	short layer;  /* e_decal_layer */
	word nearby_limit;  /* reject placement at this many recent nearby attempts with the same tag.
	                       Zero skips both the test and the recording of attempts. */
	byte unknown08[4];
	long next_tag_index;  /* the next decal of the chain, placed together with this one, or NONE */
	real minimum_radius;  /* radii in world units */
	real maximum_radius;
	real nearby_scale;  /* multiplies maximum_radius for the nearby test. Zero counts as one. */
	color3f color_from;
	color3f color_to;
	real lifetime_lower;  /* lifetime and fade time in seconds */
	real lifetime_upper;
	real fade_time_lower;
	real fade_time_upper;
	byte unknown44[0x8c - 0x44];
	long bitmap_index;  /* bitmap tag */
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

/* The draw pass reads this portion of s_decal_tag_settings from k_decal_texture_settings_offset. */
struct s_decal_texture_settings
{
	byte unknown00[0x20];
	long bitmap_index;  /* bitmap tag */
};
CHECK_SIZE(s_decal_texture_settings, 0x24);
CHECK_OFFSET(s_decal_texture_settings, bitmap_index, 0x20);
CHECK_LAYOUT(k_decal_texture_settings_offset + offsetof(s_decal_texture_settings, bitmap_index) ==
	offsetof(s_decal_tag_settings, bitmap_index));

/* A vertex as the vertex cache holds it, with u, v and the luminance in 32 bits (vector3d_pack) */
struct s_decal_quad_vertex
{
	point3f position;
	dword uv_and_luminance;
};
CHECK_SIZE(s_decal_quad_vertex, 0x10);

/* One entry in g_decals. The salt distinguishes successive uses of the same record slot.
   It forms the high 16 bits of the decal index. A copy keeps its own slot's salt.
   The vertex cache keeps the group's shared block if the group head is permanent or
   protected. A protected temporary group can lose that protection to make room and
   still expires on time. */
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
	short last_view_index;  /* NONE when linked. Only the group head records the last world view drawn. */
	short cluster_index;  /* NONE on the unassigned list */
	point3f position;  /* hit point, in instance coordinates for a hit on an instance */
	long creation_time;  /* game tick */
	real lifetime;  /* seconds, 0 for no end */
	real fade_time;  /* seconds at the end of the lifetime */
	union
	{
		dword color;
		struct
		{
			byte rgb_bytes[3];
			byte alpha;
		};
	};
	byte unknown28;
	union
	{
		byte bitmap_index;  /* image within the bitmap tag */
		signed char signed_bitmap_index;
	};
	short quad_count;
	long tag_index;
	long previous_index;  /* previous and next in the layer and cluster list or the unassigned list, or NONE at either end */
	long next_index;
	long first_index;  /* group head, its own index for the original */
	long next_in_group_index;  /* NONE after the last copy */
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

/* Records a placement attempt for the limit on similar decals nearby. Even attempts
   that fail later can count. expires is in game seconds, with 0 for never.
   When all slots are in use, the search favors the lowest frame number and takes
   the last entry in a tie. If the current choice has frame zero, the next entry
   replaces it regardless of age. */
struct s_decal_recent_placement
{
	long tag_index;  /* or 0 for an empty entry */
	point3f position;  /* hit point in world space */
	real radius;  /* maximum tag radius times nearby_scale. The nearby test adds the two radii. */
	point3f requested_position;  /* original hit point, also kept for attempts on neighboring surfaces */
	long placement_pass_kind;  /* e_decal_placement_pass */
	real expires;
	dword frame;  /* render frame used to choose a slot for reuse */
};
CHECK_SIZE(s_decal_recent_placement, 0x2c);

/* The decals in the game state: a list for each layer and cluster and one for the decals in no cluster.
   protected_count counts protected records. decal_create can leave an increment behind. */
struct s_decal_globals
{
	long layer_cluster_heads[k_decal_layer_count][k_decal_cluster_limit];
	long unassigned_index;  /* head of the list, NONE when empty */
	long protected_count;
	long permanent_count;
	s_decal_recent_placement recent_placements[k_decal_recent_placement_count];
};
CHECK_SIZE(s_decal_globals, 0x3c2c);
CHECK_OFFSET(s_decal_globals, recent_placements, 0x380c);

extern s_decal_globals *g_decal_globals;

/* Allocates the decal records and the decal lists of the game state, and sets up the vertex cache. */
void decals_allocate_pool(void);

/* Forgets the decal records and releases the vertex buffer and the vertex cache. */
void decals_free_vertex_memory(void);

/* Empties all lists and frees every decal for a new map. */
void decals_initialize_for_new_map(void);

/* Clears cache protection and permanence, then empties the vertex cache to delete all groups
   and closes the record pool. */
void decals_end_map(void);

/* Copies the group's first decal into another cluster. source_index must name the group head.
   The caller chains the copies by next_in_group_index. Returns the copy's index or NONE if the pool is full. */
long __stdcall decal_copy_to_cluster(long cluster_index, long source_index);

/* Moves the decals of the unassigned list into the clusters that their positions lie in, when a part of
   the level has been loaded. One that lies in no cluster stays in the list. */
void decals_update_locations(void);

/* Deletes permanent groups whose first decal is in a cluster with level decal placements.
   Moves all remaining decals from the cluster lists to the unassigned list. */
void decals_leave_structure_bsp(void);

/* Places level decals in newly visible clusters and removes permanent groups headed in clusters
   that leave the visible set. Only clusters with level decal placements take part.
   The two addresses point to masks with one bit per cluster. */
void __stdcall decals_update_clusters(long previous_mask_address, long current_mask_address, long cluster_count);

/* Allocates a decal record, links it into its layer and cluster and records its vertex cache block.
   The caller fills in the position, creation time, lifetime, fade time and drawing data.
   NONE for first_index starts a group. Otherwise first_index names the group head
   and the caller must set the previous member's next_in_group_index to the new index.
   Returns the decal index, or NONE if allocation fails or too many decals remain protected. */
long __fastcall decal_create(
	long vertex_block_index, long first_index, short cluster_index, short layer, bool permanent);

/* Starts a cache frame and ages each group if the pool is valid. Copies get the head's
   opacity from before this update. */
void __fastcall decals_frame_update(void);

/* Clears cache protection on every decal and deletes every temporary group. */
void __fastcall decals_delete_all_temporary(void);

/* Deletes permanent groups whose first decal is in this cluster, or in the unassigned list for NONE. */
void __fastcall decals_delete_permanent_in_cluster(short cluster_index);

/* Deletes a decal and the copies that follow it in its group. */
void __fastcall decal_delete_group(long decal_index);

#endif
