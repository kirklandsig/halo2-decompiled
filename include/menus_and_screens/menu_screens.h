/* The loaders of the campaign, multiplayer, settings and Xbox Live screens. Except for screen_load_none, each creates
   its screen, queues it and returns it. The parameters specify a channel (a screen layer in e_window_channel,
   such as menus, submenus or dialogs) and a window slot in that channel.
   The caller must choose a valid slot. Priority dialogs, the keyboard and the online menu require the shared slot.
   If the window manager rejects the request, it frees the screen. The loader still returns the invalid pointer.
   Most of the loaders are in menu_screens.cpp. session_lobby_screen_load is in session_lobby_screen.cpp. The loaders
   for sending a message are in xbox_live_message_send_screen.cpp. */

#ifndef MENU_SCREENS_H
#define MENU_SCREENS_H

class c_ui_screen;
struct s_screen_parameters;

/* Creates and queues the campaign options dialog for choices such as selecting a level or playing together.
   It describes the highlighted option and offers to resume a saved game when the active profile has one. */
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters);

/* Creates and queues the settings menu. Opening it saves any edited variant that is not built in
   and clears the matchmaking playlist (hopper) selected in the menus. */
c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters);

/* Each loader creates and queues its Xbox Live, clan or friends menu.
   It returns null if it cannot allocate the screen. */
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters);

/* Creates and queues the campaign pause menu. Opening it pauses the game clock and requests
   a sound pause unless the clock is already active and paused. */
c_ui_screen *__stdcall campaign_pause_screen_create(s_screen_parameters *parameters);

/* Creates and queues the controller settings screen shared by the campaign and multiplayer pause menus. */
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters);

/* Creates and queues the player settings screen for the controller that chose it in the multiplayer pause menu. */
c_ui_screen *__stdcall mp_player_settings_screen_load(s_screen_parameters *parameters);

/* Creates and queues the screen where the squad chooses who may join. */
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters);

/* Creates and queues the screen where a player chooses a handicap. Each step takes a quarter off the
   player's shield limit and the damage the player deals to others. */
c_ui_screen *__stdcall handicap_settings_screen_load(s_screen_parameters *parameters);

/* Creates and queues the team selection screen from the multiplayer pause menu. */
c_ui_screen *__stdcall mp_change_teams_screen_load(s_screen_parameters *parameters);

/* Creates and queues the game variant editor. It groups the selected variant's settings by category. */
c_ui_screen *__stdcall variant_editing_screen_load(s_screen_parameters *parameters);

/* Creates and queues the editor for a new player profile. B or Back assigns the profile to the controller
   that closes the editor. Window history reopens both kinds of editor through this loader. */
c_ui_screen *__stdcall profile_edit_screen_load_new(s_screen_parameters *parameters);

/* Creates and queues the editor for an existing profile. */
c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters);

/* Opens nothing and returns null. A screen that cannot reopen by itself returns this function from get_load_proc.
   The tabs of the postgame report and of the Y menu do so, because the screen around them creates them. */
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *request);

/* Creates and queues the lobby screen where a party gathers before a game. */
c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters);

/* Each loader creates and queues a screen for sending a message over Xbox Live.
   It returns null if it cannot allocate the screen.
   Friend requests and clan invitations each have two loaders. One uses the selected player.
   The other lets the sender type a gamertag. Game invitations and messages can go to the
   selected player or to a list of friends or clan members. */
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_game_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_message(s_screen_parameters *parameters);

#endif
