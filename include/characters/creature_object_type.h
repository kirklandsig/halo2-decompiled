/* The creature object type: small creatures that a swarm or a flock can control. These calls direct a creature,
   push it, find its head and tell whether a requested animation is active.
   object_get_facing_vector serves every kind of object. */

#ifndef CREATURE_OBJECT_TYPE_H
#define CREATURE_OBJECT_TYPE_H

#include "base_definitions.h"

struct s_creature_control_request;
union vector3f;
union point3f;
struct s_creature_type_definition_view;

extern s_creature_type_definition_view g_object_type_creature;

/* Returns 1 while an explicit animation request is active, otherwise 0.
   The request can outlast its animation. */
byte __fastcall creature_is_playing_request(long object_index);

/* Marks the creature as pushed. Walking physics treats the push as an external force
   until creature_update clears the flag. */
void __fastcall creature_mark_pushed(long object_index);

/* Enables or disables control requests. Always disables them on a dead creature. */
void __fastcall creature_set_controlled(long object_index, bool enabled);

/* Clears the request and selects idle in the default mode, upright and facing along the forward axis. */
void __fastcall creature_control_set_defaults(s_creature_control_request *request);

/* Adds the impulse to the root object's linear velocity and gives the result to the creature.
   Dead, flying and surface-following creatures can also spin about a horizontal axis
   perpendicular to the impulse. */
void __fastcall creature_apply_impulse(long object_index, vector3f const *impulse);

/* Gets the head marker position. Uses the parent's markers if the creature's definition requests them.
   If the search finds no head marker, returns the creature's bounds center in point. */
void __fastcall creature_get_head_position(long object_index, point3f *point);

/* Writes the world facing of any object to forward if supplied, applying the parent node's rotation if attached. */
void __fastcall object_get_facing_vector(long object_index, vector3f *forward);

#endif
