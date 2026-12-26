/* Each local player's motion sensor keeps a list of nearby objects and a history of blips.
   Player hints also check the list for threats, even when no blip shows. */

#ifndef RADAR_BLIPS_H
#define RADAR_BLIPS_H

struct s_motion_sensor_globals;

extern s_motion_sensor_globals *g_motion_sensor_globals;

/* Scripts can bypass the motion and camouflage tests. */
extern bool g_motion_sensor_shows_all_objects;

/* Reserves game state for all local sensors. */
void __fastcall motion_sensor_initialize(void);

/* Tells whether an object moves fast enough for the sensor. Vertical speed is scaled by 0.33. The unit of
   a player must reach 1.05 times the reference speed, any other object the minimum speed of the
   HUD's tag. */
bool __fastcall motion_sensor_object_moving(long object_index);

/* Clears the list and the samples of a local player and lets the next tick look up all objects again. */
void __fastcall motion_sensor_reset(long local_player_index);

/* Draws the sensor of a local player around a point, given in pixels from the view's top left.
   Scripted and fallback camera views skip the sensor. */
void __fastcall motion_sensor_render(long local_player_index, short const *origin);

/* Checks the nonplayer list for an enemy vehicle with a boarding seat more than 30 degrees
   off the unit's forward direction, less than 4 units away and moving below 1.5 units per second. */
bool __fastcall motion_sensor_enemy_vehicle_outside_front_cone(long local_player_index);

/* Checks the nonplayer list for enemy bipeds or vehicles within horizontal sensor range.
   Both enemy tests return false if the local player has no unit. */
bool __fastcall motion_sensor_enemy_nearby(long local_player_index);

/* Advances the pulse, refreshes the lists and takes a new sample for each active local player. The units
   of players are looked up on every tick, the other objects only about every half second. */
void __fastcall motion_sensor_sample_players(void);

#endif
