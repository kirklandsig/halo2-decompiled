/* Takes the bodies, joints and query volumes of an object's physics component out of the physics world. */

#ifndef HAVOK_COMPONENT_REMOVAL_H
#define HAVOK_COMPONENT_REMOVAL_H

struct s_havok_component;

/* Detaches listeners and removes the component from the world. Objects in its phantoms wake up. If the
   component tracks contacts (flag 1), it also discards its contacts and impacts. */
void __fastcall havok_component_remove_from_world(s_havok_component *component);

#endif
