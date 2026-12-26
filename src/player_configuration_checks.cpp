// @flags /O2 /Gr
/* Range checks for the appearance and the model of a player, the text form of a player's identity and the
   reset of a player's profile record. */

#include "base_definitions.h"
#include <stdio.h>
#include <string.h>
#include "player_configuration_checks.h"
#include "player_team_colors.h"

enum
{
	k_player_identity_bytes = 12,
	k_identity_hex_stride = 3, // Two digits and a separator.
	k_identity_text_capacity = 0x28
};

/* player_identity_to_string writes 35 visible characters. The last format call writes two null
   bytes, one for the final separator and one for the string terminator. */
char g_player_identity_text[k_identity_text_capacity];

// Tells whether the colors, the model and the emblem of an appearance are all in range. A color or a model
// of -1 passes.
// @retail 0x153750
bool player_appearance_is_valid(s_player_appearance *appearance)
{
	bool valid = true;
	long i = 0;

	do
	{
		if (valid && appearance->colors[i] >= NONE && appearance->colors[i] < k_player_palette_count)
		{
			valid = true;
		}
		else
		{
			valid = false;
		}
		i++;
	} while (i < k_appearance_color_count);
	if (valid && appearance->model >= NONE && appearance->model < k_player_model_count &&
		appearance->emblem_foreground < k_player_emblem_foreground_count &&
		appearance->emblem_background < k_player_emblem_background_count && !(appearance->emblem_flags & k_invalid_emblem_flags))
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
	long remaining = k_player_identity_bytes;
	do
	{
		sprintf(&g_player_identity_text[i * (long)k_identity_hex_stride], "%02x%c", address[i],
			(char)(i == k_player_identity_bytes - 1 ? 0 : ':'));
		i++;
	} while (--remaining);
	return g_player_identity_text;
}

// Keep the two boolean stores used by reset. The session reads these bytes as team and handicap.
struct s_profile_record
{
	word name[0x20];
	dword appearance[sizeof(s_player_appearance) / sizeof(dword)];
	byte clan_data[0x20];
	dword group_identity[k_player_identity_bytes / sizeof(dword)];
	bool team_index;
	bool handicap;
	char lobby_level;
	char highest_level;
	byte unknown80[4];
	long rated_playlist_index;
	short adjusted_level;
	short matchmaking_level;
	long matchmaking_rating;
};

CHECK_OFFSET(s_profile_record, appearance, 0x40);
CHECK_OFFSET(s_profile_record, group_identity, 0x70);
CHECK_OFFSET(s_profile_record, handicap, 0x7d);
CHECK_SIZE(s_profile_record, 0x90);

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
	record->handicap = false;
}

// Tells whether a player model is -1 or one of the four models.
// @retail 0x153850
bool player_model_is_valid(byte *model)
{
	char signed_model_code = (char)*model;

	return signed_model_code >= NONE && signed_model_code < k_player_model_count;
}
