/* The creature object type: small creatures that a swarm or a flock controls. */

#ifndef CREATURE_OBJECT_TYPE_H
#define CREATURE_OBJECT_TYPE_H

#include "base_definitions.h"

struct s_creature_control_request;
union vector3f;
union point3f;
struct s_creature_type_definition_view;

/* An animation request can remain active after its animation ends. */
byte __fastcall creature_is_playing_request(long object_index);

/* Walking physics treats a push as an external force until creature_update clears the flag. */
void __fastcall creature_mark_pushed(long object_index);

/* A dead creature cannot be put under control. */
void __fastcall creature_set_controlled(long object_index, bool enabled);

/* Sets a control request to its defaults: the default mode and the idle animation, facing along x and
   upright. */
void __fastcall creature_control_set_defaults(s_creature_control_request *request);

/* Adds the impulse to the creature's velocity. */
void __fastcall creature_apply_impulse(long object_index, vector3f const *impulse);

/* Gets the position of the creature's head marker, or its center when it has none. */
void __fastcall creature_get_head_position(long object_index, point3f *point);

/* Returns the object's world facing, applying the parent node's rotation if attached. */
void __fastcall object_get_facing_vector(long object_index, vector3f *forward);

extern s_creature_type_definition_view g_object_type_creature;

#endif
