/* Puts the bodies, joints and query volumes of an object's physics component into the physics world. */

#ifndef HAVOK_COMPONENT_INSERTION_H
#define HAVOK_COMPONENT_INSERTION_H

#include "base_definitions.h"

struct s_havok_component;

/* Registers each body for wake and sleep events. */
void __fastcall havok_component_add_to_world(s_havok_component *component);

extern byte *g_havok_component_listener;

#endif
