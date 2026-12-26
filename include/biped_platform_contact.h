/* Tells whether a biped stands steadily on another object, such as a moving platform. */

#ifndef BIPED_PLATFORM_CONTACT_H
#define BIPED_PLATFORM_CONTACT_H

// The two contact samples in the object rigid body flags survive a teleport onto a platform.
enum
{
	_was_carried_by_platform_bit = 1,
	_carried_by_platform_bit = 2,
	k_was_carried_by_platform = 1 << _was_carried_by_platform_bit,
	k_carried_by_platform = 1 << _carried_by_platform_bit
};

// A settled support remains valid during a ride or while contact still matches.
bool __fastcall biped_has_stable_support(long unit_index);

#endif
