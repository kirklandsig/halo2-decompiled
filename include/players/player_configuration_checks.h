/* Checking a player's appearance, printing the player's identity and resetting session properties. */

#ifndef PLAYER_CONFIGURATION_CHECKS_H
#define PLAYER_CONFIGURATION_CHECKS_H

#include "base_definitions.h"

struct s_player_appearance;
struct s_player_properties;

/* Accepts colors 0 to 17 and models 0 to 3, or NONE for either. The emblem needs a foreground
   below 64, a background below 32 and only the low four flag bits. */
bool __fastcall player_appearance_is_valid(s_player_appearance *appearance);

/* Returns a player's identity, the 12 bytes of an XUID (online account ID and flags), as lowercase hex pairs
   separated by colons. The next call reuses the buffer. */
char *__stdcall player_identity_to_string(byte const *identity);

/* Clears the record, then sets the displayed, highest and adjusted levels and the index, level and rating of the
   matchmaking playlist (hopper) to NONE. The access level and team stay zero. */
void __fastcall player_configuration_reset(s_player_properties *record);

/* Accepts the byte for NONE or a model from 0 through 3. */
bool __fastcall player_model_is_valid(byte *model);

#endif
