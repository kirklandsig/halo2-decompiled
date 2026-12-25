#ifndef LIGHT_DATUM_H
#define LIGHT_DATUM_H

#include "object_queries.h"
#include "real_math_types.h"
#include <stddef.h>

/* For attachments and effects, endpoint is position plus forward. A placed light aims toward its target
   or along its axis. When the map search succeeds, map_entry_point is the first sample inside a cluster
   and clip_distance is its distance from the light. */
struct s_light_frame_ab
{
    point3f position;
    point3f endpoint;
    real clip_distance;
    point3f map_entry_point;
    vector3f forward;
    vector3f up;
    real radius;
};

/* A light. The bits of flags: 0x1 it may be lit, 0x2 it is lit, 0x4 it is a placement of the scenario, 0x8
   it is in the cluster partition, 0x10 it goes out after a time, 0x20 a bit copied from the placement.
   owner_index is the object it is an attachment of, parent_index the object that an effect put it on, with a
   place relative to the node in the attach fields. centre and radius are the sphere it reaches, and the fade
   sphere is the one for the distance fades. stamp is that of the last visibility pass that met the light. */
struct s_light_ab
{
	short salt;
	union { word flags; byte flags_low; };
	long tag_index;
	long scenario_index;
	long stamp;
	long first_cluster_reference;
	long start_time;
	point3f centre;
	real radius;
	point3f fade_centre;
	real fade_radius;
	point3f location_point;
	s_location location;
	long owner_index;
	long name;
	short marker_index;
	short colour_index;
	long parent_index;
	short parent_node_index;
	byte unknown5e[2];
	point3f attach_position;
	vector3f attach_forward;
	vector3f attach_up;
	s_light_frame_ab frame;
	real camouflage_fade;
	real scale;
	real fraction;
	union { vector3f colour_a; color3f colour; };
	union { vector3f colour_b; color3f pair_colour; };
	real intensity;
	real pair[2];
	real shadow_opacity;
	real fade_fc;
	real fade;
	real secondary_color_fade;
	real shadow_filter_fade;
	long unknown10c;
};

/* The sizes of a light that is not a sphere: its width at the light, its height as a part of the width, its
   angle, and its near and far distance. */
struct s_light_cone_ab
{
	real values[5];
};

struct s_light_animation_ab
{
    dword flags;
    long intensity_count;
    byte *intensity;
    long colour_count;
    byte *colour;
    long pair_count;
    byte *pair;
};

struct s_light_definition_ab
{
	union { dword flags; long signed_flags; byte flags_low; };
	short kind;
	byte unknown06[2];
	real initial_radius_scale;
	real radius_scale;
	byte unknown10[0x18 - 0x10];
	real radius_a;
	real radius_b;
	s_light_cone_ab cone;
	dword interpolation_flags;
	byte unknown38[8];
	color3f first_pair_colour;
	color3f second_pair_colour;
	color3f first_colour;
	color3f second_colour;
	real first_intensity;
	real second_intensity;
	byte unknown78[4];
    long bitmap_index;
    byte unknown80[0x94 - 0x80];
    long lens_flare_index;
    real minimum_radius;
    byte unknown9c[4];
	long beam_index;
	short unknowna4;
	byte unknowna6[0xb0 - 0xa6];
	real duration;
	byte unknownb4[2];
	short transition;
	short fade_distance;
	short fade_colour;
	short fade_range;
	byte unknownbe[2];
	s_light_animation_ab animation;
};

