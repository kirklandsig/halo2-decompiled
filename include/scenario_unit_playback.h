/* Recorded animations drive units with a stream of control inputs. */

#ifndef SCENARIO_UNIT_PLAYBACK_H
#define SCENARIO_UNIT_PLAYBACK_H

void recorded_animation_allocate_pool(void);

/* Start with an empty pool. Ending the map marks the pool invalid. */
void recorded_animation_map_begin(void);
void recorded_animation_map_end(void);

/* Return true only while the object's recording is unfinished. */
bool __fastcall recorded_animation_playing(long object_index);

/* Apply one tick of controls, including the last tick. On the next update restore crew control, carry
   out any requests to delete the unit or fix vehicle motion, and free the slot. Drop missing units immediately. */
void __fastcall recorded_animation_update(void);

#endif
