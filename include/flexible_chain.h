/* Antennas hang from object markers. Their linked nodes swing as the object moves. */

#ifndef FLEXIBLE_CHAIN_H
#define FLEXIBLE_CHAIN_H

#include "base_definitions.h"

void __stdcall antennas_pool_create();

/* Makes the antenna pool valid and empties it. */
void __stdcall antennas_activate();

/* Marks the pool invalid without releasing its chains. */
void __stdcall antennas_deactivate();

/* Lets go of the antenna pool without freeing it. */
void __stdcall antennas_pool_forget();

/* Creates an antenna in its rest shape at the world origin. Only chains with at least two segments
   swing and follow the object's marker. Returns NONE if either index is NONE or the pool is full. */
long __stdcall antenna_chain_create(long tag_index, long object_index);

void __stdcall antenna_chain_release(long antenna_index);

/* Resets the idle counter of a swinging antenna. If more than five frame updates have passed since the last reset,
   the antenna first catches up with three steps of a twentieth of a second each. */
void __stdcall antenna_catch_up(long unused, long antenna_index);

/* Queues the attachment point for sorting in the view group only. The draw callback is empty. */
void __stdcall antenna_queue_draw(short render_group, long antenna_index);

/* Advances swinging antennas that still have an object. Each call increments the idle counter
   before testing whether it is below five. Nothing calls antenna_catch_up to reset it, so simulation
   stops on the fifth update.
   dt is in seconds. Each step takes at most a fifteenth of a second. */
void __stdcall antennas_chains_advance_all(real dt);

#endif
