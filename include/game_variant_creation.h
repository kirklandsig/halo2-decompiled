/* Creating a saved game variant for the menus, with the defaults of its game type. */

#ifndef GAME_VARIANT_CREATION_H
#define GAME_VARIANT_CREATION_H

#include "base_definitions.h"

/* Creates a file on the hard disk for a variant with this name and the defaults of its game type, and
   returns the index of the file. */
long __fastcall game_variant_create_saved_file(long saved_type, long controller_index, byte *variant_name);

#endif
