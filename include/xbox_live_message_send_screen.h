/* The Xbox Live message screen lets players send requests, invitations and plain messages.
   The list offers text editing and voice recording when the player has voice permission. */

#ifndef XBOX_LIVE_MESSAGE_SEND_SCREEN_H
#define XBOX_LIVE_MESSAGE_SEND_SCREEN_H

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "online_message_entries.h"
#include "layout_checks.h"

/* These fields tell the screen from voice_message_record_screen_load where to store the recording. */
struct s_voice_record_screen_view
{
	byte unknown000[0x61c];
	byte *data;
	long maximum_size;
	dword *size;
	dword *length;
};
CHECK_SIZE(s_voice_record_screen_view, 0x62c);

enum e_message_send_item
{
	_message_send_item_send = 0,
	_message_send_item_edit_text = 1,
	_message_send_item_record_voice = 2,
	k_message_send_item_count
};

/* What the screen sends (c_xbox_live_message_send_list::type). */
enum e_message_send_type
{
	_message_send_friend_request = 1,
	_message_send_clan_invite,
	_message_send_game_invite,
	_message_send_message
};

/* Which list opened the screen (c_xbox_live_message_send_screen::opener). It decides the title. */
enum e_message_send_opener
{
	_message_send_from_player = 0,
	_message_send_from_friends_options,
	_message_send_from_clan_options
};

/* The action list has its virtual table at 0x45c068. */
class c_xbox_live_message_send_list : public c_ui_item_list
{
public:
	c_xbox_live_message_send_list(word user_flags);
	virtual ~c_xbox_live_message_send_list();

	/* Allocates and initializes the outgoing message. */
	virtual void initialize();
	/* The original shares this method with c_legalese_acceptance_list. */
	virtual void *get_item_data() { return items; }
	/* The original shares this method with c_squad_privacy_setting_list. */
	virtual long get_item_count() { return k_message_send_item_count; }
	virtual void bind_item_row(c_ui_widget *widget, long index);

	void handle_item(s_controller_reference **controller, long *item);
	void send(s_controller_reference **controller);
	void open_text_editor(s_controller_reference **controller);
	void set_default_text();

	c_ui_list_entry items[k_message_send_item_count];
	/* An e_message_send_type. Only a plain message requires text or a valid recording. */
	long type;
	s_online_message_block *block;
	word text[0x100];
	/* The clan and friends options lists supply recipients here. Without a list, the sender uses
	   the selected player unless sending to a typed gamertag. */
	XUID const *recipients;
	long recipient_count;
	long task_index;
	/* When set, the typed name from window_manager_get_target_gamertag takes priority. */
	bool to_gamertag;
	byte unknown41d[3];
	c_list_item_handler handler;
};

/* The message screen has its virtual table at 0x45bff8. */
class c_xbox_live_message_send_screen : public c_screen_with_menu
{
public:
	c_xbox_live_message_send_screen(long channel, long window_slot, word user_flags);

	/* Updates the title, text and recording length. After a send attempt it waits for any active task. */
	virtual void update_tree();
	/* Ignores input once the player commits to sending. */
	virtual bool handle_event(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_xbox_live_message_send_list list;
	/* This flag can be set even if no send task starts. */
	bool sent;
	byte unknowna4d[3];
	/* an e_message_send_opener */
	long opener;
};
CHECK_LAYOUT(offsetof(c_xbox_live_message_send_screen, list) + offsetof(c_xbox_live_message_send_list, recipients) == 0xa24);
CHECK_OFFSET(c_xbox_live_message_send_screen, opener, 0xa50);

c_ui_screen *xbox_live_message_send_screen_new(s_screen_parameters *parameters, long type, bool to_gamertag);
void xbox_live_message_send_record_voice(s_controller_reference **controller);

#endif
