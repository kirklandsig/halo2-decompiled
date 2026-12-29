/* Campaign options, squad settings and online menus share list rows, images and player previews.
   The campaign menu reads the save header before resuming. Notifications show who sent a message.
   The online sign-in screen also uses the connection probe declared here. */

#ifndef SETTINGS_AND_OPTIONS_SCREENS_H
#define SETTINGS_AND_OPTIONS_SCREENS_H

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"
#include "saved_game_storage.h"

enum
{
	k_notification_name_length = 16, /* Includes the terminator. */
	k_campaign_option_widget_count = 3
};

struct s_bitmap_element;
class c_online_y_menu_screen;

/* A menu walks its pool of list items with this iterator. */
struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

/* The notification channel supplies the sender's name and the frame for the message icon. */
class c_notification_screen : public c_ui_screen
{
public:
	c_notification_screen(long channel, long window_slot, word user_flags);

	/* Each update copies the sender's name to the label if the name is present. */
	virtual void update_tree();

	/* Opening the screen builds its layout and plays the notification sound. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	/* Convert the sender name from ASCII for the label. */
	void set_text(const char *sender_name);
	void set_bitmap(short frame_index);

	word text[k_notification_name_length];
};

/* The caller watches done and progress through this view of s_saved_game_file_task.
   Here progress is volatile. The campaign menu keeps only the header. The reader checks the signature
   over both header and body. */
struct s_saved_game_file_task_view
{
	bool volatile done;
	bool is_cancellation_requested; /* The menu requests cancellation before closing during a read. */
	bool succeeded;
	byte unknown3;
	/* An e_saved_game_error. A successful campaign read leaves it at _saved_game_error_failed, so the progress
	   dialog looks at it only if succeeded is false. */
	long error;
	byte path[k_saved_game_path_capacity]; /* The signed file task copies the path here. */
	real volatile progress; /* Fraction read, or -1 when a write hides progress. */
};
CHECK_SIZE(s_saved_game_file_task_view, 0x10c);
CHECK_OFFSET(s_saved_game_file_task_view, progress, 0x108);

/* The header of a saved campaign, which the menu reads to resume it. This is a view of s_saved_state_header.
   The campaign list reads just the level and difficulty from s_saved_state_header::session_options. */
struct s_saved_game_header
{
	byte unknown000[0x148];
	long map_id; /* Map to resume. */
	byte unknown14c[0x25a - 0x14c];
	short selected_difficulty;
	byte unknown25c[0x1288 - 0x25c];
};
CHECK_SIZE(s_saved_game_header, 0x1288);

/* The campaign dialog offers level selection and co-op sign-in. A saved campaign adds Resume. */
class c_campaign_options_list : public c_ui_item_list
{
public:
	c_campaign_options_list(word user_flags);

	/* Closing the list cancels any pending header read and waits for it to stop. */
	virtual void dispose();

	/* Resume the campaign after a successful header read. Open the loading screen
	   with the saved level and difficulty, or show an error if the read fails. */
	virtual void update_tree();

	/* Return the array of row widgets. This list and c_legalese_acceptance_list share one copy
	   of this method in the original. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();

	/* Choose the label from the option stored in the row. The skin index is unused. */
	virtual void bind_item_row(c_ui_widget *widget, long skin_index);

	/* Start the chosen campaign action. Resume reads the saved header. The other choices open
	   level selection or cooperative sign-in. Only one read can run at a time.
	   A player with a built-in profile must name a new profile before level selection. */
	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_campaign_option_widget_count];
	c_list_item_handler handler;
	bool reading;
	s_saved_game_file_task_view read;
	s_saved_game_header header;
	byte unknown15b8[0x1730 - 0x15b8];
};

/* The campaign dialog pairs the list with help for the highlighted choice. */
class c_campaign_options_dialog : public c_screen_with_menu
{
public:
	c_campaign_options_dialog(long channel, long window_slot, word user_flags);

	/* The description follows the option that has focus. */
	virtual void update_tree();
	virtual screen_load_proc get_load_proc();

	c_campaign_options_list list;
};

/* Store the next record in item and return true, or clear item and return false at the end. */
bool list_item_iterator_next(s_list_item_iterator *iterator);

/* An s_widget_item describes what one group of widgets shows, such as a player's name and level.
   These functions return the stored text address, string ID and team index, respectively.
   A missing address returns zero. A missing string ID or team index returns NONE. */
long __fastcall widget_item_record_text_pointer(s_widget_item *item);
long __fastcall widget_item_get_text_id(s_widget_item *item);
long __fastcall widget_item_get_team(s_widget_item *item);

/* Return true if the item requests default colors. When the item supplies a player's appearance,
   these colors make the first two tints white even if the player has a team.
   widget_group_apply_item fills a group of widgets, such as those of a list row, from an item. Without an
   appearance, it ignores this flag and uses the team color for the first tint if available. */
