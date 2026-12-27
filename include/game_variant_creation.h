/* Creating a saved game variant for the menus, with the defaults of its game type. */

#ifndef GAME_VARIANT_CREATION_H
#define GAME_VARIANT_CREATION_H

#include "base_definitions.h"

/* Saves the built-in defaults for a playable variant file type (e_saved_game_type) and returns
   the disk file index or NONE on failure. If the save fails, it requests removal of the reserved file.
   variant_name points to a wide string. The variant keeps at most k_variant_name_limit characters.
   The controller index is unused. */
long __fastcall game_variant_create_saved_file(long saved_type, long controller_index, byte *variant_name);

#endif
