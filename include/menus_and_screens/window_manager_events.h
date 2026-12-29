/* Handles Start and Y outside the screens. Start can open a pause screen and Y the online menu, after a check of
   which screens are open. Begin with window_manager_handle_event, at the end.
   The other functions tell which windows are in use, open screens, reset windows, track main menu focus
   and check how long the menu music has been silent. The online functions report logon failures, look up
   clans and resume pending joins. The rest of the window manager is in window_manager.h. */

#ifndef WINDOW_MANAGER_EVENTS_H
#define WINDOW_MANAGER_EVENTS_H

#include "base_definitions.h"

class c_ui_screen;
struct s_widget_event;

/* Tests for a current or queued screen. A channel with just one window responds only at
   k_window_channel_shared_window. A screen left over from a transition does not count. */
bool __fastcall window_manager_channel_window_in_use(long channel, long index);

/* Tests all windows of the given channel for a current or queued screen. */
bool __fastcall window_manager_channel_in_use(long channel);

/* Returns true if any window has a current or queued screen, including the background.
   window_manager_has_any_screen checks the same windows. */
bool __fastcall window_manager_any_window_in_use(void);

/* True if any window in the channel has a current or queued OK or two-choice dialog.
   Online task screens do not count. */
bool __fastcall window_manager_channel_has_dialog(long channel);

/* Checks both the current and queued screens for this dialog ID. */
bool __fastcall window_manager_window_has_dialog(long channel, long index, long dialog_id);

/* Tells whether the shared window for dialogs has one of three dialogs that report a lost or failed
   connection. A pending map change waits until they are closed. */
bool __fastcall window_manager_has_lost_connection_dialog(void);

/* Open a screen in the shared window of the submenu or menu channel and return the loader's result.
   load is the address of the screen_load_proc to call. user_flags has one bit per controller. */
c_ui_screen *__fastcall window_manager_open_submenu_screen(word user_flags, long load);
c_ui_screen *__fastcall window_manager_open_menu_screen(short user_flags, long load);

/* Tries the join that a player chose while a game was running (e_pending_join), for the first signed-in
   user. Clears the request even if offline or no user is signed in. */
void __fastcall window_manager_send_pending_join(void);

/* Frees the screens in every channel, including the background. */
void __fastcall window_manager_reset_all_windows(void);

/* Keeps regular dialogs and menus. Closes all other windows, including priority dialogs. */
void __fastcall window_manager_reset_windows_except_dialogs_and_menus(void);

/* Starts closing the current keyboard unless it is already closing. */
void __fastcall window_manager_keyboard_close(void);

/* True in the main menu game mode while Main Menu or Press Start has the shared menu focus. */
bool __fastcall window_manager_main_menu_focused(void);

/* Returns 1 when neither Main Menu nor Press Start has focus and at least 200 milliseconds of UI time
   have passed since the last update in which one of them had it. The timestamp starts at zero on a new map. */
long __fastcall window_manager_away_from_main_menu(void);

/* Returns true when the menu music has been silent long enough for a campaign to start. Music must be
   disabled, the loop index must be NONE and more than the silence interval must have passed since the
   stop tick. That tick is zero before the first stop request. */
bool __fastcall window_manager_main_menu_music_silence_done(void);

/* Reports logon failures. While connecting or connected, advances the selected player's clan lookups. */
void __fastcall window_manager_update_online(void);

/* Routes input by map type. It receives unhandled events and all events during movie playback.
   Start can pause a game and Y can open the online menu. */
void __fastcall window_manager_handle_event(s_widget_event const *event);

#endif
