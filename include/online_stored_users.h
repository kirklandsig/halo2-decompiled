/* The accounts stored on the console and its memory units (online_logon.cpp). They have a header of their own because
   only few files need the online service's record of an account. */

#ifndef ONLINE_STORED_USERS_H
#define ONLINE_STORED_USERS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

enum { k_maximum_stored_users = 16 };

/* Fills users, which has room for k_maximum_stored_users accounts, and returns how many there are. */
DWORD __fastcall online_get_users(XONLINE_USER *users);

/* True if the account asks for its passcode before it signs in. */
bool __fastcall online_user_requires_passcode(XONLINE_USER const *user);

#endif
