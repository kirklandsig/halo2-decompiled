/* The loaders of the campaign, multiplayer, settings and Xbox Live screens. Except for screen_load_none, each creates
   its screen, queues it in the window that the parameters name and returns it. The window must fit the channel (the
   screen layer in e_window_channel, such as menus, submenus or dialogs): if the window manager finds none, it frees
   the screen, and the pointer that the loader still returns leads nowhere. */

#ifndef MENU_SCREENS_H
#define MENU_SCREENS_H

class c_ui_screen;
struct s_screen_parameters;

/* The dialog of campaign options, such as choosing a level or playing together. It describes the highlighted option
   and offers to resume a saved game when the active profile has one. */
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters);

/* The settings menu. Opening it saves any edited variant that is not built in and clears the hopper, the matchmaking
   playlist, selected in the menus. */
c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters);

/* The Xbox Live, clan and friends menus. Their loaders return null if the screen cannot be allocated. */
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters);

/* The campaign's pause menu. Opening it pauses the game clock and requests a sound pause, unless already paused. */
c_ui_screen *__stdcall campaign_pause_screen_create(s_screen_parameters *parameters);

/* The controller settings, which the campaign and multiplayer pause menus share. */
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters);

/* The player settings for the controller that chose them in the multiplayer pause menu. */
c_ui_screen *__stdcall mp_player_settings_screen_load(s_screen_parameters *parameters);

/* The squad's privacy setting, which determines who may join. */
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters);

/* The choice of a player's handicap. */
c_ui_screen *__stdcall handicap_settings_screen_load(s_screen_parameters *parameters);

/* The choice of a different team, from the pause menu during a multiplayer game. */
c_ui_screen *__stdcall mp_change_teams_screen_load(s_screen_parameters *parameters);

/* The editor of a game variant, which groups the selected variant's settings by category. */
c_ui_screen *__stdcall variant_editing_screen_load(s_screen_parameters *parameters);

/* The editor for a new player profile. B or Back assigns the profile to the controller that closes the editor.
   Window history reopens both kinds of editor through this loader. */
c_ui_screen *__stdcall profile_edit_screen_load_new(s_screen_parameters *parameters);

/* The editor for an existing profile. */
c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters);

/* Returns null without opening a screen. The postgame report builds its own tabs and cannot reopen them
   separately. */
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *request);

/* The lobby, where a party gathers before a game. */
c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters);

/* The screens that send a message over Xbox Live, one loader for each kind of message. Friend requests and clan
   invitations can go to a selected player or a typed gamertag. Game invitations and messages can go to the selected
   player or to a list of friends or clan members. */
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_game_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_message(s_screen_parameters *parameters);

#endif
