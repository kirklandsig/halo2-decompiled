/* Puts the bodies, joints and query volumes of an object's physics component into the physics world. */

#ifndef PHYSLIB_COMPONENT_INSERTION_H
#define PHYSLIB_COMPONENT_INSERTION_H

#include "base_definitions.h"

struct s_physlib_component;

/* All object bodies share this c_physlib_component_listener (physlib_component_listener.h).
   Its contact listener starts four bytes after its wake and sleep listener. */
extern byte *g_physlib_component_listener;

/* Adds the component's query volumes, bodies and joints to the physics world. Insertion can evict
   other objects. All bodies report when they wake up or fall asleep. If the component tracks contacts,
   the bodies that are neither fixed nor keyframed report their contacts too.
   _object_physics_at_rest_bit (bit 8 of rigid_body_flags) asks for the bodies to start asleep.
   The object's velocities are copied to the nonfixed bodies afterward. That wakes a sleeping body
   but leaves a queued sleep request in place. Bodies with locked rotation skip the angular velocity. */
void __fastcall physlib_component_add_to_world(s_physlib_component *component);

#endif
