// @flags /O1 /Oi /Gr
/* Finds the online account of a player profile, so that it can sign in without the gamertag select screen. */

#include "base_definitions.h"
#include <stddef.h>
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "profile_selection_callbacks.h"
#include "online_logon.h"
#include "online_stored_users.h"

// Copies the last account whose gamertag matches exactly and returns whether a match was found.
// Once automatic sign-in is allowed, even an empty gamertag uses the only attempt until the game restarts.
// @retail 0x24ab0c
bool __stdcall online_find_automatic_signin_user(long controller, XONLINE_USER *user, char const *gamertag)
{
	// All controllers share the one attempt.
	// The address of the unused controller argument is taken to match the original's code.
	long const *controller_reference = &controller;
	bool found = false;
	if (online_can_sign_in_automatically())
	{
		g_online_auto_signin_attempted = true;
		if (*gamertag)
		{
			XONLINE_USER users[k_maximum_stored_users];
			long count = (word)online_get_users(users);
			for (long index = 0; index < count; ++index)
			{
				XONLINE_USER *entry = &users[index];
				char const *entry_name = "";
				// Keep the byte address into the local account array for the original compiler.
				if (entry)
					entry_name = (char const *)entry + offsetof(XONLINE_USER, szGamertag);
				if (strcmp(entry_name, gamertag) == 0)
				{
					*user = *entry;
					found = true;
				}
			}
		}
	}
	return found;
}
