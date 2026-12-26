/* The accounts stored on the console and its memory units (online_logon.cpp). They have a header of their own because
   only few files need the online service's record of an account. */

#ifndef ONLINE_STORED_USERS_H
#define ONLINE_STORED_USERS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* Accounts stored on the console and its memory units. */
enum { k_maximum_stored_users = 16 };

/* Fills up to k_maximum_stored_users entries from the console and memory units. Returns the count, zero on error. */
DWORD __fastcall online_get_users(XONLINE_USER *users);

/* Guests never need a passcode, even when the account requires one. */
bool __fastcall online_user_requires_passcode(XONLINE_USER const *user);

#endif
