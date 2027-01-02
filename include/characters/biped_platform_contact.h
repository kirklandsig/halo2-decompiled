/* Tells whether a biped stands steadily on another object, such as a moving platform. */

#ifndef BIPED_PLATFORM_CONTACT_H
#define BIPED_PLATFORM_CONTACT_H

/* Bits of rigid_body_flags in s_object_common_datum: whether a moving platform carried the object last tick,
   and whether one carries it in this tick. object_memory_and_update.cpp moves the second to the first after
   each tick. Bipeds copy both when teleporting with platform velocity. */
enum
{
	_was_carried_by_platform_bit = 1,
	_carried_by_platform_bit = 2,
	k_was_carried_by_platform = 1 << _was_carried_by_platform_bit,
	k_carried_by_platform = 1 << _carried_by_platform_bit
};

/* Tells whether another object supports the biped steadily. It needs a carrier confirmed by contact.
   That carrier must still be current unless a platform carries the biped this tick or did last tick. */
bool __fastcall biped_has_stable_support(long unit_index);

#endif
