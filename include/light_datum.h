#ifndef LIGHT_DATUM_H
#define LIGHT_DATUM_H

#include "object_queries.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* For attachments and effects, endpoint is position plus forward. A placed light aims toward its target
   or along its axis. When the map search succeeds, map_entry_point is the first sample inside a cluster
   and clip_distance is its distance from the light. */
struct s_light_frame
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
struct s_light_datum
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
	short color_index;
	long parent_index;
	short parent_node_index;
	byte unknown5e[2];
	point3f attach_position;
	vector3f attach_forward;
	vector3f attach_up;
	s_light_frame frame;
	real camouflage_fade;
	real scale;
	real fraction;
	union { vector3f primary_color_vector; color3f primary_color; };
	union { vector3f secondary_color_vector; color3f secondary_color; };
	real intensity;
	real texture_offsets[2];
	real shadow_opacity;
	real shadow_resolution_scale;
	union { real distance_fade; dword distance_fade_bits; };
	real secondary_color_fade;
	real shadow_filter_fade;
	long unknown10c;
};

/* The sizes of a light that is not a sphere: its width at the light, its height as a part of the width, its
   angle, and its near and far distance. */
struct s_light_cone
{
	real values[5];
};

struct s_light_shape
{
	long kind;
	union
	{
		struct { real radius_a, radius_b; } sphere;
		s_light_cone cone;
	};
	bool ready;
    byte unknown19[3];
    vector3f left;
    real origin_offset;
    point3f origin;
    union
    {
        struct { real unused, radius_a, radius_b, radius; } sphere_render;
        struct
        {
            real unused;
            vector3f direction;
            real distance;
            real slope_x, slope_y, aspect;
            real width, height;
            real near_distance, far_distance;
            real far_width, far_height;
            point3f endpoint;
        } cone_render;
    };
};

struct s_light_animation
{
    dword flags;
    long intensity_count;
    byte *intensity;
    long color_count;
    byte *color;
    long texture_offset_count;
    byte *texture_offsets;
};

struct s_light_definition
{
	union { dword flags; long signed_flags; byte flags_low; };
	short kind;
	byte unknown06[2];
	real initial_radius_scale;
	real radius_scale;
	byte unknown10[0x18 - 0x10];
	real radius_a;
	real radius_b;
	s_light_cone cone;
	dword interpolation_flags;
	byte unknown38[8];
	color3f first_secondary_color;
	color3f second_secondary_color;
	color3f first_primary_color;
	color3f second_primary_color;
	real first_intensity;
	real second_intensity;
	byte unknown78[4];
    long bitmap_index;
    byte unknown80[0x94 - 0x80];
    long lens_flare_index;
    real minimum_radius;
    byte unknown9c[4];
	long beam_index;
	short game_type_restriction;
	byte unknowna6[0xb0 - 0xa6];
	real duration;
	byte unknownb4[2];
	short transition;
	short fade_distance;
	short fade_color;
	short fade_range;
	byte unknownbe[2];
	s_light_animation animation;
};

