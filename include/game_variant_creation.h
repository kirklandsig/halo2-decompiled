/* Creating a saved game variant for the menus, with the defaults of its game type. */

#ifndef GAME_VARIANT_CREATION_H
#define GAME_VARIANT_CREATION_H

#include "base_definitions.h"

/* Saves the defaults for the saved file type under a wide-character name. The controller index is unused.
   Returns the disk file index or NONE. If writing fails, removes the new file. */
long __fastcall game_variant_create_saved_file(long saved_type, long controller_index, byte *variant_name);

#endif
