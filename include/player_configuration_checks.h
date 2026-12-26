/* Range checks for the appearance and the model of a player, the text form of a player's identity and the
   reset of a player's profile record. */

#ifndef PLAYER_CONFIGURATION_CHECKS_H
#define PLAYER_CONFIGURATION_CHECKS_H

#include "base_definitions.h"

struct s_player_appearance;
struct s_player_properties;

/* Tells whether the colors, the model and the emblem of an appearance are all in range. A color or a model
   of -1 passes. */
bool __fastcall player_appearance_is_valid(s_player_appearance *appearance);

/* Writes the 12 bytes of an identity as hex pairs with colons between them. All calls share one buffer. */
char *__stdcall player_identity_to_string(byte const *address);

void __fastcall player_configuration_reset(s_player_properties *record);

/* Tells whether a player model is -1 or one of the four models. */
bool __fastcall player_model_is_valid(byte *model);

#endif
