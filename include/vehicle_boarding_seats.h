/* An actor can board an occupied vehicle through a seat aimed at a particular rider or at any rider. */

#ifndef VEHICLE_BOARDING_SEATS_H
#define VEHICLE_BOARDING_SEATS_H

/* Returns the first seat with the highest positive approach score and an entry animation, or NONE.
   A general boarding seat gets half its score. A vertical approach uses the full distance to the entry point. */
short __fastcall vehicle_choose_boarding_seat(
	long actor_index, long object_index, short target_seat_index, bool vertical);

/* Tests for an available boarding seat for this target without checking the entry animation or score. */
bool __fastcall vehicle_has_boarding_seat(long actor_index, short target_seat_index, long object_index);

#endif
