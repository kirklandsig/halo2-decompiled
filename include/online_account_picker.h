/* The gamertag select screen and its list: a player picks the online account to sign in with, a guest of
   an account that is signed in already, to stay offline, or to make a new account. */

#ifndef ONLINE_ACCOUNT_PICKER_H
#define ONLINE_ACCOUNT_PICKER_H

class c_ui_screen;
struct s_screen_parameters;

/* Creates the gamertag select screen for the given controllers and puts it into its window. */
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters);

#endif
