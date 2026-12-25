// @flags /O2 /Gr
/* Range checks for the appearance and the model of a player, the text form of a player's identity and the
   reset of a player's profile record. */

#include "base_definitions.h"
#include <stdio.h>
#include <string.h>
#include "player_configuration_checks.h"

struct s_player_appearance
{
	char colors[4];
	char model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};

/* player_identity_to_string writes 35 visible characters. The last format call writes two null
   bytes, one for the final separator and one for the string terminator. */
char g_player_identity_text[0x28];

// Tells whether the colors, the model and the emblem of an appearance are all in range. A color or a model
// of -1 passes.
// @retail 0x153750
bool player_appearance_is_valid(s_player_appearance *appearance)
{
	bool valid = true;
	long i = 0;

	do
	{
		if (valid && appearance->colors[i] >= -1 && appearance->colors[i] < 18)
		{
			valid = true;
		}
		else
		{
			valid = false;
		}
		i++;
	}
	while (i < 4);
	if (valid && appearance->model >= -1 && appearance->model < 4 &&
		appearance->emblem_foreground < 0x40 && appearance->emblem_background < 0x20 && !(appearance->emblem_flags & 0xf0))
	{
		return true;
	}
	return false;
}

// Writes the 12 bytes of an identity as hex pairs with colons between them. All calls share one buffer.
// @retail 0x1537a0
char *__stdcall player_identity_to_string(byte const *address)
{
	long i = 0;
	long remaining = 12;
	do
	{
		sprintf(&g_player_identity_text[i * 3], "%02x%c", address[i], (char)(i == 11 ? 0 : ':'));
		i++;
	}
	while (--remaining);
	return g_player_identity_text;
}

/* Each profile record occupies 0x90 bytes. */
struct s_profile_record
{
	byte unknown00[0x40];
	dword appearance[4];
	byte unknown50[0x70 - 0x50];
	dword group_identity[3];
	bool team_index;
	bool strength_penalty;
	char lobby_level;
	char highest_level;
	byte unknown80[4];
	long rated_playlist_index;
	short adjusted_level;
	short matchmaking_level;
	long matchmaking_rating;
};

// Clears a profile record. The levels, the rating and the rated playlist become -1, for none.
// The repeated clears match the original's code.
// @retail 0x1537f0
void player_configuration_reset(s_profile_record *record)
{
	memset(record, 0, sizeof(*record));
	memset(record->appearance, 0, sizeof(record->appearance));
	memset(record->group_identity, 0, sizeof(record->group_identity));
	record->team_index = false;
	record->lobby_level = NONE;
	record->highest_level = NONE;
	record->rated_playlist_index = NONE;
	record->matchmaking_rating = NONE;
	record->adjusted_level = NONE;
	record->matchmaking_level = NONE;
	record->strength_penalty = false;
}

// Tells whether a player model is -1 or one of the four models.
// @retail 0x153850
bool player_model_is_valid(byte *model)
{
	char signed_model_code = (char)*model;

	return signed_model_code >= -1 && signed_model_code < 4;
}
