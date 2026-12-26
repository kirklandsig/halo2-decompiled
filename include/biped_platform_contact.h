/* Tells whether a biped stands steadily on another object, such as a moving platform. */

#ifndef BIPED_PLATFORM_CONTACT_H
#define BIPED_PLATFORM_CONTACT_H

/* Bits of rigid_body_flags in s_object_common_datum: whether a moving platform carried the object last tick,
   and whether one carries it in this tick. object_memory_and_update.cpp moves the second to the first after
   each tick. A player who teleports to a biped on a platform takes over both. */
enum
{
	_was_carried_by_platform_bit = 1,
	_carried_by_platform_bit = 2,
	k_was_carried_by_platform = 1 << _was_carried_by_platform_bit,
	k_carried_by_platform = 1 << _carried_by_platform_bit
};

/* Tells whether another object supports the biped steadily. It needs a settled carrier, the last support
   object that a repeated contact confirmed. That must still be its current support object, unless a
   platform carries the biped in this tick or did in the last. */
bool __fastcall biped_has_stable_support(long unit_index);

#endif
