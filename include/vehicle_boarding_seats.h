/* The seats from which an actor can board a vehicle that someone else sits in: whether there is one for a
   given seat, and which is the best. */

#ifndef VEHICLE_BOARDING_SEATS_H
#define VEHICLE_BOARDING_SEATS_H

/* Returns the best boarding seat the actor can enter for seat_index, or NONE. */
short __fastcall vehicle_choose_boarding_seat(
	long actor_index, long object_index, short seat_index, bool vertical);

/* Tells whether the actor can take any boarding seat that belongs to seat_index or to no seat in
   particular. */
bool __fastcall vehicle_has_boarding_seat(long actor_index, short seat_index, long object_index);

#endif
