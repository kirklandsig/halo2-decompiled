/* The window manager places newly loaded screens in windows, draws the windows, sends them input and keeps
   what the menus work on, such as the selected player and the edited profile. */

#ifndef WINDOW_MANAGER_H
#define WINDOW_MANAGER_H

#include "base_definitions.h"

class c_window_channel;
struct s_target_player_selection;
class c_ui_screen;
struct s_target_clan_words;
struct s_target_clan_member_words;
struct s_menu_user_words;
struct s_campaign_path_entry;
struct s_controller_event;
struct s_short_rectangle_edges;
class c_render_window;

/* Returns the ID of the screen with focus in the shared menu window, or -1. */
long __fastcall window_manager_focused_screen_id();

/* Returns the screen tag index or -1, recording the last screen ID that had no definition. */
long __fastcall ui_definition_get_screen_tag(long screen_id);

/* Returns the window for a channel and index, or null for a controller's index on a channel that has only
   the shared window. Any other channel gives the default window, which shows the main menu's
   background. */
c_window_channel *__fastcall window_manager_get_channel_window(long channel, long index);

/* Tells whether any window has a screen or one coming. */
bool __fastcall window_manager_has_any_screen();

/* When the online menu has a current or pending screen, starts closing it and the submenus. */
void __fastcall window_manager_online_menu_close();

/* Shows the dialog for a logon status (online_task_get_logon_status), unless it shows already, and leaves
   the sessions. */
void __fastcall dialog_show_online_logon_error(long error, bool keep);

/* Copies the selected online player record to the caller if a destination is supplied. */
void __fastcall window_manager_get_target_player(s_target_player_selection *selection);

/* Returns the window's focus, which can be null. The channels with only a shared window require its index. */
c_ui_screen *__fastcall window_manager_get_focused_widget(long channel, long index);

/* Goes back in a menu, a submenu or the keyboard: a menu returns to the previous screen of its history, the
   others close their screen. */
void __fastcall window_manager_go_back(long channel, long index);

/* Goes back in a menu to the screen with the requested ID, if the window's history holds it; only then the
   result is true. In a submenu and in the keyboard it closes the current screen. */
bool __fastcall window_manager_return_to_screen(long channel, long index, long screen_id);

/* Tells whether the current interface has a definition for a screen ID. */
bool __fastcall ui_definition_has_screen(long screen_id);

/* Lists a screen for window_manager_update to remove. A screen that finds no free entry is not listed. */
void __fastcall window_manager_queue_screen_removal(c_ui_screen *screen);

/* Tells whether a window's current screen has this ID. */
long __fastcall window_manager_is_current_screen(long channel, long index, long screen_id);

/* Starts closing the current screen only if it has the requested ID. */
void __fastcall window_manager_close_screen(long channel, long index, long screen_id);

/* Returns the gamertag from a user, friend or typed name selection, or an empty string. */
const char *__fastcall window_manager_get_target_gamertag(s_target_player_selection *selection);

/* Copies the cached clan and membership details for the selected player. */
void __fastcall window_manager_get_target_clan(s_target_clan_words *clan, s_target_clan_member_words *membership);

/* Stores or clears the player record of the user controlling the online menu. */
void __fastcall window_manager_set_menu_user(s_menu_user_words *user);

/* Saves the edited variant, then clears its index and working copy. Bit 21 of a file index marks a
   built-in file, which is never written. */
void __fastcall game_variant_commit_changes();

/* Clears the variant index and edited settings without saving them. */
void __fastcall game_variant_edit_cancel();

/* Shows the controllers in the mask why a game variant could not be saved. Error 2 is too few free blocks.
   The first choice opens the dashboard's memory page. */
void __fastcall dialog_show_variant_storage_error(long error, word controller_flags);

/* Stops editing the profile without saving it. */
void __fastcall profile_edit_cancel();

long __fastcall saved_film_size_in_blocks();

/* Returns the blocks that a player profile, a game variant and a saved film take together, and one more. */
long __fastcall minimal_storage_size_in_blocks();

/* Deletes the edited game variant's file, or only plays a sound for a built-in one, and stops editing it. */
void __fastcall game_variant_remove_custom();

/* Clears the profile index after deleting a custom profile or playing a sound for a built-in one. */
void __fastcall profile_edit_delete();

/* Stores the index of the chosen matchmaking hopper and updates the playlist preference unless it is -1. */
void __fastcall window_manager_set_hopper_index(long hopper_index);

/* Clamps the selected campaign difficulty to the range from zero to three and stores it. */
void __fastcall window_manager_set_campaign_difficulty(long difficulty);

