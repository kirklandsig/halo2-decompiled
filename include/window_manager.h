/* The window manager opens and draws screens, routes controller input and keeps selections and edits
   between screens. A channel (e_window_channel in screen_widgets.h) and index identify a window.
   window_manager_update advances the menus each frame unless the main loop is suspended.
   The profile and variant functions handle storage space, saving and deletion. */

#ifndef WINDOW_MANAGER_H
#define WINDOW_MANAGER_H

#include "base_definitions.h"

/* Controller masks for a screen. Every bit is set in the first, which as a short is NONE: any controller can answer
   and none is required. The second has a bit for each of the four controllers and more, so it requires all four
   (window_manager_is_controller_required). */
#define k_any_controller_mask 0xffff
#define k_all_controllers_mask 0xff

/* How changing the selected player affects the clan lookup and its cached results. */
enum e_target_player_clan
{
	_target_player_clan_look_up = 0,
	_target_player_clan_forget,
	_target_player_clan_keep
};

/* Why the menus open. It decides which screen comes first. The values 4 and 5 have no name.
   window_manager_open_initial_screen handles them like _menu_open_reason_match_over. */
enum e_menu_open_reason
{
	_menu_open_reason_none = 0,
	_menu_open_reason_back_to_main_menu,	/* a lone player gets the main menu even while on Xbox Live */
	_menu_open_reason_statistics,
	_menu_open_reason_campaign_lobby,
	_menu_open_reason_match_over = 6,
	_menu_open_reason_campaign_completed
};

class c_channel_window;
struct s_target_player_selection;
class c_ui_screen;
class c_ui_widget;
struct s_target_clan_words;
struct s_target_clan_member_words;
struct s_menu_user_words;
struct s_campaign_path_entry;
struct s_controller_event;
struct short_rectangle2d;
class c_render_window;

/* Returns the ID of the screen with focus in the shared menu window, or NONE. */
long __fastcall window_manager_focused_screen_id();

/* Returns the tag index of the screen with this ID, or NONE. Records the last ID that had no definition. */
long __fastcall ui_definition_get_screen_tag(long screen_id);

/* Returns the window of a channel at an index. Menus, submenus and dialogs have slots 0 through 3 and
   k_window_channel_shared_window. The keyboard, online menu and priority dialog return null for a personal
   slot. All other channel values select the background regardless of slot. */
c_channel_window *__fastcall window_manager_get_channel_window(long channel, long index);

/* True if any window has a current or queued screen. A previous screen closing alone does not count. */
bool __fastcall window_manager_has_any_screen();

/* Starts closing the online menu with all submenus, certain dialogs and the keyboard, and plays the back sound.
   If the online menu is neither current nor queued, only the keyboard starts closing, without the sound.
   A regular dialog window closes its current screen if one of the dialogs listed in the function is current
   or queued there. Queued screens stay queued. */
void __fastcall window_manager_online_menu_close();

/* Shows the dialog for a failed logon and leaves both sessions. It skips the dialog if the shared
   dialog window already shows it or has it queued. keep_sessions prevents leaving for an invalid
   user or an account needing attention. Does nothing while connecting or connected. */
void __fastcall dialog_show_online_logon_error(long error, bool keep_sessions);

/* Copies the selected online player record to the caller if a destination is supplied. */
void __fastcall window_manager_get_target_player(s_target_player_selection *selection);

/* Returns the focused widget or null. Use the shared slot for channels without personal windows. */
c_ui_widget *__fastcall window_manager_get_focused_widget(long channel, long index);

/* Requests the previous menu from the history or starts closing the current submenu or keyboard.
   With no history, a menu closes its current screen only if closes_when_history_empty is set.
   The submenu and keyboard channels require a current screen. Plays the back sound even on other channels. */
void __fastcall window_manager_go_back(long channel, long index);

/* Goes back to the nearest screen with this ID in a menu window's history. Returns true only if the history
   has one. A match calls the saved loader and plays the back sound even if loading fails.
   A submenu or keyboard requires a current screen, starts closing it regardless of the ID and returns false. */
bool __fastcall window_manager_return_to_screen(long channel, long index, long screen_id);

/* Tells whether the current interface has a definition for a screen ID. */
bool __fastcall ui_definition_has_screen(long screen_id);

