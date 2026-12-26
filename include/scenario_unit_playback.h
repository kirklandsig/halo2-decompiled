/* Plays recorded animations, streams of control inputs that drive a unit in a scene.
   unit_recording_playback.h declares how to start one and find it. */

#ifndef SCENARIO_UNIT_PLAYBACK_H
#define SCENARIO_UNIT_PLAYBACK_H

/* Reserves the pool of playback slots in the game state. It has a single slot. */
void recorded_animation_allocate_pool(void);

/* Activate and empty the playback pool at map start. Mark it invalid at map end. */
void recorded_animation_map_begin(void);
void recorded_animation_map_end(void);

/* Returns true only while the object's recording is unfinished. */
bool __fastcall recorded_animation_playing(long object_index);

/* Plays each recording for one tick, applying controls through the decoder's last tick. The update after that
   restores crew control and frees the slot. A script can also ask it to delete a unit not tied to a player or
   to fix a vehicle in place: its bodies never move, and the physics of its vehicle type is skipped.
   If the unit is missing the slot is freed at once. */
void __fastcall recorded_animation_update(void);

#endif
