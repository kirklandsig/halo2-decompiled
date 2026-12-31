/* Declares unit_zoom_level_scale, the magnification of a unit's zoom level, and s_unit_player_settings,
   the player settings of the globals tag. A unit can use its own zoom when its weapon has no sight.
   The player settings supply that zoom. They also govern crouching, melee, grenade release, stun and
   the sounds of camouflage and the flashlight. */

#ifndef UNIT_VIEW_SCALING_H
#define UNIT_VIEW_SCALING_H

#include "tag_links.h"

enum { k_unit_toggle_sound_count = 6 };

/* The globals tag supplies these settings to every player. */
struct s_unit_player_settings
{
	byte unknown00[0x2c];
	real melee_reference_speed; /* Forward speed in world units per second. Above 90% of a positive
	                              reference speed, a melee attack starts at half damage scale.
	                              A biped airborne for more than 15 ticks starts at full scale instead. */
	byte unknown30[0x3c - 0x30];
	real crouched_forward; /* Speed of a player who crouches forward, in world units per second. */
	byte unknown40[0x60 - 0x40];
	/* Distances from the throw origin along the three aiming axes, in world units. */
	real grenade_forward_offset;
	real grenade_left_offset;
	real grenade_up_offset;
	byte unknown6c[0x78 - 0x6c];
	/* Each penalty is the fraction of speed lost at full stun. Turning the view and
	   jumping share a penalty. Walking uses its own. */
	real walking_stun_penalty;
	real turn_and_jump_stun_penalty;
	byte unknown80[4];
	real minimum_stun_seconds;
	real maximum_stun_seconds;
	byte unknown8c[0xb8 - 0x8c];
	long zoom_level_count;
	real magnification_minimum;
	real magnification_maximum;
	byte unknownc4[4];
	/* Sound tag indices, or NONE for a silent transition. */
	long zoom_in_sound;
	byte unknowncc[4];
	long zoom_out_sound;
	byte unknownd4[0xe4 - 0xd4];
	/* Camouflage on, off, refused and ready, then flashlight off and on. */
	s_tag_reference toggle_sounds[k_unit_toggle_sound_count];
};
CHECK_OFFSET(s_unit_player_settings, melee_reference_speed, 0x2c);
CHECK_OFFSET(s_unit_player_settings, crouched_forward, 0x3c);
CHECK_OFFSET(s_unit_player_settings, grenade_forward_offset, 0x60);
CHECK_OFFSET(s_unit_player_settings, grenade_left_offset, 0x64);
CHECK_OFFSET(s_unit_player_settings, grenade_up_offset, 0x68);
CHECK_OFFSET(s_unit_player_settings, walking_stun_penalty, 0x78);
CHECK_OFFSET(s_unit_player_settings, turn_and_jump_stun_penalty, 0x7c);
CHECK_OFFSET(s_unit_player_settings, minimum_stun_seconds, 0x84);
CHECK_OFFSET(s_unit_player_settings, maximum_stun_seconds, 0x88);
CHECK_OFFSET(s_unit_player_settings, zoom_level_count, 0xb8);
CHECK_OFFSET(s_unit_player_settings, magnification_minimum, 0xbc);
CHECK_OFFSET(s_unit_player_settings, magnification_maximum, 0xc0);
CHECK_OFFSET(s_unit_player_settings, zoom_in_sound, 0xc8);
CHECK_OFFSET(s_unit_player_settings, zoom_out_sound, 0xd0);
CHECK_OFFSET(s_unit_player_settings, toggle_sounds, 0xe4);

/* Returns the magnification for the unit's zoom level. Pass a zero-based level or NONE for
   normal magnification (1). A usable weapon sight takes precedence. Its levels progress
   geometrically, with a single level at the minimum.
   An out-of-range weapon level gives 1. If the weapon blocks unit zoom, the fallback is 1.
   Otherwise the unit's levels are evenly spaced, with a single level at the maximum.
   The caller must keep the unit level in range. */
real __fastcall unit_zoom_level_scale(long unit_index, short zoom_level);

#endif
