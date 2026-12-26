/* Puts the bodies, joints and query volumes of an object's physics component into the physics world. */

#ifndef HAVOK_COMPONENT_INSERTION_H
#define HAVOK_COMPONENT_INSERTION_H

#include "base_definitions.h"

struct s_havok_component;

/* All object bodies share this listener. Its contact listener starts four bytes after its wake and sleep listener. */
extern byte *g_havok_component_listener;

/* Adds the component's query volumes, bodies and joints to the physics world. All bodies report when they
   wake up or fall asleep. If the component tracks contacts, the bodies that are neither fixed nor keyframed
   report their contacts too.
   Bit 8 of the object's rigid body flags asks for the bodies to start asleep. The object's velocities are
   copied to the nonfixed bodies afterward. That wakes a sleeping body but leaves a queued sleep request in
   place. Bodies with locked rotation skip the angular velocity. */
void __fastcall havok_component_add_to_world(s_havok_component *component);

#endif
