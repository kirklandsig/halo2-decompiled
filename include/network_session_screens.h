/* Players find squads over System Link or enter matchmaking. The lobby shows the map, rules,
   player list and team choices while the leader sets up the game. */

#ifndef NETWORK_SESSION_SCREENS_H
#define NETWORK_SESSION_SCREENS_H

class c_session_lobby_screen;
class c_ui_widget;
class c_ui_screen;
struct s_screen_parameters;
struct s_game_variant;

/* The frames of the icon that tells about a player's voice. */
enum e_voice_icon_frame
{
	_voice_icon_speaking = 0,
	_voice_icon_silent,
	_voice_icon_cannot_speak
};

/* Queue the requested screen in its window and return the new screen. */
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters);
c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters);

/* Accept the dialog for any controller. */
bool __stdcall dialog_callback_accept(long controller);

/* The leader's editing flag stays set until the last screen in the shared submenu window closes. */
void __fastcall session_lobby_clear_leader_in_settings(void);

/* Require a map and variant data. Without a campaign ID, check only that the game type is in the
   range 1 through 9. This also accepts the unused slots 5 and 6. */
bool __fastcall session_lobby_has_valid_game(void);

/* Custom games reuse the saved map and variant, falling back to the first map and default rules. This
   always returns true so the lobby can clear its invalid settings flag. */
bool __fastcall session_lobby_repair_custom_game(void);

/* The team selector always has at least one choice, even if the map or game type is missing. */
long __fastcall session_lobby_get_maximum_teams(void);

/* Return whether the lobby should pulse the text for this e_lobby_status. */
bool __fastcall session_state_text_is_pulsing(long status);

/* Return 1 for a custom game with teams enabled, otherwise 0. */
long __fastcall session_lobby_is_team_game(s_game_variant *variant);

/* While the lobby is open, only the leader sees Start and Settings. Restore focus for the local lobby
   leader when no local player is choosing a team and the game is not starting. */
void __fastcall session_lobby_screen_update_leader_buttons(c_session_lobby_screen *screen);

void __fastcall player_list_item_hide_voice_icon(c_ui_widget *item);

/* The campaign lobby shows the selected difficulty and offers results if the last game has players. */
void __fastcall session_lobby_screen_update_campaign_info(c_ui_widget *screen);

/* Show the selected map preview. The matchmaking lobby shows the widget's own picture instead. */
void __fastcall session_lobby_screen_update_map_image(c_ui_widget *screen);

/* Show count party player indices in list order. local_list gives the player index for each of the four
   controllers so a pending team choice can override the assigned team. Hide unused rows and voice icons.
   A lobby_mode of NONE clears the list. */
void __fastcall session_lobby_screen_update_player_list(
	c_session_lobby_screen *screen, long lobby_mode, s_game_variant *variant, long *players,
	long *local_list, long count);

/* The lobby shows the variant's game type icon and up to five settings. */
void __fastcall session_lobby_screen_update_variant_info(
	c_session_lobby_screen *screen, s_game_variant *variant);

#endif
