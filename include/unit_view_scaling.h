/* How much a zoom level magnifies the view of a unit. */

#ifndef UNIT_VIEW_SCALING_H
#define UNIT_VIEW_SCALING_H

#include "tag_links.h"

// The globals tag supplies melee and stun settings, grenade release offsets
// from the eyes and zoom settings for a unit without a weapon sight.
struct s_unit_player_settings
{
	byte unknown00[0x2c];
	real melee_reference_speed;
	byte unknown30[0x60 - 0x30];
	real grenade_forward_offset;
	real grenade_left_offset;
	real grenade_up_offset;
	byte unknown6c[0x84 - 0x6c];
	real minimum_stun_seconds;
	real maximum_stun_seconds;
	byte unknown8c[0xb8 - 0x8c];
	long zoom_level_count;
	real magnification_minimum;
	real magnification_maximum;
	byte unknownc4[4];
	long zoom_in_sound;
	byte unknowncc[4];
	long zoom_out_sound;
	byte unknownd4[0xe4 - 0xd4];
	s_tag_reference toggle_sounds[6];
};
CHECK_OFFSET(s_unit_player_settings, melee_reference_speed, 0x2c);
CHECK_OFFSET(s_unit_player_settings, grenade_forward_offset, 0x60);
CHECK_OFFSET(s_unit_player_settings, grenade_left_offset, 0x64);
CHECK_OFFSET(s_unit_player_settings, grenade_up_offset, 0x68);
CHECK_OFFSET(s_unit_player_settings, minimum_stun_seconds, 0x84);
CHECK_OFFSET(s_unit_player_settings, maximum_stun_seconds, 0x88);
CHECK_OFFSET(s_unit_player_settings, zoom_level_count, 0xb8);
CHECK_OFFSET(s_unit_player_settings, magnification_minimum, 0xbc);
CHECK_OFFSET(s_unit_player_settings, magnification_maximum, 0xc0);
CHECK_OFFSET(s_unit_player_settings, zoom_in_sound, 0xc8);
CHECK_OFFSET(s_unit_player_settings, zoom_out_sound, 0xd0);
CHECK_OFFSET(s_unit_player_settings, toggle_sounds, 0xe4);

// A zoom level of NONE leaves the view at normal magnification.
real __fastcall unit_zoom_level_scale(long unit_index, short zoom_level);

#endif
