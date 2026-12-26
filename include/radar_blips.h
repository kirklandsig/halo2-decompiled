/* Each local player's motion sensor tracks up to 16 objects, player units first, and keeps
   the last ten samples of blips. Older blips spread out and fade.
   Player hints also check the list for threats, even when no blip shows. */

#ifndef RADAR_BLIPS_H
#define RADAR_BLIPS_H

struct s_motion_sensor_globals;

extern s_motion_sensor_globals *g_motion_sensor_globals;

/* Scripts can bypass the motion and camouflage tests. */
extern bool g_motion_sensor_shows_all_objects;

/* Reserves game state for all local sensors. */
void __fastcall motion_sensor_initialize(void);

/* Tests the root object's speed in world units per second, scaling vertical velocity by 0.33.
   An object marked at rest counts as stationary. A player's unit must reach 1.05 times the
   reference speed in the globals tag, any other object the minimum speed in the HUD tag. */
bool __fastcall motion_sensor_object_moving(long object_index);

/* Clears one player's list and samples. Resets the shared timer so the next tick searches
   for nonplayer objects again for all active local players with a unit. */
void __fastcall motion_sensor_reset(long local_player_index);

/* Draws the sensor of a local player around a point, given in pixels from the view's top left.
   Scripted and fallback camera views skip the sensor. */
void __fastcall motion_sensor_render(long local_player_index, short const *origin);

/* Checks the nonplayer list for an enemy vehicle with at least one boarding seat.
   The vehicle must be more than 30 degrees off the player's forward direction, less than
   4 world units away and moving below 1.5 world units per second. */
bool __fastcall motion_sensor_enemy_vehicle_outside_front_cone(long local_player_index);

/* Checks the nonplayer list for enemy bipeds or vehicles within horizontal sensor range.
   Both enemy tests return false if the local player has no unit. */
bool __fastcall motion_sensor_enemy_nearby(long local_player_index);

/* Advances the pulse, refreshes the lists and takes a new sample for each active local player. The units
   of players are looked up on every tick, the other objects only about every half second. */
void __fastcall motion_sensor_sample_players(void);

#endif