/* Queues a screen for removal on the next update. Ignores duplicates and requests when the queue is full. */
void __fastcall window_manager_queue_screen_removal(c_ui_screen *screen);

/* Returns 1 if the current screen in this window has screen_id, otherwise 0. Requires a valid window. */
long __fastcall window_manager_is_current_screen(long channel, long index, long screen_id);

/* Starts closing the current screen only if it has the requested ID. */
void __fastcall window_manager_close_screen(long channel, long index, long screen_id);

/* Returns the gamertag from a user, friend or typed name selection, or an empty string. */
const char *__fastcall window_manager_get_target_gamertag(s_target_player_selection *selection);

/* Copies the cached clan and membership details for the selected player. */
void __fastcall window_manager_get_target_clan(s_target_clan_words *clan, s_target_clan_member_words *membership);

/* Copies the user controlling the online menu. Passing null clears the record. */
void __fastcall window_manager_set_menu_user(s_menu_user_words *user);

/* Attempts to save a custom variant. Always clears the file index and working copy. */
void __fastcall game_variant_commit_changes();

/* Clears the variant index and edited settings without saving them. */
void __fastcall game_variant_edit_cancel();

/* Shows the controllers in the mask a file limit, space or generic save error.
   The first choice opens the dashboard memory page. */
void __fastcall dialog_show_variant_storage_error(long error, word controller_flags);

/* Stops editing the profile without saving it. */
void __fastcall profile_edit_cancel();

/* Returns the space reserved for one saved film in 16 KB blocks, including six disk clusters of overhead. */
long __fastcall saved_film_size_in_blocks();

/* Returns the blocks that a player profile, a game variant and a saved film take together, and one more. */
long __fastcall minimal_storage_size_in_blocks();

/* Tries to delete the edited variant's file or plays an error sound for a built-in variant.
   Always ends the edit and clears the file index, keeping the working copy. */
void __fastcall game_variant_remove_custom();

/* Tries to delete the edited profile's file or plays an error sound for a built-in profile.
   Always clears the profile index, keeping the player and edited settings. */
void __fastcall profile_edit_delete();

/* Stores the chosen playlist index. NONE leaves the saved preference alone. */
void __fastcall window_manager_set_hopper_index(long hopper_index);

/* Stores the chosen difficulty, clamped to Easy through Legendary. */
void __fastcall window_manager_set_campaign_difficulty(long difficulty);

/* Returns the selected campaign map entry by campaign and map ID, or null if none is found. */
s_campaign_path_entry *__fastcall window_manager_get_campaign_map();

/* Returns the selected scenario path, or null if the map is missing or the path is empty. */
char *__fastcall window_manager_campaign_map_path();

/* Tries to save changed or unsaved settings through the signed-in slot if it still uses this
   profile, otherwise directly to a custom file. Clears the edit even if no profile is saved. */
void __fastcall profile_edit_end();

/* Leaves both sessions and ends the online logon. The online task screens in the dialogs' channel forget the
   tasks they wait for. */
void __fastcall window_manager_sign_out();

/* Opens a shared wait screen for one controller (0 through 3) or all (4 or higher). task_index may be NONE.
   Each update calls poll_task or, if null, closes the task and starts closing the screen unless already closing.
   B or Back cancels only with a cancelled callback. poll_task and cancelled each hold the address of an
   online_task_screen_callback (online_task_screen.h) or zero. Both callbacks receive the screen holding
   callback_argument. */
void __fastcall online_task_screen_open(
	long controller_index, long task_index, long poll_task, long cancelled, long callback_argument);

/* Selects the player that the online screens act on. Copies the request, or clears the selection if it is null.
   clan_lookup_action selects an e_target_player_clan action. Only _target_player_clan_keep preserves the
   previous lookups and results.
   A new lookup requires a valid user or friend ID and a signed-in controller. Neither may be a guest. */
void __stdcall window_manager_set_target_player(s_target_player_selection *request, long clan_lookup_action);

/* Stops tracking the lobby, closes every window and releases the interface memory pool. */
void window_manager_dispose(void);

/* Frees the screens of all windows at map end. Clears the indices of the edited variant and profile, the menu
   music settings and the index of the music's sound loop. Sends the loop no stop request and leaves the system
   tick of the last one unchanged (stop_tick in main_menu_music.h). */
void window_manager_dispose_old_map(void);

