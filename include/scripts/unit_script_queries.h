/* Tests whether a unit looks toward a point and whether it carries a weapon of a given kind.
   Scripts ask both questions. The game's own rules also ask the second. */

#ifndef UNIT_SCRIPT_QUERIES_H
#define UNIT_SCRIPT_QUERIES_H

#include "base_definitions.h"

union point3f;

/* Tests whether the line from the head to the point falls strictly inside angle radians of the look
   direction. Ignores obstructions and returns false for unit_index NONE. */
bool __fastcall unit_is_facing_point(long unit_index, point3f const *point, real angle);

/* Return true if any of the four inventory slots holds a weapon of the given definition.
   Stowed weapons count. The unit index must be valid. */
bool __fastcall unit_has_weapon_definition(long unit_index, long definition_index);

#endif
