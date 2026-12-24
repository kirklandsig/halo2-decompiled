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

/* The window channel calls window_channel_show_notification to show the sender's name and an
   icon for the message type. The screen's virtual table is at 0x45bd40. */
class c_notification_screen : public c_ui_screen
{
public:
	c_notification_screen(long a, long b, word user_flags);

	/* Each update copies the sender's name to the label if the name is present. */
	virtual void v3();

	/* Opening the screen builds its layout and plays the notification sound. */
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	void set_text(const char *string);
	void set_bitmap(short index);

	word text[0x10];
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
	virtual void v2();

	/* Once the read finishes, the menu opens the loading screen or shows an error. */
	virtual void v3();

	/* This list and c_legalese_acceptance_list share one copy of this method in the original. */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void v20(c_ui_widget *widget, long index);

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
	c_campaign_options_dialog(long a, long b, word user_flags);

	/* The description follows the option that has focus. */
	virtual void v3();
	virtual screen_load_proc get_load_proc();

	c_campaign_options_list list;
};

#endif