CHECK_SIZE(s_light_frame, 0x44);
CHECK_OFFSET(s_light_frame, position, 0x0);
CHECK_OFFSET(s_light_frame, endpoint, 0xc);
CHECK_OFFSET(s_light_frame, forward, 0x28);
CHECK_OFFSET(s_light_frame, up, 0x34);
CHECK_OFFSET(s_light_frame, radius, 0x40);
CHECK_SIZE(s_light_cone, 0x14);
CHECK_SIZE(s_light_animation, 0x1c);
CHECK_SIZE(s_light_datum, 0x110);
CHECK_OFFSET(s_light_datum, flags, 0x2);
CHECK_OFFSET(s_light_datum, flags_low, 0x2);
CHECK_OFFSET(s_light_datum, tag_index, 0x4);
CHECK_OFFSET(s_light_datum, scenario_index, 0x8);
CHECK_OFFSET(s_light_datum, stamp, 0xc);
CHECK_OFFSET(s_light_datum, first_cluster_reference, 0x10);
CHECK_OFFSET(s_light_datum, start_time, 0x14);
CHECK_OFFSET(s_light_datum, centre, 0x18);
CHECK_OFFSET(s_light_datum, radius, 0x24);
CHECK_OFFSET(s_light_datum, fade_centre, 0x28);
CHECK_OFFSET(s_light_datum, fade_radius, 0x34);
CHECK_OFFSET(s_light_datum, location.cluster_index, 0x48);
CHECK_OFFSET(s_light_datum, owner_index, 0x4c);
CHECK_OFFSET(s_light_datum, name, 0x50);
CHECK_OFFSET(s_light_datum, marker_index, 0x54);
CHECK_OFFSET(s_light_datum, color_index, 0x56);
CHECK_OFFSET(s_light_datum, parent_index, 0x58);
CHECK_OFFSET(s_light_datum, parent_node_index, 0x5c);
CHECK_OFFSET(s_light_datum, attach_position, 0x60);
CHECK_OFFSET(s_light_datum, attach_forward, 0x6c);
CHECK_OFFSET(s_light_datum, attach_up, 0x78);
CHECK_OFFSET(s_light_datum, frame.position, 0x84);
CHECK_OFFSET(s_light_datum, frame.endpoint, 0x90);
CHECK_OFFSET(s_light_datum, frame.forward, 0xac);
CHECK_OFFSET(s_light_datum, frame.up, 0xb8);
CHECK_OFFSET(s_light_datum, frame.radius, 0xc4);
CHECK_OFFSET(s_light_datum, camouflage_fade, 0xc8);
CHECK_OFFSET(s_light_datum, scale, 0xcc);
CHECK_OFFSET(s_light_datum, fraction, 0xd0);
CHECK_OFFSET(s_light_datum, primary_color, 0xd4);
CHECK_OFFSET(s_light_datum, secondary_color, 0xe0);
CHECK_OFFSET(s_light_datum, intensity, 0xec);
CHECK_OFFSET(s_light_datum, texture_offsets, 0xf0);
CHECK_OFFSET(s_light_datum, shadow_opacity, 0xf8);
CHECK_OFFSET(s_light_datum, distance_fade, 0x100);
CHECK_OFFSET(s_light_datum, distance_fade_bits, 0x100);
CHECK_OFFSET(s_light_datum, unknown10c, 0x10c);
CHECK_SIZE(s_light_definition, 0xdc);
CHECK_OFFSET(s_light_definition, flags, 0x0);
CHECK_OFFSET(s_light_definition, signed_flags, 0x0);
CHECK_OFFSET(s_light_definition, flags_low, 0x0);
CHECK_OFFSET(s_light_definition, initial_radius_scale, 0x8);
CHECK_OFFSET(s_light_definition, radius_scale, 0xc);
CHECK_OFFSET(s_light_definition, interpolation_flags, 0x34);
CHECK_OFFSET(s_light_definition, first_secondary_color, 0x40);
CHECK_OFFSET(s_light_definition, second_secondary_color, 0x4c);
CHECK_OFFSET(s_light_definition, first_primary_color, 0x58);
CHECK_OFFSET(s_light_definition, second_primary_color, 0x64);
CHECK_OFFSET(s_light_definition, first_intensity, 0x70);
CHECK_OFFSET(s_light_definition, second_intensity, 0x74);
CHECK_OFFSET(s_light_definition, lens_flare_index, 0x94);
CHECK_OFFSET(s_light_definition, beam_index, 0xa0);
CHECK_OFFSET(s_light_definition, game_type_restriction, 0xa4);
CHECK_OFFSET(s_light_definition, duration, 0xb0);
CHECK_OFFSET(s_light_definition, transition, 0xb6);
CHECK_OFFSET(s_light_definition, animation, 0xc0);

#endif
