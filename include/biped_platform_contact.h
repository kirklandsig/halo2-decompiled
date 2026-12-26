/* Tells whether a biped stands steadily on another object, such as a moving platform. */

#ifndef BIPED_PLATFORM_CONTACT_H
#define BIPED_PLATFORM_CONTACT_H

/* When teleporting to another biped with platform velocity, copy both ticks of its contact history
   into the arriving biped's rigid body flags. */
enum
{
	_was_carried_by_platform_bit = 1,
	_carried_by_platform_bit = 2,
	k_was_carried_by_platform = 1 << _was_carried_by_platform_bit,
	k_carried_by_platform = 1 << _carried_by_platform_bit
};

/* Requires a settled carrier. It still counts if either of the last two samples records a ride
   or if the current carrier matches the settled one. */
bool __fastcall biped_has_stable_support(long unit_index);

#endif
