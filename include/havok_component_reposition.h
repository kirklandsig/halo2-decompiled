/* Moves the rigid bodies of a physics component to where its object is now. */

#ifndef HAVOK_COMPONENT_REPOSITION_H
#define HAVOK_COMPONENT_REPOSITION_H

struct s_havok_component;

/* Rebuilds a component constrained to the world. */
void __stdcall havok_component_reposition_bodies(long component_index, s_havok_component *component);

#endif
