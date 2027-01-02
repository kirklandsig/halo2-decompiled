/* Holds the records of the liquid tag and the functions that animate and draw a liquid.
   Liquid effects draw strips of sprites along arcs. Animated noise moves the strips.
   Curves control their opacity over time and with the viewing angle.
   The pool of liquids that objects carry is in liquids.h. */

#ifndef LIQUID_DRAW_H
#define LIQUID_DRAW_H

#include "layout_checks.h"
#include "real_math_types.h"
#include "particle_properties.h"
#include "base_definitions.h"

enum { k_liquid_noise_level_count = 9 };

/* What decides where a liquid ends and how opaque it is. */
enum e_liquid_kind
{
	_liquid_kind_effect_driven = 0,  /* an effect sets the opacity */
	_liquid_kind_targeted = 1,       /* a projectile sets the endpoint and restarts the fade */
	_liquid_kind_retarget = 2        /* no liquid of its own, on a projectile it retargets those of the owner */
};

// A liquid in the draw queue. liquid_queue_draw supplies the marker axes and packs opacity into one byte.
// Object attachments use NONE for liquid_index when they draw a liquid without a pool record.
// First-person weapons cut up to two subdivision levels.
struct s_liquid_draw_payload
{
	union
	{
		byte weapon_view_byte;  /* liquid_queue_draw stores the whole byte. */
		bool is_weapon_view;
	};
	byte opacity;
	byte unknown02[2];
	long object_index;
	long tag_index;
	long liquid_index;
	point3f position;
	point3f endpoint;
	vector3f forward;
	vector3f up;
};
CHECK_SIZE(s_liquid_draw_payload, 0x40);

// One strip of sprites along an arc. The strips share the arc's bitmap tag. Each selects a bitmap within it and
// supplies its own curves. Each curve is a block of tag data that the functions in tag_function.h evaluate.
struct s_liquid_strip
{
	byte unknown00[0xc];
	short bitmap_index;
	byte unknown0e[2];
	/* The size and the color run along the arc, from 0 at its start to 1 at its end. */
	s_tag_data half_height_curve;
	s_tag_data color_curve;
	s_tag_data opacity_curve;  /* Over time, in seconds. Each strip is a second ahead of the one before. */
	s_tag_data facing_opacity_curve;  /* 0 if the camera looks across the marker's forward axis, 1 if along it. */
	s_tag_data half_width_curve;
};

// One arc in the liquid tag. Copies can rotate about the marker's forward axis unless targeted.
// Noise bends the arc. Each successive level halves the spacing between noise samples along it.
struct s_liquid_arc
{
	byte flags;  /* k_liquid_arc_*_flag in liquid_draw.cpp */
	byte unknown01;
	short subdivision_exponent;  /* 4 << exponent segments at full detail. */
	real length;
	short copies;
	byte unknown0a[2];
	real cone_angle;
	real period;  /* Seconds for one turn of the copies. Zero keeps them still. */
	byte unknown14[0x20 - 0x14];
	long material_effects_tag_index;  /* The sounds and effects of a surface that the arc hits, or NONE. */
	byte unknown24[4];
	long bitmap_tag_index;
	byte unknown2c[0x34 - 0x2c];
	/* How far the noise moves each point of the arc to its two sides. The bias shifts the vertical noise,
	   and 1 leaves it alone. */
	s_tag_data horizontal_curve;
	s_tag_data vertical_curve;
	real vertical_bias;
	s_tag_data weight_curve;  /* Share of the finer noise levels along the arc. */
	byte unknown50[0x90 - 0x50];
	real rates[k_liquid_noise_level_count];  /* Cycles per second of each noise level. */
	byte unknownb4[0xd0 - 0xb4];
	word active_levels;  /* One bit for each noise level. */
	byte unknownd2[2];
	long strip_count;
	s_liquid_strip *strips;
	/* Each of these two gives one value for a whole copy of the arc. The first scales the noise and the second
	   the opacity. The input starts at 1. A hit supplies the fraction of the current trace.
	   A targeted arc with positive length uses the distance to its target divided by that length.
	   The input stays between 0 and 1. */
	s_tag_data amplitude_curve;
	s_tag_data alpha_curve;
};

// The liquid tag. Distance fading applies only if far_distance exceeds near_distance.
struct s_liquid_definition
{
	short unknown00;
	short kind;  /* e_liquid_kind */
	long marker_name;  /* Starting point of the arcs on the object. */
	byte unknown08[0x40 - 8];
	real near_distance;
	real far_distance;
	byte unknown48[0x68 - 0x48];
	long arc_count;
	s_liquid_arc *arc_list;
};

CHECK_SIZE(s_liquid_arc, 0xec);
CHECK_OFFSET(s_liquid_arc, period, 0x10);
CHECK_OFFSET(s_liquid_arc, horizontal_curve, 0x34);
CHECK_OFFSET(s_liquid_arc, rates, 0x90);
CHECK_OFFSET(s_liquid_arc, active_levels, 0xd0);
CHECK_OFFSET(s_liquid_arc, strips, 0xd8);
CHECK_OFFSET(s_liquid_definition, marker_name, 4);
CHECK_OFFSET(s_liquid_definition, arc_count, 0x68);
CHECK_OFFSET(s_liquid_definition, arc_list, 0x6c);

struct s_liquid_arc_noise;

/* Gives an arc new noise to start with: zero phases, nine seeds from the game's random sequence and two offsets
   from 0 to 1, one for rotation in turns and one for opacity in seconds. */
void __fastcall liquid_noise_randomize(s_liquid_arc_noise *arc_noise);

/* Advances the animation of one arc by the elapsed time in seconds. A null arc_noise selects the noise shared by
   the arcs that have none of their own. Positive elapsed time advances the opacity clock, rotation if the period is
   nonzero and phases with positive rates. Each phase wraps at one cycle and increments its seed once even if several
   cycles elapsed. */
void __stdcall liquid_noise_advance(s_liquid_arc_noise *arc_noise, const s_liquid_arc *arc, real elapsed);

/* Draws up to eight copies of each arc in the tag queued by liquid_queue_draw, with optional distance fade.
   A liquid index of NONE advances shared noise by 1/30 second per arc drawn. Targeted arcs use the supplied
   endpoint. Other arcs can hit a surface and trigger material effects and sounds. */
void __stdcall liquid_draw(void *payload_data);

#endif
