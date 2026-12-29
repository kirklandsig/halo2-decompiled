/* Each local player's motion sensor tracks up to 16 objects, player units first, and keeps
   the last ten samples of blips. Older blips spread out and fade.
   Player hints also check the list for threats, even when no blip shows. */

#ifndef RADAR_BLIPS_H
#define RADAR_BLIPS_H

#include "globals.h"

enum
{
	k_sensor_object_count = 16,
	k_sensor_sample_count = 10
};

/* The size classes of a blip, as the tag of a unit or a creature stores them */
enum e_sensor_blip_size
{
	_sensor_blip_size_normal = 0,
	_sensor_blip_size_small,
	_sensor_blip_size_large,
	k_sensor_blip_size_count
};

/* One listed object in the sensor image, which is 64 pixels wide and high. */
struct s_motion_sensor_blip
{
	char x;
	char y;
	char type; /* A _sensor_blip_ value of new_hud_frame.h, which chooses the color. */
	char size_class; /* An e_sensor_blip_size. The object's tag sets the size. Speaking blips in multiplayer
	   are large. A blip of type _sensor_blip_pulse, which stands for no object, is normal. */
};

/* The blips seen on one tick */
struct s_motion_sensor_sample
{
	s_motion_sensor_blip blips[k_sensor_object_count];
	long count;
};

// Player units occupy the front of the list. Other units and creatures share the remaining slots.
struct s_motion_sensor_player
{
	__declspec(noinline) void motion_sensor_add_other_object(long object_index);
	s_motion_sensor_sample samples[k_sensor_sample_count];
	long objects[k_sensor_object_count];
	long player_unit_count;
	long other_count;
};

// The sensors of all local players and what they share. sample_index is the slot of the newest sample in
// every player's samples. The older samples follow it in order and wrap around at the end of the array.
// update_ticks counts down to the next search for nonplayer objects.
struct s_motion_sensor_globals
{
	s_motion_sensor_player players[k_local_player_limit];
	long sample_index;
	long update_ticks;
};

CHECK_SIZE(s_motion_sensor_blip, 4);
CHECK_OFFSET(s_motion_sensor_sample, count, 0x40);
CHECK_SIZE(s_motion_sensor_sample, 0x44);
CHECK_OFFSET(s_motion_sensor_player, player_unit_count, 0x2e8);
CHECK_OFFSET(s_motion_sensor_player, other_count, 0x2ec);
CHECK_SIZE(s_motion_sensor_player, 0x2f0);
CHECK_OFFSET(s_motion_sensor_globals, update_ticks, 0xbc4);
CHECK_SIZE(s_motion_sensor_globals, 0xbc8);

extern s_motion_sensor_globals *g_motion_sensor_globals;

/* Scripts can bypass the motion and camouflage tests. */
extern bool g_motion_sensor_shows_all_objects;

/* Reserves game state for all local sensors. */
void __fastcall motion_sensor_initialize(void);

/* Returns true if the object meets its speed threshold for the sensor. An object marked
   at rest counts as stationary. Otherwise the test uses its root object's velocity.
   Speed is in world units per second. Vertical velocity counts at 0.33 of its value.
   A player's unit must reach 1.05 times the forward crouching speed in the globals tag.
   Other objects must reach the minimum speed in the HUD tag. */
bool __fastcall motion_sensor_object_moving(long object_index);

/* Clears one player's list and samples. Resets the shared timer so the next tick searches
   for nonplayer objects again for all active local players with a unit. */
void __fastcall motion_sensor_reset(long local_player_index);

/* Draws the sensor of a local player around a point, given in pixels from the view's top left.
   Draws nothing in the views _camera_view_scripted and _camera_view_other of camera_modes.h. The second
   covers the spectator and a transition to first person. */
void __fastcall motion_sensor_render(long local_player_index, short const *origin);

/* Returns true if the nonplayer list contains an enemy vehicle with at least one boarding seat
   that passes the distance, speed and direction tests. The world positions must be less than
   4 units apart. The vehicle must move below 1.5 world units per second. The direction from
   the player's unit to the vehicle, measured between their bounds centers, must be more than
   30 degrees from the unit's forward direction. */
bool __fastcall motion_sensor_enemy_vehicle_outside_front_cone(long local_player_index);

/* Returns true if the nonplayer list contains an enemy biped or vehicle within horizontal
   sensor range, even if it has no visible blip.
   Both enemy tests return false if the local player has no unit. */
bool __fastcall motion_sensor_enemy_nearby(long local_player_index);

/* Advances the pulse, refreshes the lists and takes a new sample for each active local player.
   The search for player units runs every tick. The search for other objects runs about every
   half second. Each new sample checks the listed objects again for visibility and range. */
void __fastcall motion_sensor_sample_players(void);

#endif
