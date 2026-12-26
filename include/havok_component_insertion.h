/* Puts the bodies, joints and query volumes of an object's physics component into the physics world. */

#ifndef HAVOK_COMPONENT_INSERTION_H
#define HAVOK_COMPONENT_INSERTION_H

#include "base_definitions.h"

struct s_havok_component;

extern byte *g_havok_component_listener;

/* Registers all bodies for wake and sleep events. When tracking contacts, registers only bodies
   that are neither fixed nor keyframed for contact events. Bit 8 of the object's rigid body flags
   requests sleep on insertion. Copying object velocities wakes nonfixed bodies. */
void __fastcall havok_component_add_to_world(s_havok_component *component);

#endif
