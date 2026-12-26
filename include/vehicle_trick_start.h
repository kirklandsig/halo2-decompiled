/* A flying vehicle can roll to either side or loop. */

#ifndef VEHICLE_TRICK_START_H
#define VEHICLE_TRICK_START_H

/* Sets the trick and restarts its timer. Zero clears the trick, 1 rolls left, 2 rolls right and 3 loops.
   Requests a network event even when clearing the trick. Always returns true. */
bool __fastcall vehicle_start_trick(long vehicle_index, long trick);

#endif