bool __fastcall widget_item_uses_default_colors(s_widget_item *item);

/* Return true if the row shows an extra bitmap and label, as the new profile entry does. */
bool __fastcall widget_item_shows_placeholder(s_widget_item *item);

/* Set or get the range index that selects the icon frame for a value such as a player's level.
   Setting NONE hides the icon. The getter returns NONE for a hidden icon. */
void __fastcall widget_item_set_range(s_widget_item *item, short range);
long __fastcall widget_item_get_range(s_widget_item *item);

/* Return the color icon frame, starting at 1, or 0 if the item specifies none.
   widget_group_apply_item treats 0 as the first image. */
long __fastcall widget_item_get_color_icon_frame(s_widget_item *item);

/* Select a frame from the widget's bitmap tag. An invalid frame leaves the current image in place. */
void __fastcall bitmap_widget_set_frame(c_ui_image *widget, short frame_index);

/* Return true if the parent skips this image when it measures its children. */
bool __fastcall bitmap_widget_is_excluded_from_bounds(c_ui_image *widget);

/* Return true if the image uses frames to show where its row is relative to the focused row.
   Frame 0 marks the focused row, 1 a row before it and 2 a row after it. */
bool __fastcall bitmap_widget_has_focus_frames(c_ui_image *widget);

long __fastcall bitmap_widget_is_progress_bar(c_ui_image *widget);

/* Set the widget's image and size. Passing null restores the image from the definition.
   The widget takes the size of the image it shows. */
void __fastcall bitmap_widget_set_bitmap(c_ui_image *widget, s_bitmap_element *bitmap);

/* Set the widget's image from one of the screen's bitmap tags.
   screen_bitmap_index selects the tag. A missing screen or invalid tag slot leaves the image alone.
   An out-of-range bitmap_index within the tag restores the image from the widget's definition. */
void __fastcall bitmap_widget_set_screen_bitmap(long screen_bitmap_index, c_ui_image *widget, long bitmap_index);

/* Return true if the parent skips this emblem when it measures its children. */
bool __fastcall emblem_widget_is_excluded_from_bounds(c_emblem_widget *widget);

/* Set the player's appearance for the emblem. The widget stores team_index but draws
   the emblem in the player's own colors. Widgets that require a range index are hidden
   when range_index is NONE. */
void __fastcall emblem_widget_set_appearance(
	c_emblem_widget *widget, short team_index, short range_index, void const *appearance);

/* Return 1 if the corresponding tab has focus in the online Y menu, otherwise 0. */
long __fastcall y_menu_friends_list_is_current(c_online_y_menu_screen *screen);
long __fastcall y_menu_clan_list_is_current(c_online_y_menu_screen *screen);

/* Open the shared submenu for the controller that made the choice. */
void __fastcall squad_settings_open_game_types(s_widget_event_header **controller);
void __fastcall squad_settings_open_levels(s_widget_event_header **controller);
void __fastcall squad_settings_open_difficulty(s_widget_event_header **controller);
void __fastcall squad_settings_open_privacy(s_widget_event_header **controller);

/* Show matchmaking playlists when matchmaking is true, otherwise saved playlists. */
void __fastcall playlist_listing_screen_open(long controller_index, bool matchmaking);

/* Allocate the background screen and return it without queuing it. */
c_ui_screen *__stdcall main_menu_background_screen_load(s_screen_parameters *parameters);

/* Build the online menu prompt immediately and return it.
   The notification channel calls this when the online menu becomes available. */
c_ui_screen *__stdcall online_menu_prompt_screen_load(s_screen_parameters *parameters);

/* Build the notification immediately and return it, or return null if allocation fails.
   The window manager supplies the sender's name and message icon afterward. */
c_ui_screen *__stdcall notification_screen_load(s_screen_parameters *parameters);

/* Queue the requested screen in its window and return it. */
c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_player(s_screen_parameters *parameters);

/* Open the feedback dialog for complaints about a message from the selected sender. */
c_ui_screen *__stdcall live_feedback_dialog_load_message(s_screen_parameters *parameters);

c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *parameters);

/* Open the actions menu (edit, rename, delete) for a profile. */
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *parameters);

/* Open the matchmaking playlist list. The submenu channel uses a different screen definition
   for the same list. */
c_ui_screen *__stdcall playlist_listing_screen_load_matchmaking(s_screen_parameters *parameters);

/* Poll sign-in and the connection probe and return true if the caller should wait or the probe has finished.
   The caller waits only when the result is true and completion is false.
   Once connected, try to start the probe. A finished probe sets completion and still returns true.
   A failed sign-in returns false. */
bool __fastcall online_logon_update_qos_probe(long task_index, bool *completion);

/* Show the player's emblem and all four profile colors on the matching model without a team override.
   A missing appearance or mismatched model hides the preview. */
void __fastcall model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long model);

#endif
