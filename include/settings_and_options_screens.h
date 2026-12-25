/* These menu types support campaign selection and message notifications. The campaign dialog
   reads the saved game header in the background before resuming play. */

#ifndef SETTINGS_AND_OPTIONS_SCREENS_H
#define SETTINGS_AND_OPTIONS_SCREENS_H

#include "base_definitions.h"
#include "data_array.h"
#include "screen_widgets.h"

/* Each step through the list stores the current record in item, or NULL at the end. */
struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

bool list_item_iterator_next(s_list_item_iterator *iterator);

enum { k_notification_name_length = 16 };

/* The window channel calls window_channel_show_notification to show the sender's name and an
   icon for the message type. The screen's virtual table is at 0x45bd40. */
class c_notification_screen : public c_ui_screen
{
public:
	c_notification_screen(long channel, long window_slot, word user_flags);

	/* Each update copies the sender's name to the label if the name is present. */
	virtual void update_tree();

	/* Opening the screen builds its layout and plays the notification sound. */
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void set_text(const char *string);
	void set_bitmap(short index);

	word text[k_notification_name_length];
};

/* The menu starts a background read with game_state_profile_begin_header_read. The progress
   dialog reads the fraction complete here and uses the error code if the read fails. */
struct s_saved_game_read
{
	bool volatile done;
	bool cancel;
	bool success;
	byte unknown03;
	long error;
	byte unknown08[0x108 - 0x08];
	real volatile progress;
};

/* The menu needs only the level and difficulty from the 0x1288-byte header to resume the campaign. */
struct s_saved_game_header
{
	byte unknown000[0x148];
	long level;
	byte unknown14c[0x25a - 0x14c];
	short difficulty;
	byte unknown25c[0x1288 - 0x25c];
};

/* The list offers campaign level selection or sign-in. It also offers to resume play when the profile
   has a saved campaign. The list's virtual table is at 0x45af18. */
class c_campaign_options_list : public c_ui_item_list
{
public:
	c_campaign_options_list(word user_flags);

	/* Closing the list cancels any pending header read and waits for it to stop. */
	virtual void dispose();

	/* Once the read finishes, the menu opens the loading screen or shows an error. */
	virtual void update_tree();

	/* This list and c_legalese_acceptance_list share one copy of this method in the original. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[3];
	c_list_item_handler handler;
	bool reading;
	s_saved_game_read read;
	s_saved_game_header header;
	byte unknown15b8[0x1730 - 0x15b8];
};

/* The campaign options dialog's virtual table is at 0x458a00. */
class c_campaign_options_dialog : public c_screen_with_menu
{
public:
	c_campaign_options_dialog(long channel, long window_slot, word user_flags);

	/* The description follows the option that has focus. */
	virtual void update_tree();
	virtual screen_load_proc get_load_proc();

	c_campaign_options_list list;
};

struct s_picture_widget_view;
struct s_bitmap_element;
struct s_y_menu_friends_screen_view;
struct s_y_menu_clan_screen_view;

long __fastcall widget_item_record_text_pointer(s_widget_item *item);
long __fastcall widget_item_get_text_id(s_widget_item *item);
long __fastcall widget_item_get_team(s_widget_item *item);

/* The default colors make the first two tints white even when the player has a team. */
bool __fastcall widget_item_uses_default_colors(s_widget_item *item);

/* The new profile entry uses this flag to show an extra bitmap and label. */
bool __fastcall widget_item_shows_placeholder(s_widget_item *item);

/* A range of -1 hides the range icon. */
void __fastcall widget_item_set_range(s_widget_item *item, short range);

long __fastcall widget_item_get_range(s_widget_item *item);

/* Color icon frames start at 1. If the item specifies no frame, the group treats 0 as the first image. */
long __fastcall widget_item_get_color_icon_frame(s_widget_item *item);

/* An invalid frame leaves the current image in place. */
void __fastcall bitmap_widget_set_frame(s_picture_widget_view *widget, short frame_index);

/* The parent skips such an image when it measures its children. */
bool __fastcall bitmap_widget_is_outside_bounds(s_picture_widget_view *widget);

/* Such an image shows by its frame where its row is in the list: 0 has the focus, 1 is before the row with the
   focus and 2 after it. */
bool __fastcall bitmap_widget_has_focus_frames(s_picture_widget_view *widget);

long __fastcall bitmap_widget_is_progress_bar(s_picture_widget_view *widget);

/* Passing null restores the image from the definition. The widget takes the size of the image it shows. */
void __fastcall bitmap_widget_set_bitmap(s_picture_widget_view *widget, s_bitmap_element *bitmap);

/* The first index picks a bitmap tag from the screen. The second picks an image in that tag. */
void __fastcall bitmap_widget_set_screen_bitmap(long index, s_picture_widget_view *widget, long bitmap_index);

/* The parent skips such an emblem when it measures its children. */
bool __fastcall emblem_widget_is_outside_bounds(s_picture_widget_view *widget);

/* Shows the emblem of a player's appearance, in the colors of a team if there is one. Some emblem widgets show
   nothing without a bitmap index. */
void __fastcall emblem_widget_set_appearance(
	s_picture_widget_view *widget, short team_index, short bitmap_index, void const *appearance);

long __fastcall y_menu_friends_list_is_current(s_y_menu_friends_screen_view *screen);

/* The Y menu uses this list for clan members. */
long __fastcall y_menu_clan_list_is_current(s_y_menu_clan_screen_view *screen);

void __fastcall squad_settings_open_game_types(s_controller_reference **controller);
void __fastcall squad_settings_open_levels(s_controller_reference **controller);
void __fastcall squad_settings_open_difficulty(s_controller_reference **controller);
void __fastcall squad_settings_open_privacy(s_controller_reference **controller);

/* The alternate list shows matchmaking playlists. The regular list shows saved playlists. */
void __fastcall playlist_listing_screen_open(long controller_index, bool alternate);

c_ui_screen *__stdcall main_menu_background_screen_load(s_screen_parameters *parameters);

/* The notification channel builds the prompt immediately when the online menu becomes available. */
c_ui_screen *__stdcall online_menu_prompt_screen_load(s_screen_parameters *parameters);

/* The window manager supplies the sender's name and message icon after the notification is built. */
c_ui_screen *__stdcall notification_screen_load(s_screen_parameters *parameters);

c_ui_screen *__stdcall squad_leader_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall live_feedback_dialog_load_player(s_screen_parameters *parameters);

/* The message screen uses this loader to offer feedback choices 8 and 9 about the sender. */
c_ui_screen *__stdcall live_feedback_dialog_load_clan(s_screen_parameters *parameters);

c_ui_screen *__stdcall passcode_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall actions_screen_load_profile(s_screen_parameters *parameters);

/* Channel 3 uses a different screen definition for the same matchmaking list. */
c_ui_screen *__stdcall playlist_listing_screen_load_matchmaking(s_screen_parameters *parameters);

/* Sign-in starts the connection probe on success. The caller waits while this returns true and completion
   is false. A finished probe sets completion and releases its handle. */
bool __fastcall online_logon_update_qos_probe(long task_index, bool *completion);

/* Only the widget matching the player's model is visible. It shows the profile's emblem and all four
   colors without a team override. */
void __fastcall model_widget_show_player(c_ui_model_view *widget, dword const *appearance, long type);

#endif
