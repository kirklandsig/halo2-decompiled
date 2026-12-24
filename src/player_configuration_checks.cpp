// @flags /O2 /Gr
/* PLAYER_CONFIGURATION_CHECKS.CPP: the player appearance checks, the address printer and
   the profile record reset */

#include "base_definitions.h"
#include <stdio.h>
#include <string.h>

/* the appearance fields a profile carries (colors, model, emblem) */
struct s_player_appearance
{
	char colors[4];
	char model;
	byte emblem_foreground;
	byte emblem_background;
	byte emblem_flags;
};

/* 12 bytes written as "xx:" groups by 0x1537a0, 37 bytes with the terminator. Retail's next
   object starts at 0x55ebb0. */
char g_player_identity_text[0x28];

// Tells whether the colors, the model and the emblem of an appearance are all in range.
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

// Writes the 12 bytes of an identity as hex pairs with colons, in a buffer shared by all calls.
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

/* a profile's record (0x90 bytes) */
struct s_profile_record
{
	byte unknown00[0x40];
	dword value40[4];
	byte unknown50[0x70 - 0x50];
	dword value70[3];
	bool flag7c;
	bool flag7d;
	char value7e;
	char value7f;
	byte unknown80[4];
	long value84;
	short value88;
	short value8a;
	long value8c;
};

// Clears the settings of a player and marks the choices not made yet with -1.
// @retail 0x1537f0
void player_configuration_reset(s_profile_record *record)
{
	memset(record, 0, sizeof(*record));
	memset(record->value40, 0, sizeof(record->value40));
	memset(record->value70, 0, sizeof(record->value70));
	record->flag7c = false;
	record->value7e = NONE;
	record->value7f = NONE;
	record->value84 = NONE;
	record->value8c = NONE;
	record->value88 = NONE;
	record->value8a = NONE;
	record->flag7d = false;
}

// Tells whether a player model is -1 or one of the four models.
// @retail 0x153850
bool player_model_is_valid(byte *model)
{
	char signed_model_code = (char)*model;

	return signed_model_code >= -1 && signed_model_code < 4;
}
