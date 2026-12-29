/* The accounts stored on the console and its memory units (online_logon.cpp). They have a header of their own because
   only few files need the online service's record of an account. */

#ifndef ONLINE_STORED_USERS_H
#define ONLINE_STORED_USERS_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>

/* Accounts stored on the console and its memory units. */
enum { k_maximum_stored_users = 16 };

/* Reads the accounts stored on the console and its memory units. users must have room for
   k_maximum_stored_users entries. Returns the count, zero on error. */
DWORD __fastcall online_get_users(XONLINE_USER *users);

/* Returns true if the account requires a passcode and the user is not a guest.
   Guests never need a passcode. */
bool __fastcall online_user_requires_passcode(XONLINE_USER const *user);

#endif
