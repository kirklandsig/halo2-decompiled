/* The screens of the campaign, Xbox Live, settings and pause menus. Each function creates one and puts it into the
   window that the parameters name. */

#ifndef MENU_SCREENS_H
#define MENU_SCREENS_H

class c_ui_screen;
struct s_screen_parameters;

/* The dialog describes the highlighted campaign option. It offers to resume a saved game when the active
   profile has one. */
c_ui_screen *__stdcall campaign_options_dialog_load(s_screen_parameters *parameters);

c_ui_screen *__stdcall settings_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_menu_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall clan_options_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall friends_options_screen_load(s_screen_parameters *parameters);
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

/* The new profile flag makes the editor assign the profile to a controller on exit. */
c_ui_screen *__stdcall profile_edit_screen_load_new(s_screen_parameters *parameters);

c_ui_screen *__stdcall profile_edit_screen_load_existing(s_screen_parameters *parameters);

/* The postgame report creates its own tabs. They cannot reopen as separate screens. */
c_ui_screen *__stdcall screen_load_none(s_screen_parameters *request);

c_ui_screen *__stdcall session_lobby_screen_load(s_screen_parameters *parameters);

/* The screen's load procedures: one for each type, and for types 1 and 2 another one for a typed name. */
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request(s_screen_parameters *parameters);

c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_friend_request_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_clan_invite_to_gamertag(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_game_invite(s_screen_parameters *parameters);
c_ui_screen *__stdcall xbox_live_message_send_screen_load_message(s_screen_parameters *parameters);

#endif
