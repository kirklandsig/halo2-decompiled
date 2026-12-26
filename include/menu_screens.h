/* The window manager opens campaign, multiplayer, settings and Xbox Live screens. Each successful loader queues
   its screen in the requested window and returns it. */

#ifndef MENU_SCREENS_H
#define MENU_SCREENS_H

class c_ui_screen;
struct s_screen_parameters;

/* The dialog describes the highlighted campaign option. It offers to resume a saved game when the active
   profile has one. */
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters);

/* Opening Settings saves any edited variant that is not built in and clears the selected hopper. */
c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters);

/* The Xbox Live, clan and friends menus return null if the screen cannot be allocated. */
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters);

/* Unless already paused, opening the campaign pause menu pauses the game clock and requests a sound pause. */
c_ui_screen *__stdcall campaign_pause_screen_create(s_screen_parameters *parameters);

/* The campaign and multiplayer pause menus share the controller settings screen. */
c_ui_screen *__stdcall mp_controller_settings_screen_load(s_screen_parameters *parameters);

/* The multiplayer pause menu opens player settings for the controller that chose them. */
c_ui_screen *__stdcall mp_player_settings_screen_load(s_screen_parameters *parameters);

/* The squad's privacy setting determines who may join. */
c_ui_screen *__stdcall squad_privacy_screen_load(s_screen_parameters *parameters);

c_ui_screen *__stdcall handicap_settings_screen_load(s_screen_parameters *parameters);

/* Players can choose a different team from the pause menu during a multiplayer game. */
c_ui_screen *__stdcall mp_change_teams_screen_load(s_screen_parameters *parameters);

/* The variant editor groups the current game's settings by category. */
c_ui_screen *__stdcall variant_editing_screen_load(s_screen_parameters *parameters);

/* B or Back assigns a new profile to the controller that closes the editor. Window history reopens
   both kinds of editor through profile_edit_screen_load_new. */
c_ui_screen *__stdcall profile_edit_screen_load_new(s_screen_parameters *parameters);

c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters);

/* Returns null without opening a screen. The postgame report builds its own tabs and cannot reopen them
   separately. */
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *request);

c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters);

/* Friend requests and clan invitations can go to a selected player or a typed gamertag. Game invitations and
   messages can go to the selected player or to a list of friends or clan members. */
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_game_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_message(s_screen_parameters *parameters);

#endif