/* Shows a file limit, space or general failure dialog to the controllers in the mask.
   Other errors show nothing. The first choice opens the dashboard memory page. */
void __fastcall dialog_show_profile_storage_error(long error, short controller_flags);

/* Returns true if it finds a free name, gives it to the edited profile and opens the keyboard.
   keyboard_type selects what follows entry. If the search fails, returns false and passes the controller
   index as the mask to the storage error handler. */
bool __fastcall profile_edit_prompt_new_name(long controller, long keyboard_type);

/* Tries to queue the match report for signed-in controllers in the shared menu window.
   Queuing the report clears that window's history. */
void __fastcall window_manager_open_postgame_statistics(void);

/* Frees each window's previous screen without waiting for its closing animation. */
void __fastcall window_manager_release_previous_screens(void);

/* Sets the focus of a window or clears it for null. A screen can take focus directly.
   Any other widget must belong to the current or queued screen. Otherwise the focus stays unchanged.
   Requires a valid window. Use the shared slot for the priority dialog, keyboard and online menu. */
void __fastcall window_manager_set_focused_widget(long channel, long index, c_ui_widget *widget);

/* Returns true if the focused widget accepts this controller in the frontmost ready personal
   window or, failing that, the frontmost ready shared window. Skips the background.
   Focus must be in a current screen neither opening nor closing. Dispatch also checks ancestors. */
bool __stdcall window_manager_can_accept_input(long controller_index);

/* Tells whether a focused widget requires this controller to stay connected. Uses the same search as
   window_manager_can_accept_input. A mask of NONE requires no controller. Any other mask requires each
   controller whose bit is set, even if all four bits are set. */
bool __stdcall window_manager_is_controller_required(long controller_index);

/* Returns true if the menus block this controller's gameplay input, even while a screen opens or closes.
   Checks whether the focused widget accepts this controller in the frontmost window with a current
   or queued screen, first in the personal slot and then in the shared slot if needed. Skips the background. */
bool __stdcall window_manager_is_input_captured(long controller_index);

/* True if the menus accept input from the signed-in controller for this session user. */
bool __fastcall session_user_has_ui_focus(long session_user_index);

/* Sends input to the frontmost shared window with a current or queued screen, then the first such
   personal window if unhandled. Skips the background. An unready window counts the event as handled.
   Unhandled input, or all input with a movie open, goes to window_manager_handle_event.
   Use controller 0 through 3. Other indices can repeat the shared search forever. */
void __fastcall window_manager_dispatch_controller_event(s_controller_event *event);

/* Chooses the initial screen for an e_menu_open_reason. Statistics through match over request
   the match report except for the campaign lobby, which only tries to host a game.
   Campaign completion and higher values sign everyone out first. Normally sign-in and player
   count determine whether Press Start, Main Menu or Xbox Live opens. */
void __stdcall window_manager_open_initial_screen(long reason);

/* Clears the windows, assigns their controller indices and initializes the player slots and menu
   selections when the game starts. */
void window_manager_initialize();

/* Fills a rectangle of the screen with a packed ARGB color. */
void __fastcall window_fill_rectangle(short_rectangle2d const *rectangle, dword color);

/* Tries to delete the saved file and updates the profile indices of signed-in players even if deletion fails.
   With a storage cache, each custom profile that comes later on the same storage unit moves down one slot
   and takes the cache's current generation. Built-in indices and indices without a cache stay unchanged. */
void __stdcall saved_game_delete_and_reindex(long index);

/* Updates the menus each frame unless the main loop is suspended. Converts elapsed seconds to UI
   milliseconds, frees screens queued for removal and updates the windows. Reopens the initial menu
   if needed, resumes play when no screen is current or queued and checks the attract movie and music. */
void __stdcall window_manager_update(real elapsed);

/* Draws a personal slot or k_window_channel_shared_window back to front. NONE uses fallback_index.
   Outside campaign or multiplayer gameplay, the shared view starts black for three seconds after
   map load and fades in over one second. An open movie skips drawing but the timer runs. */
void __fastcall window_manager_render(long index, long fallback_index, c_render_window *window);

/* Stores the type of the new map (e_map_type), or NONE without a scenario, and prepares the windows for it.
   In the main menu, resets the built-in file list and adds variant presets when available. Tries any pending
   join on every type of map. */
void window_manager_initialize_for_map();

#endif
