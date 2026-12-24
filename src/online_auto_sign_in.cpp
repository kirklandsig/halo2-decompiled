#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>

// @flags /O1 /Oi /Gr

extern bool g_online_auto_signin_attempted;
bool online_can_sign_in_automatically();
DWORD online_get_users(XONLINE_USER *users);

// Uses the automatic sign-in attempt to find and copy the saved user with the supplied gamertag.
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
			XONLINE_USER users[16];
			long count = (word)online_get_users(users);
			for (long i = 0; i < count; ++i)
			{
				XONLINE_USER *entry = &users[i];
				char const *entry_name = "";
				if (entry)
					entry_name = (char const *)entry + 0xc;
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