/* Returns the selected campaign map entry by campaign and map ID, or null if none is found. */
s_campaign_path_entry *__fastcall window_manager_get_campaign_map();

/* Returns the selected campaign map name, or null if the map or its name is missing. */
char *__fastcall window_manager_campaign_map_name();

/* Ends the edit and clears the working copy even if no profile is saved. */
void __fastcall profile_edit_end();

/* Leaves both sessions and ends the online logon. The online task screens in the dialogs' channel forget the
   tasks they wait for. */
void __fastcall window_manager_sign_out();

/* Opens the screen that waits for an online task, for one controller, or for all if the index names none.
   finished and cancelled are the screen's callbacks (online_task_screen_callback). */
void __fastcall online_task_screen_open(
	long controller_index, long task_index, long finished, long cancelled, long callback_argument);

/* What becomes of the clan details of the player selected before. */
enum e_target_player_clan
{
	_target_player_clan_look_up = 0,
	_target_player_clan_forget,
	_target_player_clan_keep
};

/* Selects the player that the online screens act on, or nobody without a request. A lookup of the player's clan
   needs a player with a valid ID who is not a guest, and a signed-in controller. */
void __stdcall window_manager_set_target_player(s_target_player_selection *request, long clan);

void window_manager_dispose(void);

/* Clears the windows and stops all editing when a map ends. */
void window_manager_dispose_old_map(void);

/* Shows the controllers in the mask why a player profile could not be saved. Error 2 is too few free
   blocks. The first choice opens the dashboard's memory page. Other errors than these three show
   nothing. */
void __fastcall dialog_show_profile_storage_error(long error, short controller_flags);

/* Gives the edited profile the first free save name and opens the keyboard on it. Without a free name it
   shows the storage error, for which the original passes the controller's index as the controller mask. */
bool __fastcall profile_edit_prompt_new_name(long controller, long type);

/* Opens the postgame statistics for the signed in controllers. */
void __fastcall window_manager_open_postgame_statistics(void);

/* Removes the previous screen, the one that is on its way out, from every window. */
void __fastcall window_manager_release_previous_screens(void);

/* Gives a widget the focus of a window. */
void __fastcall window_manager_set_focused_widget(long channel, long index, c_ui_screen *screen);

/* Tells whether the focused widget of the first window that is ready for input takes this user's input.
   The user's own windows are asked first, then the shared ones, each in the order of the channels. */
bool __stdcall window_manager_can_accept_input(long user_index);

/* Makes the same search for a focused widget that names this controller, and not simply all of them. */
bool __stdcall window_manager_is_controller_required(long controller);

/* Like window_manager_can_accept_input, but the first window that has a screen or one coming counts, even
   while the screen opens or closes. */
bool __stdcall window_manager_is_input_captured(long user_index);

/* Tells whether the menus take the input of a session user. controller_id is the session user's index. */
bool __fastcall session_user_has_ui_focus(long controller_id);

/* Sends input to the first shared window with a screen, then to the controller's own one, until a screen
   handles it. What is left, or all input while a movie plays, goes to the handler of the game mode. */
void __fastcall window_manager_dispatch_controller_event(s_controller_event *event);

/* Why the menus open. It decides which screen comes first. */
enum e_menu_open_reason
{
	_menu_open_reason_none = 0,
	_menu_open_reason_back_to_main_menu,	/* a lone player gets the main menu even while on Xbox Live */
	_menu_open_reason_statistics,
	_menu_open_reason_campaign_lobby,
	_menu_open_reason_match_over = 6,
	_menu_open_reason_campaign_completed
};

/* Opens the first screen of the menus for an e_menu_open_reason. Reasons 2, 4, 5 and 6 show statistics, 3 tries to
   host a lobby, and 7 or higher signs everyone out. */
void __stdcall window_manager_open_initial_screen(long reason);

/* Clears the windows, assigns their controller indices and initializes the player slots and menu
   selections when the game starts. */
void window_manager_initialize();

void __fastcall window_fill_rectangle(s_short_rectangle_edges const *window, dword color);
void __stdcall saved_game_delete_and_reindex(long index);

/* Advances the UI clock in milliseconds from elapsed seconds and removes queued screens before updating
   the windows. */
void __stdcall window_manager_update(real elapsed);

/* Draws the windows of a controller, or with k_window_channel_shared_window (screen_widgets.h) the shared ones, from the
   menus up to the priority dialog. */
void __fastcall window_manager_render(long index, long fallback_index, c_render_window *window);

/* Sets the shell mode from the scenario's type and prepares the windows for a new map. In the main menu it
   also resets the built-in saved files and adds the game variant presets. It then tries any pending
   join. */
void window_manager_initialize_for_map();

#endif
