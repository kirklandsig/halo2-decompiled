/* Slows fast bodies when they hit something. A swept shape extends a body's shape along its motion
   over one time step. When a contact with a swept shape records an impact, the contact listener slows
   the body to the shape's speed_threshold less its speed_reduction. It also clears the contact's restitution,
   the amount of bounce. The world's pair filter, which selects pairs for a contact time search, must allow
   the pair. */

#ifndef PHYSLIB_CONTACT_SPEED_LIMITER_H
#define PHYSLIB_CONTACT_SPEED_LIMITER_H

class c_physlib_game_world;

/* Registers a contact listener that detaches when the world is destroyed. */
void __cdecl physlib_contact_speed_limiter_create(c_physlib_game_world *world);

#endif
