/* Two questions about units, asked by scripts and by the game's own rules: whether a unit looks toward a
   point, and whether it carries a weapon of a given kind. */

#ifndef UNIT_SCRIPT_QUERIES_H
#define UNIT_SCRIPT_QUERIES_H

#include "base_definitions.h"

union point3f;

bool __fastcall unit_is_facing_point(long unit_index, point3f const *point, real angle);
bool __fastcall unit_has_weapon_definition(long unit_index, long definition_index);

#endif
