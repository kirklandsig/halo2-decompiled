/* Scripts test a unit's gaze and search its inventory for a weapon. */

#ifndef UNIT_SCRIPT_QUERIES_H
#define UNIT_SCRIPT_QUERIES_H

#include "base_definitions.h"

union point3f;

/* Tests whether the line from the head to the point falls strictly inside angle radians of the look
   direction. Ignores obstructions and returns false for unit_index NONE. */
bool __fastcall unit_is_facing_point(long unit_index, point3f const *point, real angle);

/* Requires a valid unit index. Searches all four inventory slots, including stowed weapons. */
bool __fastcall unit_has_weapon_definition(long unit_index, long definition_index);

#endif
