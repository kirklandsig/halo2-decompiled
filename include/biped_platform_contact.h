/* Tells whether a biped stands steadily on another object, such as a moving platform. */

#ifndef BIPED_PLATFORM_CONTACT_H
#define BIPED_PLATFORM_CONTACT_H

/* A matching contact copies the support index at +0x3e4 to +0x3e8 (called weapon_index here). */
bool __fastcall biped_has_stable_support(long unit_index);

#endif
