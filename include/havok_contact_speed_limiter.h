/* The world's collision filter must allow the pair. On a recorded impact, the listener slows each
   qualifying swept body to its speed limit minus its margin and clears restitution for the contact. */

#ifndef HAVOK_CONTACT_SPEED_LIMITER_H
#define HAVOK_CONTACT_SPEED_LIMITER_H

class hkWorld;

/* Registers a contact listener that detaches when the world is destroyed. */
void __cdecl havok_contact_speed_limiter_create(hkWorld *world);

#endif
