/* Fog entries, plane fog tags and weighted sums for blending nearby fogs.
   Scenario fog entries and skies supply two distance layers and drifting sheets.
   Only skies supply the third layer, whose amount is the same at every distance.
   Nearby clusters can also change the color and amount of fog below a plane. */

#ifndef FOG_RECORDS_H
#define FOG_RECORDS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* Layers disabled by the viewer's own fog entry. */
enum
{
	k_fog_without_first_layer_flag = 1,
	k_fog_without_second_layer_flag = 2,
	k_fog_without_plane_fog_flag = 4,
};

/* Bits of s_plane_fog_definition::flags. */
enum
{
	k_plane_fog_is_ignored_flag = 0x10,
	k_plane_fog_only_from_inside_flag = 0x20,  /* it does not show to a viewer outside */
};

/* A scenario fog or sky supplies the sheet colors, amounts and distance range in world units. */
struct s_fog_sheet_settings
{
	color3f color;
	color3f secondary_color;
	real minimum_amount;
	real maximum_amount;
	real start_distance;
	real end_distance;
	byte unknown28[0x4c - 0x28];
	long tag_index;
};
CHECK_SIZE(s_fog_sheet_settings, 0x50);
CHECK_OFFSET(s_fog_sheet_settings, tag_index, 0x4c);

/* A link from one scenario fog to another. The interpolator gives the blend fraction, clamped to 0 to 1. */
struct s_fog_entry_ramp_link
{
	byte unknown00[0xc];
	short fog_entry_index;
	short interpolator_index;
};
CHECK_SIZE(s_fog_entry_ramp_link, 0x10);

/* fog_state_blend_clusters has room for this many copies of fogs that a ramp is changing. */
enum { k_ramped_fog_entry_limit = 24 };

/* Clusters name a scenario fog. Layer starts and ends are distances in world units.
   The plane blend tints the fog below a plane. */
struct s_fog_entry
{
	byte unknown00[4];
	color3f first_layer_color;
	real blend_distance;  /* Capped at 10 units. Nonpositive values use g_fog_default_blend_distance. */
	byte unknown14[4];
	real first_layer_amount;
	real first_layer_start;
	real first_layer_end;
	color3f second_layer_color;
	byte unknown30[4];
	real second_layer_amount;
	real second_layer_start;
	real second_layer_end;
	byte unknown40[4];
	color3f plane_blend_color;
	real plane_blend_amount;
	real plane_blend_weight; /* Fraction of the plane color and amount supplied by this blend. */
	real plane_blend_offset; /* Added to the plane fog's start distance after weighting. */
	byte unknown5c[0x88 - 0x5c];
	s_fog_sheet_settings sheets;
	long ramp_link_count;
	s_fog_entry_ramp_link *ramp_links;
	real gamma_weight; /* Only positive weights contribute gamma and bloom settings. */
	real brightness_threshold;
	real bloom_strength;
	real gamma; /* 0 counts as 1 when blending. */
	word flags;  /* Layers disabled in this cluster. 0x10 hides the water. */
	byte unknownf2[2];
};
CHECK_SIZE(s_fog_entry, 0xf4);
CHECK_OFFSET(s_fog_entry, first_layer_amount, 0x18);
CHECK_OFFSET(s_fog_entry, second_layer_color, 0x24);
CHECK_OFFSET(s_fog_entry, second_layer_amount, 0x34);
CHECK_OFFSET(s_fog_entry, plane_blend_color, 0x44);
CHECK_OFFSET(s_fog_entry, plane_blend_offset, 0x58);
CHECK_OFFSET(s_fog_entry, sheets, 0x88);
CHECK_OFFSET(s_fog_entry, ramp_link_count, 0xd8);
CHECK_OFFSET(s_fog_entry, gamma_weight, 0xe0);
CHECK_OFFSET(s_fog_entry, flags, 0xf0);

/* A scenario plane fog. With fog collision enabled, a whole cluster of this fog counts as
   solid if material_type is not NONE. A BSP plane has its own material. */
struct s_planar_fog_entry
{
	byte unknown00[8];
	long tag_index;
	short material_type;
	byte unknown0e[2];
};
CHECK_SIZE(s_planar_fog_entry, 0x10);

/* A plane fog tag can change the sheets above a depth threshold. At depth 1 these settings
   have full weight. The tag supplies a sheet texture only if the view has none. */
struct s_plane_fog_sheets
{
	color3f color;
	color3f secondary_color;
	real minimum_amount;
	real maximum_amount;
	real start_distance;
	real end_distance;
	real depth_threshold;
	byte unknown2c[4];
	long tag_index;
};
CHECK_SIZE(s_plane_fog_sheets, 0x34);

/* A plane fog tag sets the distances to full strength along the view and below the plane.
   In flags, 1 is draws_layers_with_plane in s_fog_tag_flags and 2 skips marking geometry
   outside the fog (visibility_query.cpp). The plane fog flags above cover 0x10 and 0x20. */
struct s_plane_fog_definition
{
	word flags;
	byte unknown02[0xc - 2];
	real amount;
	real full_distance;
	real full_depth;
	real fade_start_distance; /* Only tests whether the end exceeds the start. */
	real fade_end_distance; /* For a usable interval the other layers return from one eighth of this height. */
	real height_offset_scale; /* As the viewer rises above the plane, positive values bring the fog's
	                             start nearer and negative values move it farther away.
	                             Clamped to -1 through 1 at lookup. */
	color3f color;
	long sheets_count;
	s_plane_fog_sheets *sheets;
};
CHECK_OFFSET(s_plane_fog_definition, amount, 0xc);
CHECK_OFFSET(s_plane_fog_definition, color, 0x24);
CHECK_OFFSET(s_plane_fog_definition, sheets_count, 0x30);

/* The view reads the first bit from plane tags and the second from sheet tags. */
struct s_fog_tag_flags
{
	byte draws_layers_with_plane : 1;
	byte draws_sheets_early : 1;
	byte : 6;
};

/* Weighted sums of one fog layer. The cluster blend divides them by weight to get the average.
   remaining starts at 1, and each fog added multiplies it by 1 minus its own weight. A sky gives its base
   fog what its directional fogs leave: the first two layers use the product of their shares, the third
   its own. The directional fogs themselves count in full, so weight can exceed 1. Only the sky's blend
   reads remaining. */
struct s_fog_accumulator
{
	color3f color;
	real intensity;
	real start_distance; /* The plane blend adds up plane_blend_offset here */
	real end_distance;   /* and plane_blend_weight here. */
	real weight;
	real remaining;
};

/* Weighted sums of the fog sheet settings from both sky tags and scenario fog entries. remaining shrinks
   like s_fog_accumulator::remaining. Nothing reads it. */
struct s_fog_sheet_accumulator
{
	color3f color;
	color3f secondary_color;
	real minimum_amount;
	real maximum_amount;
	real start_distance;
	real end_distance;
	real weight;
	real remaining;
};
CHECK_SIZE(s_fog_sheet_accumulator, 0x30);

#endif
