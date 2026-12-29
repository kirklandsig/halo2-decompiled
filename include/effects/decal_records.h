/* Defines the settings, live records and lists for decals, the marks left on surfaces.
   Start with s_decal_tag_settings for placement choices, s_decal_datum for one live decal
   and s_decal_globals for the lists and recent placement attempts.
   A cluster is a region of the level that the renderer can test for visibility. Copies in
   neighboring clusters share the original's vertices and follow its fade one update behind.
   Each view draws the group at most once, in the layer chosen by the decal tag (its settings).
   Permanent decals are the marks that the level itself places. They never expire, but
   decals_update_clusters places them as regions appear and removes them as regions leave view.
   decals_frame_update fades temporary marks and removes expired groups. */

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
	_decal_layer_maximum = 4,  /* maximum per color channel */
	_decal_layer_inverse_alpha = 5,  /* covers where the alpha of its bitmap is low */
	_decal_layer_test = 6,  /* plain red, in front of everything */
	k_decal_layer_count = 7,
};

/* The flags of a decal's tag. A chain of tags places several decals on the same hit.
   Each decal forms its own group with its copies in other clusters. */
enum
{
	k_decal_chain_shares_choices_flag = 1,  /* share angle, sequence and random fractions with the next tag */
	_decal_color_interpolation_bit = 1,  /* two bits, the flags of color_interpolate */
	k_decal_color_interpolation_mask = 3,  /* after the shift */
	k_decal_follows_direction_flag = 8,  /* take the angle from the hit direction if its dot product
	                                        with the surface normal is below -0.0001 */
	k_decal_snaps_direction_flag = 0x20,  /* only with the flag above: snap the tangent to the one of eight directions most opposed to the hit */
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

/* Settings for one decal. Random fractions choose the radius, lifetime and fade time
   and blend the two colors by red, green and blue or by hue, saturation and value.
   A chain can share the fractions. */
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
	word nearby_limit;  /* limit on recent nearby attempts with this tag. Zero skips testing and recording. */
	byte unknown08[4];
	long next_tag_index;  /* next tag to try on the same hit after creation succeeds, or NONE */
	real minimum_radius;  /* in world units for a hit on the level. A hit on an instance, a placed copy of a
	                        shared mesh, uses the instance's own units. */
	real maximum_radius;
	real nearby_scale;  /* multiplies maximum_radius for the nearby test. Zero counts as one. */
	color3f color_from;
	color3f color_to;
	real lifetime_lower;  /* lifetime and fade time in seconds */
	real lifetime_upper;
	real fade_time_lower;
	real fade_time_upper;
	byte unknown44[0x8c - 0x44];
	long bitmap_tag_index;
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
CHECK_OFFSET(s_decal_tag_settings, bitmap_tag_index, 0x8c);
CHECK_OFFSET(s_decal_tag_settings, pixels_per_unit, 0xa4);

/* The draw pass reads this portion of s_decal_tag_settings from k_decal_texture_settings_offset. */
struct s_decal_texture_settings
{
	byte unknown00[0x20];
	long bitmap_tag_index;
};
CHECK_SIZE(s_decal_texture_settings, 0x24);
CHECK_OFFSET(s_decal_texture_settings, bitmap_tag_index, 0x20);
CHECK_LAYOUT(k_decal_texture_settings_offset + offsetof(s_decal_texture_settings, bitmap_tag_index) ==
	offsetof(s_decal_tag_settings, bitmap_tag_index));

/* A vertex as the vertex cache holds it. vector3d_pack packs texture coordinates u and v
   and the vertex brightness into 32 bits. */
struct s_decal_quad_vertex
{
	point3f position;
	dword uv_and_luminance;
};
CHECK_SIZE(s_decal_quad_vertex, 0x10);

/* One entry in g_decals. The salt distinguishes successive uses of the same record slot.
   It forms the high 16 bits of the decal index. A copy keeps its own slot's salt.
   The vertex cache keeps the group's shared block while its head is permanent or protected.
   Temporary groups can lose protection to make room and still expire on time. */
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
	short last_view_index;  /* the last world view that drew the group. Only the group head records it. decal_link resets it to NONE. */
	short cluster_index;  /* NONE on the unassigned list */
	point3f position;  /* hit point, in instance coordinates for a hit on an instance */
	long creation_time;  /* game tick */
	real lifetime;  /* seconds, 0 for no end. Ignored for permanent decals. */
	real fade_time;  /* seconds at the end of the lifetime */
	union
	{
		dword color;
		struct
		{
			byte bgr_bytes[3];  /* blue, green, red in memory */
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

/* One recent attempt to place a decal. decal_prepare_projection uses these entries to limit how many
   decals of one tag lie close together. It records each attempt that passes the limit, even one that
   later fails. An entry counts against a new attempt if it has the same tag and a positive radius and
   the two spheres overlap or just touch. expires is in game seconds, 0 for never. At that exact time
   the entry stops counting. Its slot counts as expired only after that time.
   A new attempt takes the first empty or expired slot, else the last with the lowest frame number.
   In that search the next entry always replaces a choice with frame zero. */
struct s_decal_recent_placement
{
	long tag_index;  /* or 0 for an empty entry */
	point3f position;  /* this attempt's world-space hit point, used for the distance test */
	real radius;  /* maximum tag radius times nearby_scale (0 means 1). Add both radii to test. */
	point3f original_hit_position;  /* first hit in world space, shared by attempts on neighboring surfaces */
	long placement_pass_kind;  /* e_decal_placement_pass */
	real expires;
	dword frame;  /* render frame used to choose a slot for reuse */
};
CHECK_SIZE(s_decal_recent_placement, 0x2c);
CHECK_OFFSET(s_decal_recent_placement, original_hit_position, 0x14);

/* One list per layer and cluster, plus one for unassigned decals. Counts include copies.
   decal_create can overcount protection when joining a group and leave either count
   incremented on rejection. */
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

/* Drops the decal pool pointer and releases the vertex buffer.
   The game state allocator ignores the request to free the vertex cache. */
void decals_free_vertex_memory(void);

/* Empties all lists and frees every decal for a new map. */
void decals_initialize_for_new_map(void);

/* Clears cache protection and permanence, then empties the vertex cache to delete all groups
   and closes the record pool. */
void decals_end_map(void);

/* Copies the group's first decal into another cluster and returns the copy's index or NONE if the pool is full.
   source_index must name the group head. The caller chains the copies by next_in_group_index. */
long __stdcall decal_copy_to_cluster(long cluster_index, long source_index);

/* Moves unassigned decals into the clusters at their stored positions when a section of the level
   loads. The search takes every stored position as a world position, even one in the coordinates
   of an instance. Decals outside all clusters stay unassigned. */
void decals_update_locations(void);

/* Deletes permanent groups whose first decal is in a cluster with level decal placements.
   Moves all remaining decals from the cluster lists to the unassigned list. */
void decals_leave_structure_bsp(void);

/* Tries to place level decals in newly visible clusters and deletes permanent groups whose
   first decal is in a cluster that leaves view. Only clusters with level decal placements
   take part. Each address points to a mask with one bit per cluster. */
void __stdcall decals_update_clusters(long previous_mask_address, long current_mask_address, long cluster_count);

/* Allocates and links a decal in its layer and cluster and returns its index or NONE if the pool is full
   or too many decals remain protected. The caller fills in position, times and drawing data.
   NONE for first_index starts a group. Otherwise pass the head and link the previous member's
   next_in_group_index to the new decal. Failure leaves the vertex block with the caller.
   A failed protection check can leave a stale head index in the block's owner entry. */
long __fastcall decal_create(
	long vertex_block_index, long first_index, short cluster_index, short layer, bool permanent);

/* Fades temporary groups and deletes the expired ones. Also starts a new frame in the vertex cache.
   Does nothing if the pool is invalid. Surviving copies get the head's previous opacity. */
void __fastcall decals_frame_update(void);

/* Deletes every group with a temporary head and keeps the permanent ones. First clears cache
   protection if the pool is valid. Always starts a cache frame and scans the pool, valid or not. */
void __fastcall decals_delete_all_temporary(void);

/* Deletes permanent groups headed in this cluster or, for NONE, on the unassigned list. */
void __fastcall decals_delete_permanent_in_cluster(short cluster_index);

/* Deletes this decal and all following copies.
   Leaves the shared block, counts and any preceding group link unchanged. */
void __fastcall decal_delete_group(long decal_index);

#endif
