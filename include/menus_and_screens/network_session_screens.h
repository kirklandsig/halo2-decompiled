/* Opens the squad browser and the matchmaking screen, checks the lobby's game and updates the parts of the
   lobby screen. The class of the lobby screen is in session_lobby_screen.h. A squad is a party of players.
   Players find squads over System Link or enter matchmaking. The lobby shows the map, rules,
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

/* Queue the requested screen and return it. Supply a valid channel and window slot.
   If the queue rejects the screen, it frees it and the returned pointer is invalid. */
c_ui_screen *__stdcall network_squad_browser_screen_load_system_link(s_screen_parameters *parameters);
c_ui_screen *__stdcall matchmaking_screen_load(s_screen_parameters *parameters);

/* Always return true to close the dialog, whichever controller made the choice. */
bool __stdcall dialog_callback_accept(long controller);

/* On the party leader's machine, try to clear the flag that tells the other players that the leader is editing
   the game settings. If another machine hosts the party, ask it to clear the flag.
   Do so only when the shared submenu window has no open or pending screen. */
void __fastcall session_lobby_clear_leader_in_settings(void);

/* Return true if the lobby has a map, variant data and either a campaign ID or a game type
   in the range 1 through 9. The range includes the unused slots 5 and 6. */
bool __fastcall session_lobby_has_valid_game(void);

/* Try to restore custom game settings and always return true so the lobby can clear its invalid settings flag.
   Custom games reuse the saved map and variant, falling back to the first map and default rules.
   Other modes keep their settings. */
bool __fastcall session_lobby_repair_custom_game(void);

/* Return the number of teams the map allows for the selected game type.
   Return at least one, even if the map or game type is missing. */
long __fastcall session_lobby_get_maximum_teams(void);

/* Return whether the lobby should pulse the text for this e_lobby_status. */
bool __fastcall session_lobby_status_is_pulsing(long status);

/* Return 1 for a custom game with teams enabled, otherwise 0. */
long __fastcall session_lobby_is_team_game(s_game_variant *variant);

/* Show Start and Settings to the leader and the waiting message to everyone else.
   Disable the local lobby leader's buttons while a local player chooses a team or the game counts down,
   starts or runs. Move focus off the buttons when they become disabled and restore the saved choice
   when they become enabled again. */
void __fastcall session_lobby_screen_update_leader_buttons(c_session_lobby_screen *screen);

void __fastcall player_list_item_hide_voice_icon(c_ui_widget *item);

/* Show the selected campaign difficulty icon. Show the last game's results label if the last game
   has players and hide it otherwise. */
void __fastcall session_lobby_screen_update_campaign_info(c_ui_widget *screen);

/* Show the selected map preview. The matchmaking lobby shows the widget's own picture instead. */
void __fastcall session_lobby_screen_update_map_image(c_ui_widget *screen);

/* Show the first count players in the order given by the party player indices in players.
   player_index_by_controller gives the player index for each of the four controllers so a pending
   team choice can override the assigned team. Hide unused rows and their voice icons.
   A lobby_mode of NONE clears the list. */
void __fastcall session_lobby_screen_update_player_list(
	c_session_lobby_screen *screen, long lobby_mode, s_game_variant *variant, long *players,
	long *player_index_by_controller, long count);

/* Show the variant's game type icon and up to five settings, and update the last game's results label.
   Even without a variant, show the label if the last game has players and hide it otherwise. */
void __fastcall session_lobby_screen_update_variant_info(
	c_session_lobby_screen *screen, s_game_variant *variant);

#endif
