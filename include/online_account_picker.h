/* On the gamertag select screen a player can choose a stored account, join a signed-in account as
   a guest or create an account. Play Offline appears only when no controller has an online user. */

#ifndef ONLINE_ACCOUNT_PICKER_H
#define ONLINE_ACCOUNT_PICKER_H

class c_ui_screen;
struct s_screen_parameters;

/* Creates the gamertag select screen for the given controllers, queues it in its window and returns it.
   If no window fits the parameters, the screen is freed at once and the returned address is no longer valid. */
c_ui_screen *__stdcall online_open_account_picker(s_screen_parameters *parameters);

#endif
