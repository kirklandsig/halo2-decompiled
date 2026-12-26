/* Recorded animations drive units with a stream of control inputs. */

#ifndef SCENARIO_UNIT_PLAYBACK_H
#define SCENARIO_UNIT_PLAYBACK_H

/* Reserve one playback slot in game state. */
void recorded_animation_allocate_pool(void);

/* Start with an empty pool. Ending the map marks the pool invalid. */
void recorded_animation_map_begin(void);
void recorded_animation_map_end(void);

/* Return true only while the object's recording is unfinished. */
bool __fastcall recorded_animation_playing(long object_index);

/* Apply controls through the decoder's last tick. On the next update restore crew control, honor
   requests to fix vehicle motion or delete a unit not tied to a player, and free the slot.
   Free the slot immediately if the unit is missing. */
void __fastcall recorded_animation_update(void);

#endif
