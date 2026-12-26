/* The fogs of a level as the tags and the scenario hold them, and the sums that the fogs around a viewer are added up
   in (fog_state_blend_clusters). A fog has up to three layers: two that grow with the distance and a third without
   distances. A plane fog fills the space below a plane, and the sheets are the drifting fog that fog_sheets.cpp draws. */

#ifndef FOG_RECORDS_H
#define FOG_RECORDS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* The sheets of a fog entry or of a sky */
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

/* A fog that a fog entry turns into, and the value of the scenario that says how far, from 0 to 1 */
struct s_fog_entry_ramp_link
{
	byte unknown00[0xc];
	short fog_entry_index;
	short interpolator_index;
};
CHECK_SIZE(s_fog_entry_ramp_link, 0x10);

/* A fog of the scenario, which its clusters name. The plane blend is what it mixes into the plane fog. */
struct s_fog_entry
{
	byte unknown00[4];
	color3f first_layer_color;
	real blend_distance;  /* over which it fades around its clusters, or 0 for g_fog_default_blend_distance */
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
	real plane_blend_weight;
	real plane_blend_offset;
	byte unknown5c[0x88 - 0x5c];
	s_fog_sheet_settings sheets;
	long ramp_link_count;
	s_fog_entry_ramp_link *ramp_links;
	real gamma_weight;  /* 0 leaves the brightness of the picture alone */
	real brightness_threshold;
	real bloom_strength;
	real gamma;
	word flags;  /* k_fog_without_ */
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

/* The fogs that the flags of the viewer's own fog entry switch off */
enum
{
	k_fog_without_first_layer_flag = 1,
	k_fog_without_second_layer_flag = 2,
	k_fog_without_plane_fog_flag = 4,
};

/* A plane fog of the scenario. material_type is what a point in it reports, or NONE. */
struct s_planar_fog_entry
{
	byte unknown00[8];
	long tag_index;
	short material_type;
	byte unknown0e[2];
};
CHECK_SIZE(s_planar_fog_entry, 0x10);

/* What a plane fog does to the sheets of a viewer who is deep in it. The settings blend in above the threshold and take
   full effect at depth 1. The sheets tag only counts if the view has none yet. */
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

enum
{
	k_plane_fog_is_ignored_flag = 0x10,
	k_plane_fog_only_from_inside_flag = 0x20,  /* it does not show to a viewer outside */
};

/* The tag of a plane fog. Its first byte is an s_fog_tag_flags. */
struct s_plane_fog_definition
{
	word flags;
	byte unknown02[0xc - 2];
	real amount;
	real full_distance;
	real full_depth;
	real fade_start_distance;  /* above the plane the other layers come back between these two */
	real fade_end_distance;
	real height_offset_scale;
	color3f color;
	long sheets_count;
	s_plane_fog_sheets *sheets;
};
CHECK_OFFSET(s_plane_fog_definition, amount, 0xc);
CHECK_OFFSET(s_plane_fog_definition, color, 0x24);
CHECK_OFFSET(s_plane_fog_definition, sheets_count, 0x30);

/* The start of the tag of a plane fog, which uses the first bit, and of fog sheets, which use the second */
struct s_fog_tag_flags
{
	byte draws_layers_with_plane : 1;
	byte draws_sheets_early : 1;
	byte : 6;
};

/* A sum of fog layers, each multiplied by its weight; dividing by weight gives the average. remaining is the share that
   the fogs added so far leave open. */
struct s_fog_accumulator
{
	color3f color;
	real intensity;
	real distance;
	real end_distance_or_depth;  /* or the weight of the mix, for the plane blend */
	real weight;
	real remaining;
};

/* Weighted sheet settings from both sky tags and scenario fog entries. */
struct s_weighted_accumulator
{
	color3f color;
	color3f secondary_color;
	real minimum_amount;
	real maximum_amount;
	real start_distance;
	real end_distance;
	real weight;
	real remainder;
};
CHECK_SIZE(s_weighted_accumulator, 0x30);

#endif