typedef char assert_light_frame_ab_size[(sizeof(s_light_frame_ab) == 0x44) ? 1 : -1];
typedef char assert_light_frame_ab_position[(offsetof(s_light_frame_ab, position) == 0x0) ? 1 : -1];
typedef char assert_light_frame_ab_endpoint[(offsetof(s_light_frame_ab, endpoint) == 0xc) ? 1 : -1];
typedef char assert_light_frame_ab_forward[(offsetof(s_light_frame_ab, forward) == 0x28) ? 1 : -1];
typedef char assert_light_frame_ab_up[(offsetof(s_light_frame_ab, up) == 0x34) ? 1 : -1];
typedef char assert_light_frame_ab_radius[(offsetof(s_light_frame_ab, radius) == 0x40) ? 1 : -1];
typedef char assert_light_cone_ab_size[(sizeof(s_light_cone_ab) == 0x14) ? 1 : -1];
typedef char assert_light_animation_ab_size[(sizeof(s_light_animation_ab) == 0x1c) ? 1 : -1];
typedef char assert_light_ab_size[(sizeof(s_light_ab) == 0x110) ? 1 : -1];
typedef char assert_light_ab_flags[(offsetof(s_light_ab, flags) == 0x2) ? 1 : -1];
typedef char assert_light_ab_flags_low[(offsetof(s_light_ab, flags_low) == 0x2) ? 1 : -1];
typedef char assert_light_ab_tag_index[(offsetof(s_light_ab, tag_index) == 0x4) ? 1 : -1];
typedef char assert_light_ab_scenario_index[(offsetof(s_light_ab, scenario_index) == 0x8) ? 1 : -1];
typedef char assert_light_ab_stamp[(offsetof(s_light_ab, stamp) == 0xc) ? 1 : -1];
typedef char assert_light_ab_first_cluster_reference[(offsetof(s_light_ab, first_cluster_reference) == 0x10) ? 1 : -1];
typedef char assert_light_ab_start_time[(offsetof(s_light_ab, start_time) == 0x14) ? 1 : -1];
typedef char assert_light_ab_centre[(offsetof(s_light_ab, centre) == 0x18) ? 1 : -1];
typedef char assert_light_ab_radius[(offsetof(s_light_ab, radius) == 0x24) ? 1 : -1];
typedef char assert_light_ab_location_cluster_index[(offsetof(s_light_ab, location.cluster_index) == 0x48) ? 1 : -1];
typedef char assert_light_ab_owner_index[(offsetof(s_light_ab, owner_index) == 0x4c) ? 1 : -1];
typedef char assert_light_ab_name[(offsetof(s_light_ab, name) == 0x50) ? 1 : -1];
typedef char assert_light_ab_marker_index[(offsetof(s_light_ab, marker_index) == 0x54) ? 1 : -1];
typedef char assert_light_ab_colour_index[(offsetof(s_light_ab, colour_index) == 0x56) ? 1 : -1];
typedef char assert_light_ab_parent_index[(offsetof(s_light_ab, parent_index) == 0x58) ? 1 : -1];
typedef char assert_light_ab_parent_node_index[(offsetof(s_light_ab, parent_node_index) == 0x5c) ? 1 : -1];
typedef char assert_light_ab_attach_position[(offsetof(s_light_ab, attach_position) == 0x60) ? 1 : -1];
typedef char assert_light_ab_attach_forward[(offsetof(s_light_ab, attach_forward) == 0x6c) ? 1 : -1];
typedef char assert_light_ab_attach_up[(offsetof(s_light_ab, attach_up) == 0x78) ? 1 : -1];
typedef char assert_light_ab_frame_position[(offsetof(s_light_ab, frame.position) == 0x84) ? 1 : -1];
typedef char assert_light_ab_frame_endpoint[(offsetof(s_light_ab, frame.endpoint) == 0x90) ? 1 : -1];
typedef char assert_light_ab_frame_forward[(offsetof(s_light_ab, frame.forward) == 0xac) ? 1 : -1];
typedef char assert_light_ab_frame_up[(offsetof(s_light_ab, frame.up) == 0xb8) ? 1 : -1];
typedef char assert_light_ab_frame_radius[(offsetof(s_light_ab, frame.radius) == 0xc4) ? 1 : -1];
typedef char assert_light_ab_camouflage_fade[(offsetof(s_light_ab, camouflage_fade) == 0xc8) ? 1 : -1];
typedef char assert_light_ab_scale[(offsetof(s_light_ab, scale) == 0xcc) ? 1 : -1];
typedef char assert_light_ab_fraction[(offsetof(s_light_ab, fraction) == 0xd0) ? 1 : -1];
typedef char assert_light_ab_colour[(offsetof(s_light_ab, colour) == 0xd4) ? 1 : -1];
typedef char assert_light_ab_pair_colour[(offsetof(s_light_ab, pair_colour) == 0xe0) ? 1 : -1];
typedef char assert_light_ab_intensity[(offsetof(s_light_ab, intensity) == 0xec) ? 1 : -1];
typedef char assert_light_ab_pair[(offsetof(s_light_ab, pair) == 0xf0) ? 1 : -1];
typedef char assert_light_ab_shadow_opacity[(offsetof(s_light_ab, shadow_opacity) == 0xf8) ? 1 : -1];
typedef char assert_light_ab_unknown10c[(offsetof(s_light_ab, unknown10c) == 0x10c) ? 1 : -1];
typedef char assert_light_definition_ab_size[(sizeof(s_light_definition_ab) == 0xdc) ? 1 : -1];
typedef char assert_light_definition_ab_flags[(offsetof(s_light_definition_ab, flags) == 0x0) ? 1 : -1];
typedef char assert_light_definition_ab_signed_flags[(offsetof(s_light_definition_ab, signed_flags) == 0x0) ? 1 : -1];
typedef char assert_light_definition_ab_flags_low[(offsetof(s_light_definition_ab, flags_low) == 0x0) ? 1 : -1];
typedef char assert_light_definition_ab_initial_radius_scale[(offsetof(s_light_definition_ab, initial_radius_scale) == 0x8) ? 1 : -1];
typedef char assert_light_definition_ab_radius_scale[(offsetof(s_light_definition_ab, radius_scale) == 0xc) ? 1 : -1];
typedef char assert_light_definition_ab_interpolation_flags[(offsetof(s_light_definition_ab, interpolation_flags) == 0x34) ? 1 : -1];
typedef char assert_light_definition_ab_first_pair_colour[(offsetof(s_light_definition_ab, first_pair_colour) == 0x40) ? 1 : -1];
typedef char assert_light_definition_ab_second_pair_colour[(offsetof(s_light_definition_ab, second_pair_colour) == 0x4c) ? 1 : -1];
typedef char assert_light_definition_ab_first_colour[(offsetof(s_light_definition_ab, first_colour) == 0x58) ? 1 : -1];
typedef char assert_light_definition_ab_second_colour[(offsetof(s_light_definition_ab, second_colour) == 0x64) ? 1 : -1];
typedef char assert_light_definition_ab_first_intensity[(offsetof(s_light_definition_ab, first_intensity) == 0x70) ? 1 : -1];
typedef char assert_light_definition_ab_second_intensity[(offsetof(s_light_definition_ab, second_intensity) == 0x74) ? 1 : -1];
typedef char assert_light_definition_ab_lens_flare_index[(offsetof(s_light_definition_ab, lens_flare_index) == 0x94) ? 1 : -1];
typedef char assert_light_definition_ab_beam_index[(offsetof(s_light_definition_ab, beam_index) == 0xa0) ? 1 : -1];
typedef char assert_light_definition_ab_unknowna4[(offsetof(s_light_definition_ab, unknowna4) == 0xa4) ? 1 : -1];
typedef char assert_light_definition_ab_duration[(offsetof(s_light_definition_ab, duration) == 0xb0) ? 1 : -1];
typedef char assert_light_definition_ab_transition[(offsetof(s_light_definition_ab, transition) == 0xb6) ? 1 : -1];
typedef char assert_light_definition_ab_animation[(offsetof(s_light_definition_ab, animation) == 0xc0) ? 1 : -1];

#endif
