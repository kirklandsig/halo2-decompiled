/* Variant presets use engine indices 0 through 6. */

#ifndef SAVED_GAME_VARIANT_TYPES_H
#define SAVED_GAME_VARIANT_TYPES_H

long __fastcall game_variant_get_file_type(long index);
long __fastcall saved_game_get_variant_index(long type);

#endif
