/* Tells whether a weapon is a multiplayer objective, such as a flag, from its definition. */

#ifndef WEAPON_OBJECTIVE_TYPE_H
#define WEAPON_OBJECTIVE_TYPE_H

/* Type 0 is a plain weapon, 1 is a flag or Assault bomb, and 2 is a ball. */
short __fastcall weapon_get_special_kind(long object_index);

#endif
