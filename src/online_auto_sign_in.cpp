// @flags /O1 /Oi /Gr
/* Finds the online account of a player profile, so that it can sign in without the gamertag select screen. */

#include "base_definitions.h"
#include <stddef.h>
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "profile_selection_callbacks.h"

DWORD online_get_users(XONLINE_USER *users);

/* online_get_users fills at most this many. */
enum { k_maximum_stored_users = 16 };

// Copies the last account whose gamertag matches exactly and returns whether a match was found.
// Once automatic sign-in is allowed, even an empty name uses the only attempt until the game restarts.
// @retail 0x24ab0c
bool __stdcall online_find_automatic_signin_user(long controller, XONLINE_USER *user, char const *name)
{
	long const *local_controller = &controller;
	bool result = false;
	if (online_can_sign_in_automatically())
	{
		g_online_auto_signin_attempted = true;
		if (*name)
		{
			XONLINE_USER users[k_maximum_stored_users];
			long count = (word)online_get_users(users);
			for (long i = 0; i < count; ++i)
			{
				XONLINE_USER *entry = &users[i];
				char const *entry_name = "";
				if (entry)
					entry_name = (char const *)entry + offsetof(XONLINE_USER, szGamertag);
				if (strcmp(entry_name, name) == 0)
				{
					*user = *entry;
					result = true;
				}
			}
		}
	}
	return result;
}
