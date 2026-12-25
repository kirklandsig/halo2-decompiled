/* Tells whether a biped stands steadily on another object, such as a moving platform. */

#ifndef BIPED_PLATFORM_CONTACT_H
#define BIPED_PLATFORM_CONTACT_H

// A settled support remains valid during a ride or while contact still matches.
bool __fastcall biped_has_stable_support(long unit_index);

#endif
