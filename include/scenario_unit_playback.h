/* Recorded animations drive units with a stream of control inputs. */

#ifndef SCENARIO_UNIT_PLAYBACK_H
#define SCENARIO_UNIT_PLAYBACK_H

void recorded_animation_allocate_pool(void);
void recorded_animation_map_begin(void);
void recorded_animation_map_end(void);

/* A finished recording can still occupy a slot until the next update. */
bool __fastcall recorded_animation_playing(long object_index);

/* Apply controls until the decoder signals the end. */
void __fastcall recorded_animation_update(void);

#endif
