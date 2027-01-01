# Menus and screens

A menu screen, such as the main menu or a lobby, is a tree of widgets: the screen itself, its lists and rows, its buttons, texts and
pictures. A window draws the new screen in front of the old one while the old one closes. Each of the four controllers has windows of its own for
menus and dialogs, and a shared set serves everybody. The map file supplies the look of each screen as a definition, and the code here
supplies what it does.

Two subjects have folders of their own:

- [hud](hud/README.md#how-it-works) selects action prompts and draws messages, shields, ammunition, the motion sensor, markers, hints and scores.
- [text](text/README.md) loads fonts, picks the words of the console's language and lays out text for menus and display alike.

## How it works

1. **The frame.** Unless the loop is suspended, [`main_loop_run_frame`](../main/main_loop_frame.cpp) calls
   [`window_manager_update`](window_manager.cpp) before the game's ticks. It advances the menus' clock, has
   [`player_slots_update`](../players/player_slots_update.cpp) read the controllers and updates every window.
2. **A button.** Outside movies, [`window_manager_dispatch_controller_event`](window_manager.cpp) offers the press to the first
   shared window with a current or queued screen. If the press is still unhandled, the game tries the player's own windows, if any.
   [`channel_window_dispatch_event`](window_channels.cpp) gives the press to the focused widget or the nearest parent that accepts
   this controller. A window that is still opening or closing consumes the press without passing it on.
   Unhandled presses and all presses during a movie go to [`window_manager_handle_event`](window_manager_events.cpp),
   which can open the pause menu for Start and the online menu for Y.
3. **A choice.** In a list, [`c_ui_item_list::on_event`](ui_list_navigation.cpp) moves the selection. For A or Start it calls the
   screen's handlers if a row has focus and no window covers the list.
   In the main menu that is [`c_main_menu_list::handle_item`](main_menu.cpp), which sends each row to its next screen.
4. **A new screen.** Most screens have a function that creates them, such as [`settings_screen_load`](menu_screens.cpp). It passes the
   screen to [`screen_queue_in_window`](window_manager.cpp). On its next update the window loads it
   ([window_channels.cpp](window_channels.cpp)), and [`c_ui_screen::build`](screen_widget_builder.cpp) joins the definition's texts and
   pictures with the buttons and lists that the code supplies. The old screen plays its closing animation behind the new one and is
   then removed. To go back, [`window_manager_go_back`](window_manager.cpp) asks the window to load the earlier screen
   from its saved request. The window tries to restore the focus too.
5. **The lobby.** After the windows update, [`session_lobby_update_screen`](session_lobby.cpp) keeps the menus in step with
   the party of players, called a squad in the menus, and with the match. When the session ends, the last game mode and the
   screen with focus determine which menu or disconnect dialog opens.
6. **Drawing.** Once a player's view and display are drawn, [`window_manager_render`](window_manager.cpp) draws that player's
   windows from back to front. A last pass over the whole picture draws the shared windows.
   An open movie hides both sets of windows.
   [`widget_text_draw`](ui_widgets.cpp) draws the texts.

## Where to start

- [window_manager.cpp](window_manager.cpp) shows the frame, the way of a button press and the drawing order.
- [screen_widgets.h](../../include/menus_and_screens/screen_widgets.h) shows the classes for widgets, screens and lists, and says in which order to read them.
- [dialog_screens.cpp](dialog_screens.cpp) shows a whole screen in small: a question, two answers and what each does.
- [menu_screens.cpp](menu_screens.cpp) shows how the plain list menus are made.
- [session_lobby.cpp](session_lobby.cpp) shows who can join and when a game can start. [Joining games](../../docs/notes/joining_games.md) and [network](../network/README.md) tell the rest.
- [signin_screen.cpp](signin_screen.cpp) shows how four players join in on one console. See also the note on [signing in](../../docs/notes/sign_in.md).
- [postgame_statistics.cpp](postgame_statistics.cpp) shows the report after a match. Its numbers come from [game_rules](../game_rules/README.md).

## The files

### Windows and screens

| File | What it holds |
| --- | --- |
| [window_manager.cpp](window_manager.cpp) [.h](../../include/menus_and_screens/window_manager.h) | Updates and draws personal and shared menus, routes input and remembers player selections |
| [window_channels.cpp](window_channels.cpp) [.h](../../include/menus_and_screens/window_channels.h) | Loads, draws and closes the screens of a window, routes input and remembers menu history |
| [window_channel_input.cpp](window_channel_input.cpp) | Checks which controllers the focused widget accepts and which must stay connected |
| [window_manager_events.cpp](window_manager_events.cpp) [.h](../../include/menus_and_screens/window_manager_events.h) | Opens pause and online menus, checks dialogs and resumes pending joins |
| [user_interface_allocator.cpp](user_interface_allocator.cpp) [.h](../../include/menus_and_screens/user_interface_allocator.h) | Allocates screen and list memory and frees departing screens when space runs low |
| [ui_definition.cpp](ui_definition.cpp) [.h](../../include/menus_and_screens/ui_definition.h) | Selects menu settings and row styles and builds default game rules for the map |
| [ui_definition_lookups.cpp](ui_definition_lookups.cpp) [.h](../../include/menus_and_screens/ui_definition_lookups.h) | Looks up screen subtitles and matches player levels to icon ranges |
| [screen_parameters.cpp](screen_parameters.cpp) [.h](../../include/menus_and_screens/screen_parameters.h) | Sets controllers, window and loader, then copies out or clears saved focus |
| [screen_widget_core.cpp](screen_widget_core.cpp) [.h](../../include/menus_and_screens/screen_widget_core.h) | Loads screen content, tracks focus and controls background fades during transitions |
| [screen_widget_builder.cpp](screen_widget_builder.cpp) [.h](../../include/menus_and_screens/screen_widget_builder.h) | Builds menu panes from controls, labels, images and models |

### Widgets, lists and rows

| File | What it holds |
| --- | --- |
| [ui_widgets.cpp](ui_widgets.cpp) [.h](../../include/menus_and_screens/ui_widgets.h) | Builds widget trees, moves focus, plays animations and draws menu text |
| [widget_buttons_and_text.cpp](widget_buttons_and_text.cpp) [.h](../../include/menus_and_screens/widget_buttons_and_text.h) | Draws menu buttons, moves focus, responds to presses and sets label text |
| [widget_controller_index.cpp](widget_controller_index.cpp) | Finds the first controller assigned to a menu widget |
| [widget_event_delegates.cpp](widget_event_delegates.cpp) [.h](../../include/menus_and_screens/widget_event_delegates.h) | Tells everybody attached to a list or button that a row or the button was chosen |
| [ui_list_navigation.cpp](ui_list_navigation.cpp) | Updates menu lists, responds to input, moves focus and draws scroll arrows |
| [list_widget_navigation.cpp](list_widget_navigation.cpp) [.h](../../include/menus_and_screens/list_widget_navigation.h) | Arranges visible rows and assigns them new records as the selection scrolls |
| [user_interface_list_methods.cpp](user_interface_list_methods.cpp) | Returns row storage and widget counts and forwards Xbox Live menu events |
| [widget_groups.cpp](widget_groups.cpp) [.h](../../include/menus_and_screens/widget_groups.h) | Builds menu grids and fills their cells with labels, images and player emblems |
| [widget_group_initialization.cpp](widget_group_initialization.cpp) | Assigns fresh identifiers to grouped widgets and hides the group until populated |
| [widget_item_constructor.cpp](widget_item_constructor.cpp) | Marks all optional details of a new menu item as absent |
| [widget_item_range.cpp](widget_item_range.cpp) [.h](../../include/menus_and_screens/widget_item_range.h) | Sets the item's icon index from the first matching player level range |

### Drawing and loading screens

| File | What it holds |
| --- | --- |
| [ui_drawing_and_resources.cpp](ui_drawing_and_resources.cpp) [.h](../../include/menus_and_screens/ui_drawing_and_resources.h) | Draws menu graphics, retrieves dialogs, plays sounds and starts the selected campaign map |
| [interface_rectangle.cpp](interface_rectangle.cpp) [.h](../../include/menus_and_screens/interface_rectangle.h) | Fills solid rectangles for split-screen dividers and black bars around cutscenes |
| [loading_progress_frame.cpp](loading_progress_frame.cpp) [.h](../../include/menus_and_screens/loading_progress_frame.h) | Draws the loading screen and keeps the network session running between frames |
| [loading_progress_text.cpp](loading_progress_text.cpp) [.h](../../include/menus_and_screens/loading_progress_text.h) | Centers the translated loading label and whole percentage on the screen |
| [loading_text.cpp](loading_text.cpp) [.h](../../include/menus_and_screens/loading_text.h) | Returns the loading label in the console's language and extends a line of text piece by piece |
| [loading_progress.cpp](loading_progress.cpp) [.h](../../include/menus_and_screens/loading_progress.h) | Reports the stages of a long load to callbacks, although nothing in the game sets one |
| [disc_error_overlay.cpp](disc_error_overlay.cpp) [.h](../../include/menus_and_screens/disc_error_overlay.h) | Shows a disc error with a way to the dashboard, the console's menu. Also has the table of cached maps |

### Dialogs, text entry and progress

| File | What it holds |
| --- | --- |
| [dialog_screens.cpp](dialog_screens.cpp) [.h](../../include/menus_and_screens/dialog_screens.h) | Displays localized dialogs and responds to acknowledgments, choices and cancellation |
| [dialog_callbacks.cpp](dialog_callbacks.cpp) [.h](../../include/menus_and_screens/dialog_callbacks.h) | Carries out dialog choices: leave a game, sign in, update the game or open the dashboard |
| [controller_reconnect_dialog.cpp](controller_reconnect_dialog.cpp) [.h](../../include/menus_and_screens/controller_reconnect_dialog.h) | Defers controller reconnection prompts during cutscenes outside the main menu |
| [screen_text_entry.cpp](screen_text_entry.cpp) [.h](../../include/menus_and_screens/screen_text_entry.h) | Displays the virtual keyboard, checks entered text and applies accepted changes |
| [progress_screen.cpp](progress_screen.cpp) [.h](../../include/menus_and_screens/progress_screen.h) | Polls a task, updates its message and progress bar and consumes button presses |
| [name_buffer.cpp](name_buffer.cpp) [.h](../../include/menus_and_screens/name_buffer.h) | Copies names, and empties the 32 lines of the message of the day |

### Main menu, pause menus and game settings

| File | What it holds |
| --- | --- |
| [start_prompt_screen.cpp](start_prompt_screen.cpp) [.h](../../include/menus_and_screens/start_prompt_screen.h) | Directs players from Press Start to invitations, profile selection or the main menu |
| [main_menu.cpp](main_menu.cpp) [.h](../../include/menus_and_screens/main_menu.h) | Shows the legal notice and routes menu choices according to sign-in and connection |
| [main_menu_music.cpp](main_menu_music.cpp) [.h](../../include/menus_and_screens/main_menu_music.h) | Controls menu music by screen and asks for silence before a campaign level starts |
| [user_interface_attract_mode.cpp](user_interface_attract_mode.cpp) [.h](../../include/menus_and_screens/user_interface_attract_mode.h) | Plays a movie when the menu sits idle and locates movies on disc |
| [menu_screens.cpp](menu_screens.cpp) [.h](../../include/menus_and_screens/menu_screens.h) | Builds list menus for settings and online choices and displays paused campaign objectives |
| [pause_game.cpp](pause_game.cpp) [.h](../../include/menus_and_screens/pause_game.h) | Processes campaign pause choices and asks for confirmation before restarting or quitting |
| [mp_pause_game.cpp](mp_pause_game.cpp) [.h](../../include/menus_and_screens/mp_pause_game.h) | Offers pause menu actions according to session rules and party leadership |
| [settings_and_options_screens.cpp](settings_and_options_screens.cpp) [.h](../../include/menus_and_screens/settings_and_options_screens.h) | Handles controller settings, profile edits, rule changes, campaign starts and online group setup |
| [profile_and_variant_screens.cpp](profile_and_variant_screens.cpp) [.h](../../include/menus_and_screens/profile_and_variant_screens.h) | Lists campaign levels from [profile progress](../saves/README.md#profiles-and-variants). Shows profiles, variants, clan ranks and Xbox Live messages |
| [variant_selection_screens.cpp](variant_selection_screens.cpp) [.h](../../include/menus_and_screens/variant_selection_screens.h) | Lists saved and built-in variants for editing, lobby setup or map selection |

### Local sign-in and profiles

| File | What it holds |
| --- | --- |
| [signin_screen.cpp](signin_screen.cpp) [.h](../../include/menus_and_screens/signin_screen.h) | Shows four controller slots and lets players sign in, leave or continue |
| [profile_mode_screen.cpp](profile_mode_screen.cpp) [.h](../../include/menus_and_screens/profile_mode_screen.h) | Shows four saved profiles at a time for local or online sign-in |
| [profile_select_screen.cpp](profile_select_screen.cpp) [.h](../../include/menus_and_screens/profile_select_screen.h) | Lets players create, preview and choose profiles for editing or sign-in |
| [profile_selection_callbacks.cpp](profile_selection_callbacks.cpp) [.h](../../include/menus_and_screens/profile_selection_callbacks.h) | Refreshes profile lists, deletes an unreadable profile and checks automatic sign-in |
| [profile_list_entry.cpp](profile_list_entry.cpp) | Prepares an empty entry for a saved profile in either profile list |
| [profile_list_refresh.cpp](profile_list_refresh.cpp) [.h](../../include/menus_and_screens/profile_list_refresh.h) | Rebuilds the profile list and limits the saved selection to the remaining rows |
| [profile_list_teardown.cpp](profile_list_teardown.cpp) | Contains the compiler-generated deleting destructor for the profile selection list |
| [player_appearance_names.cpp](player_appearance_names.cpp) [.h](../../include/menus_and_screens/player_appearance_names.h) | Looks up color and emblem names for the profile screens |
| [player_color_screen_refresh.cpp](player_color_screen_refresh.cpp) | Previews the highlighted profile color on the selected player model |
| [player_model_names.cpp](player_model_names.cpp) [.h](../../include/menus_and_screens/player_model_names.h) | Finds menu labels for the two player models shown in profile previews |

### Lobbies, joining games and results

| File | What it holds |
| --- | --- |
| [session_lobby.cpp](session_lobby.cpp) [.h](../../include/menus_and_screens/session_lobby.h) | Matches lobby menus to party status and checks who can join or start |
| [session_lobby_screen.cpp](session_lobby_screen.cpp) [.h](../../include/menus_and_screens/session_lobby_screen.h) | Displays the party roster, game settings, countdown and reasons for delays |
| [network_session_screens.cpp](network_session_screens.cpp) [.h](../../include/menus_and_screens/network_session_screens.h) | Builds the squad browser, handles team changes and countdown controls and shows matchmaking progress |
| [squad_settings_screen.cpp](squad_settings_screen.cpp) [.h](../../include/menus_and_screens/squad_settings_screen.h) | Displays lobby options, previews the highlighted setting and opens the leader's selection |
| [lobby_text_buffer_construct.cpp](lobby_text_buffer_construct.cpp) | Clears the first character of each new lobby settings line |
| [window_manager_hopper.cpp](window_manager_hopper.cpp) [.h](../../include/menus_and_screens/window_manager_hopper.h) | Returns the selected matchmaking playlist or indicates that none is selected |
| [session_join_status_screen.cpp](session_join_status_screen.cpp) [.h](../../include/menus_and_screens/session_join_status_screen.h) | Blocks input during joining and reports failures or cancellations to signed-in players |
| [session_joining_screen.cpp](session_joining_screen.cpp) [.h](../../include/menus_and_screens/session_joining_screen.h) | Shows the connection stage and fades multiplayer sound out and back in |
| [session_leave_task.cpp](session_leave_task.cpp) [.h](../../include/menus_and_screens/session_leave_task.h) | Displays the departure message until the machine leaves the squad or networking stops |
| [postgame_statistics.cpp](postgame_statistics.cpp) [.h](../../include/menus_and_screens/postgame_statistics.h) | Displays team standings, player scores, kills, deaths, medals and accuracy after multiplayer games |
| [postgame_statistics_storage.cpp](postgame_statistics_storage.cpp) [.h](../../include/menus_and_screens/postgame_statistics_storage.h) | Stores the match report's player and team rows in standings order |
| [game_engine_standing_text.cpp](game_engine_standing_text.cpp) [.h](../../include/menus_and_screens/game_engine_standing_text.h) | Looks up the words for first to sixteenth place |

### Xbox Live menus and messages

| File | What it holds |
| --- | --- |
| [online_account_picker.cpp](online_account_picker.cpp) [.h](../../include/menus_and_screens/online_account_picker.h) | Offers stored accounts, guest sign-in, offline play and account creation |
| [online_y_menu_screen.cpp](online_y_menu_screen.cpp) [.h](../../include/menus_and_screens/online_y_menu_screen.h) | Manages friends, clan and recent player tabs and refreshes pending messages |
| [online_y_menu_lists.cpp](online_y_menu_lists.cpp) [.h](../../include/menus_and_screens/online_y_menu_lists.h) | Builds friends and recent players lists and opens messages or actions for selections |
| [screen_online_y_menu_clan_list.cpp](screen_online_y_menu_clan_list.cpp) | Displays clan members and invitations and lets players switch tabs |
| [online_y_menu_player_row.cpp](online_y_menu_player_row.cpp) [.h](../../include/menus_and_screens/online_y_menu_player_row.h) | Shows names, activity, messages, session membership and voice icons for friends and clan members |
| [online_y_menu_recent_players_item.cpp](online_y_menu_recent_players_item.cpp) | Shows recent players' appearance, session membership, voice status and game invitations |
| [online_y_menu_selected_player.cpp](online_y_menu_selected_player.cpp) [.h](../../include/menus_and_screens/online_y_menu_selected_player.h) | Shows a selected player's actions, current game, fellow players and score |
| [online_player_actions.cpp](online_player_actions.cpp) [.h](../../include/menus_and_screens/online_player_actions.h) | Carries out player menu choices and prompts for squad and clan decisions |
| [online_task_results.cpp](online_task_results.cpp) [.h](../../include/menus_and_screens/online_task_results.h) | Reports file transfer progress and selects dialogs for Xbox Live errors |
| [xbox_live_message_send_screen.cpp](xbox_live_message_send_screen.cpp) [.h](../../include/menus_and_screens/xbox_live_message_send_screen.h) | Lets players edit text, record voice and send Xbox Live messages and invitations |
| [voice_message_record_screen.cpp](voice_message_record_screen.cpp) [.h](../../include/menus_and_screens/voice_message_record_screen.h) | Records, plays, replaces or discards voice messages lasting up to fifteen seconds |

### Records and declarations

| File | What it holds |
| --- | --- |
| [screen_ids.h](../../include/menus_and_screens/screen_ids.h) | Screen identifiers for campaign, multiplayer and main menus |
| [screen_widgets.h](../../include/menus_and_screens/screen_widgets.h) | Menu screen and control classes, layout records, input events and animation settings |
| [ui_widget_base.h](../../include/menus_and_screens/ui_widget_base.h) | Second view of menu widgets and lists, `c_widget`, with list skins and calls to draw sprites |
| [window_manager_variables.h](../../include/menus_and_screens/window_manager_variables.h) | Names for the menu clock, the type of the loaded map and the depth range of widgets |
| [user_interface_lists.h](../../include/menus_and_screens/user_interface_lists.h) | Menu lists and screens for campaign, multiplayer, profiles, variants and Xbox Live |
| [settings_menu_rows.h](../../include/menus_and_screens/settings_menu_rows.h) | Menu choices and labels for controls, subtitles, voice and multiplayer rules |
| [lobby_text_buffer.h](../../include/menus_and_screens/lobby_text_buffer.h) | Text buffer for one game variant setting in the lobby |
| [online_y_menu.h](../../include/menus_and_screens/online_y_menu.h) | Screens, tabs and lists for friends, clan members, recent players and pending messages |
| [online_player_status_texts.h](../../include/menus_and_screens/online_player_status_texts.h) | Player status flags, labels and icons for friends, clan members and selected players |
| [online_task_screen.h](../../include/menus_and_screens/online_task_screen.h) | Xbox Live wait screen and callbacks for checking or canceling a request |
