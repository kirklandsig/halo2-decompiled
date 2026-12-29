/* Finds the seats through which an actor boards a vehicle to reach a rider.
   An actor boards through a seat other than the rider's seat, target_seat_index.
   A boarding seat can target that seat specifically or serve any rider. */

#ifndef VEHICLE_BOARDING_SEATS_H
#define VEHICLE_BOARDING_SEATS_H

/* Returns the first boarding seat with the highest positive approach score, or NONE.
   actor_score_seat_approach gives the score. It falls with distance and rises for a seat that
   controls a weapon. Steering also earns a bonus if the vehicle supports AI driving.
   Only available seats with entry animations qualify. A general boarding seat gets half its score,
   including bonuses. Distance is horizontal to the nearer of the seat marker and entry point,
   or the full distance to the entry point when vertical is set. */
short __fastcall vehicle_choose_boarding_seat(
	long actor_index, long object_index, short target_seat_index, bool vertical);

/* Tests for an available boarding seat for this target without checking the entry animation or score. */
bool __fastcall vehicle_has_boarding_seat(long actor_index, short target_seat_index, long object_index);

#endif
