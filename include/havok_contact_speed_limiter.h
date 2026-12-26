/* On a recorded impact, a swept body slows to its speed limit minus its margin and loses its bounce. */

#ifndef HAVOK_CONTACT_SPEED_LIMITER_H
#define HAVOK_CONTACT_SPEED_LIMITER_H

class hkWorld;

/* Registers a contact listener that detaches when the world is destroyed. */
void __cdecl havok_contact_speed_limiter_create(hkWorld *world);

#endif
