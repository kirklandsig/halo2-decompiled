/* Starts a trick of a flying vehicle: a roll to one side or a loop. */

#ifndef VEHICLE_TRICK_START_H
#define VEHICLE_TRICK_START_H

/* Starts the vehicle's trick and requests a network event. The sender decides whether to transmit it.
   Trick 1 is a roll to the left, 2 a roll to the right and 3 a loop. Always returns true. */
bool __fastcall vehicle_start_trick(long vehicle_index, long trick);

#endif
