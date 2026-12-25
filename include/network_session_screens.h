/* The squad browser lets players host a game or join a squad. */

#ifndef NETWORK_SESSION_SCREENS_H
#define NETWORK_SESSION_SCREENS_H

class c_session_lobby_screen;
class c_ui_widget;
class c_ui_screen;
struct s_screen_parameters;
struct s_session_player_view;
struct s_session_flags_view;
struct s_game_variant;

/* Only the leader sees Start and Settings. They regain focus when the leader is also the host, no local
   player is choosing a team and the game is not starting. */
void __fastcall session_lobby_screen_update_leader_buttons(c_session_lobby_screen *screen);

void __fastcall player_list_item_hide_voice_icon(c_ui_widget *item);
c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters);
bool __stdcall dialog_callback_accept(long controller);
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters);

/* The leader's editing flag stays set until the last screen in channel 3, window 4 closes. */
void __fastcall session_lobby_clear_leader_in_settings(void);

/* The lobby needs both a map and variant data. If the map has no campaign ID, the variant must specify a
   game type from 1 through 9. */
bool __fastcall session_lobby_has_valid_game(void);

/* Custom games reuse the saved map and variant, falling back to the first map and default rules. This
   always returns true so the lobby can clear its invalid settings flag. */
bool __fastcall session_lobby_repair_custom_game(void);

/* The team selector always has at least one choice, even if the map or game type is missing. */
long __fastcall session_lobby_get_maximum_teams(void);

bool __fastcall session_state_text_is_pulsing(long value);

/* The low bit of the variant flags enables team selection in custom games. */
long __fastcall session_lobby_is_team_game(s_session_player_view *player);

/* The campaign lobby shows the selected difficulty and offers results if the last game has players. */
void __fastcall session_lobby_screen_update_campaign_info(c_ui_widget *screen);

/* Bitmap 2 shows the campaign or multiplayer map. Matchmaking clears it while the lobby waits. */
void __fastcall session_lobby_screen_update_map_image(c_ui_widget *screen);

/* A local player's pending team choice overrides the party's team and adds a team name to the row. The
   lobby hides all unused slots, including their voice icons. */
void __fastcall session_lobby_screen_update_player_list(
	c_session_lobby_screen *screen, long valid, s_session_flags_view *session, long *players,
	long *local_list, long count);

/* The lobby shows the variant's game type icon and up to five settings. */
void __fastcall session_lobby_screen_update_variant_info(
	c_session_lobby_screen *screen, s_game_variant *variant);

#endif
