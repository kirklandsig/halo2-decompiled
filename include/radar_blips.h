/* The motion sensor. */

#ifndef RADAR_BLIPS_H
#define RADAR_BLIPS_H

struct s_motion_sensor_globals;

void __fastcall motion_sensor_initialize(void);

/* Tells whether an object moves fast enough for the sensor. Vertical speed is scaled by 0.33. The unit of
   a player must reach 1.05 times a speed from the globals, any other object the minimum speed of the
   HUD's tag. */
bool __fastcall motion_sensor_object_moving(long object_index);

/* Clears the list and the samples of a local player and lets the next tick look up all objects again. */
void __fastcall motion_sensor_reset(long local_player_index);

/* Draws the sensor of a local player around a point, given in pixels from the corner of the view. */
void __fastcall motion_sensor_render(long local_player_index, short const *origin);

bool __fastcall motion_sensor_enemy_vehicle_outside_front_cone(long local_player_index);
bool __fastcall motion_sensor_enemy_nearby(long local_player_index);

/* Advances the pulse, refreshes the lists and takes a new sample for each active local player. The units
   of players are looked up on every tick, the other objects only about every half second. */
void __fastcall motion_sensor_sample_players(void);

extern s_motion_sensor_globals *g_motion_sensor_globals;
extern bool g_motion_sensor_shows_all_objects;

#endif
