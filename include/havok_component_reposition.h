/* Moves the rigid bodies of a physics component to where its object is now. */

#ifndef HAVOK_COMPONENT_REPOSITION_H
#define HAVOK_COMPONENT_REPOSITION_H

struct s_havok_component;

/* Rebuilds components joined to the world. A single root body takes the object's pose minus any
   biped lunge height. Other bodies move together, keeping their poses relative to one another. */
void __stdcall havok_component_reposition_bodies(long component_index, s_havok_component *component);

#endif
