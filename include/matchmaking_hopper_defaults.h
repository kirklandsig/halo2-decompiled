/* When the game builds a local matchmaking file, it fills seven slots with built-in hoppers. */

#ifndef MATCHMAKING_HOPPER_DEFAULTS_H
#define MATCHMAKING_HOPPER_DEFAULTS_H

struct s_built_variant;

/* matchmaking_hopper_file_initialize visits all 16 slots. Only indices 0 through 6 have defaults. The remaining
   slots stay empty and fail the hopper validity check. */
void __fastcall matchmaking_hopper_build_default(s_built_variant *variant, long index);

#endif
