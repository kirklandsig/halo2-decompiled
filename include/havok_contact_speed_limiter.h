/* The contact listener slows each swept body that records an impact to its speed limit minus
   its margin and clears restitution for the contact. The world's collision filter must allow
   the pair. */

#ifndef HAVOK_CONTACT_SPEED_LIMITER_H
#define HAVOK_CONTACT_SPEED_LIMITER_H

class hkWorld;

/* Registers a contact listener that detaches when the world is destroyed. */
void __cdecl havok_contact_speed_limiter_create(hkWorld *world);

#endif
