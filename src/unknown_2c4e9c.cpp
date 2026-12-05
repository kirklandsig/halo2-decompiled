#include <string.h>
#include "unknown_11c920.h"
#include "globals.h"
#include <xtl.h>
#include <xonline.h>
#include "screen_widgets.h"
#include "unknown_19b510.h"
#include "user_interface_lists.h"
#include "unknown_19b516.h"
#include "unknown_234c64.h"
#include "unknown_120d80.h"
#include "saved_game_storage.h"

// @flags /O1 /Oi /Gr

/* UNKNOWN_2C4E9C.CPP: the small virtual methods of the screens and lists
   built in 0x2c4e00..0x2cb8c0 (the settings, variant, and custom game
   screens). Each class is named by its list's debug name where its
   constructor gives one, else by its retail vtable. */

/* the load procedures (not decompiled yet: stubs in src/stubs/lane_e.cpp) */
c_class_1473c9 *__stdcall function_2b54b2(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c7dc3(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c7e0f(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c8362(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c83a4(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c8858(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c8896(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c8998(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c89a8(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c89b9(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c89ca(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2c8a8f(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2bbacb(s_screen_parameters *parameters);

/* ---- opening screens ---- */

struct s_message;
void function_149f49(s_message *message, word a, dword *id, short b, long c, long d, long e);

/* the screens 0x2c7dc3/0x2c7e0f and 0x2c8362/0x2c83a4 load */
struct s_screen_view_2c83
{
	byte unknown00[0x9b4];
	long value9b4;
	byte unknown9b8[0xc9c - 0x9b8];
	long valuec9c;
};

// Retail's body matches with the standard convention. Enabling the setting
// handler otherwise moves type and a into ECX and EDX and breaks its callers.
// Retail has no literal code or data pointer to this function; its callers
// 0x2b75e8, 0x2bb978 and 0x2c8159 push all four arguments.
// Const parameter references and explicit parameter-address expressions both
// leave the two register arguments in place when the handler is enabled.
// @retail 0x2c83e6 standard
void __stdcall function_2c83e6(long type, long a, long b, word user_flags)
{
	long types[9] = { 0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b, 0x1c, 0x1d, 0x1e };
	s_screen_parameters parameters;
	screen_load_proc load;
	s_screen_view_2c83 *screen;
	long const *type_reference = &type;

	parameters.field_c = 0;
	load = function_2c7dc3;
	for (dword i = 0; i < 9; i++)
	{
		if (*type_reference == types[i])
		{
			load = function_2c7e0f;
			break;
		}
	}
	function_149f49((s_message *)&parameters, 0, 0, user_flags, a, b, (long)load);
	screen = (s_screen_view_2c83 *)parameters.load(&parameters);
	screen->valuec9c = *type_reference;
}

// @retail 0x2c8474
void function_2c8474(long value, long a, long b, word user_flags, bool alternate)
{
	s_screen_parameters parameters;
	s_screen_view_2c83 *screen;
	screen_load_proc load = alternate ? function_2c83a4 : function_2c8362;

	parameters.field_c = 0;
	function_149f49((s_message *)&parameters, 0, 0, user_flags, a, b, (long)load);
	screen = (s_screen_view_2c83 *)parameters.load(&parameters);
	screen->value9b4 = value;
}

/* ---- bit vectors ---- */

// @retail 0x2cb220
void function_2cb220(long count, dword *bits)
{
	memset(bits, 0xff, ((count + 31) >> 5) * 4);
}

// @retail 0x2cb200
void function_2cb200(dword *bits, long small)
{
	long count;

	memset(bits, 0, 8);
	switch (small)
	{
	case 0:
		count = 64;
		break;
	case 1:
		count = 32;
		break;
	default:
		__assume(0);
	}
	function_2cb220(count, bits);
}

/* ---- lists ---- */

// @retail 0x2c4e9c
long c_campaign_level_handles_list::get_item_count()
{
	return 15;
}

// @retail 0x2c55f4
long c_game_engine_variant_category_list::get_item_count()
{
	return 9;
}

// @retail 0x2c6a7d
long c_xbox_live_message_list::get_item_count()
{
	return 14;
}

class c_list_45d078 : public c_class_1474e8
{
public:
	c_list_45d078(word user_flags);

	virtual void v17();
	/* folded with c_legalese_acceptance_list's (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	/* shows the setting's name and its current value */
	virtual void v20(c_class_1a2c81 *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_class_14750b items[12];
	long value688;
	long value68c;
	c_list_item_handler handler;
	bool alternate;
};

// @retail 0x2c7ac7
c_list_45d078::c_list_45d078(word user_flags) :
	c_class_1474e8(user_flags),
	value688(NONE),
	value68c(0),
	handler(this, (list_item_method)&c_list_45d078::handle_item)
{
	alternate = false;
}

/* the item's datum holds the value the screen it opens is loaded with */
struct s_list_45d078_datum
{
	byte unknown00[4];
	long *value;
};

// @retail 0x2c7d86
void c_list_45d078::handle_item(s_controller_reference **controller, long *item)
{
	s_list_45d078_datum *datum = (s_list_45d078_datum *)record_pool_lookup(data, *item);

	if (datum && datum->value)
	{
		function_2c8474(*datum->value, 3, 4, user_flags, alternate);
	}
}

/* the tag references a category's options are read from (the list
   game_variant_settings_find_category finds by its id) */
struct s_option_reference
{
	long group;
	long index;
};

struct s_option_reference_list
{
	long id;
	byte unknown04[4];
	long count;
	s_option_reference *references;
};

struct s_game_variant_setting_category;
s_game_variant_setting_category *game_variant_settings_find_category(long category_id);

/* one item per option of the category: each holds its option's tag */
// @retail 0x2c7b7d
void c_list_45d078::v17()
{
	value68c = (long)(s_option_reference_list *)game_variant_settings_find_category(value688);
	if (value68c && ((s_option_reference_list *)value68c)->count > 0)
	{
		data = user_interface_data_new("variant category options list", ((s_option_reference_list *)value68c)->count, 8);
		function_16b790(data);
		for (long i = 0; i < data->maximum_count; i++)
		{
			s_option_reference *reference = &((s_option_reference_list *)value68c)->references[i];
			long *value = 0;
			s_list_45d078_datum *datum = &((s_list_45d078_datum *)data->data)[record_pool_allocate(data) & 0xffff];

			if (reference->index != NONE)
			{
				value = (long *)g_4e3b44[reference->index & 0xffff].data;
			}
			datum->value = value;
		}
		delegate_register(&item_handlers, &handler);
	}
	else
	{
		data = user_interface_data_new("EMPTY variant category options list", 1, 8);
		function_16b790(data);
		((s_list_45d078_datum *)data->data)[record_pool_allocate(data) & 0xffff].value = 0;
	}
	((c_widget *)this)->c_widget::v1();
}

// @retail 0x2c7b29 deleting c_list_45d078
// @retail 0x2c7b47 destructor c_list_45d078

// @retail 0x2c7a9b
long c_list_45d078::get_item_count()
{
	return 12;
}

/* ---- screens ---- */

#pragma pack(push, 4)
struct s_clan_task_target
{
	unsigned __int64 xuid;
	long unknown8;
};
#pragma pack(pop)

/* a message as the screen keeps it (online_message_entries.h's s_entry) */
#pragma pack(push, 4)
struct s_online_message_view
{
	s_clan_task_target xuid;
	byte unknown0c[0x1c - 0x0c];
	union
	{
		dword flags;
		struct
		{
			dword unknown_bits0 : 10;
			dword flag10 : 1;
			dword flag11 : 1;
			dword flag12 : 1;
			dword flag13 : 1;
			dword flag14 : 1;
			dword flag15 : 1;
			dword flag16 : 1;
		} flag_bits;
	};
	dword message_id;
	dword title_id;
	union
	{
		s_clan_task_target sender;
		struct
		{
			byte unknown28[8];
			FILETIME sent_time;
		} times;
	};
	byte unknown38[0x40 - 0x38];
};
#pragma pack(pop)

/* the xbox live message display screen (vtable 0x45cf98) */
class c_xbox_live_message_display_screen : public c_screen_with_menu
{
public:
	c_xbox_live_message_display_screen(long a, long b, word user_flags);

	/* stops the voice mail and the online tasks */
	virtual void v2();
	/* shows the message once its details are read, or opens the screen
	   the message list goes back to */
	virtual void v3();
	/* reads the user's messages, sorts them and shows the first */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	/* reads the message's details when their task is done, and shows them */
	void update_details();
	void read_details();
	/* checks the voice attachment once its download is done */
	void update_attachment();
	void play_voice_mail(long controller_index);
	/* shows the next message the screen's mode lists, or marks the screen to
	   go back when none is left */
	void show_next_message();

	c_xbox_live_message_list list;
	long value_db8;
	byte unknowndbc[4];
	s_online_message_view messages[0x7d];
	long message_count;
	long value2d04;
	long task_2d08;
	long task_2d0c;
	word message_text[0x400];
	long value3510;
	byte attachment[0x499a];
	byte unknown7eae[2];
	dword voice_mail_length;
	bool value7eb4;
	word value7eb6;
	dword voice_mail_duration;
	byte unknown7ebc[4];
	unsigned __int64 value7ec0;
	long voice_port_mode;
	bool value7ecc;
};

void voice_mail_stop(long port);
void voice_set_port_mode(long port, long mode);
void function_6b640(long task_index);

/* the list waiting for a dialog's answer */
c_xbox_live_message_list *g_51ecd4;

// @retail 0x2c6aa5
c_xbox_live_message_list::c_xbox_live_message_list(word user_flags) :
	c_class_1474e8(user_flags),
	message(0),
	handler(this, (list_item_method)&c_xbox_live_message_list::handle_item)
{
	data = user_interface_data_new("xbox live message list", 14, 4);
	function_16b790(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6a3a
c_xbox_live_message_list::~c_xbox_live_message_list()
{
	g_51ecd4 = 0;
}

// @retail 0x2c6a81 deleting c_xbox_live_message_list

// @retail 0x2c6dd8
void c_xbox_live_message_list::v20(c_class_1a2c81 *item, long unused)
{
	s_list_item_text table[14];

	table[0].item = 0;
	table[0].string_handle = 0x150002b5;
	table[1].item = 1;
	table[1].string_handle = 0x160002b6;
	table[2].item = 2;
	table[2].string_handle = 0x200002b7;
	table[3].item = 3;
	table[3].string_handle = 0x130002bb;
	table[4].item = 4;
	table[4].string_handle = 0x140002bc;
	table[5].item = 5;
	table[5].string_handle = 0x1e0002bd;
	table[6].item = 6;
	table[6].string_handle = 0x120002b0;
	table[7].item = 7;
	table[7].string_handle = 0x130002b1;
	table[8].item = 8;
	table[8].string_handle = 0x130002b2;
	table[9].item = 9;
	table[9].string_handle = 0x140002b3;
	table[10].item = 10;
	table[10].string_handle = 0xc0002e4;
	table[11].item = 12;
	table[11].string_handle = 0xe0002e5;
	table[12].item = 13;
	table[12].string_handle = 0xd0002ac;
	table[13].item = 11;
	table[13].string_handle = 0x100002ad;
	function_24c75c(this, item, table, 0, 14);
}

bool function_19acc6(XUID const *xuid);
bool online_title_is_this_title(DWORD title_id);

// @retail 0x2c6b65
void c_xbox_live_message_list::set_message(s_online_message_view *message)
{
	bool item0 = false;
	bool item1 = false;
	bool item2 = false;
	bool item3 = false;
	bool item4 = false;
	bool item5 = false;
	bool item6 = false;
	bool item7 = false;
	bool item11 = false;
	bool item12;

	this->message = message;
	record_pool_release_all(data);
	if (this->message)
	{
		bool not_in_session = !function_19acc6((XUID const *)&message->xuid);
		bool other_title;

		if (TEST_FIELD_BIT(this->message->flag_bits.flag10))
		{
			item2 = true;
			item1 = true;
			item0 = true;
		}
		else if (TEST_FIELD_BIT(this->message->flag_bits.flag11))
		{
			item6 = not_in_session;
			item7 = true;
		}
		else if (TEST_FIELD_BIT(this->message->flag_bits.flag12))
		{
			item5 = true;
			item4 = true;
			item3 = true;
		}
		else
		{
			if (!TEST_FIELD_BIT(this->message->flag_bits.flag13) &&
				!TEST_FIELD_BIT(this->message->flag_bits.flag14) &&
				!TEST_FIELD_BIT(this->message->flag_bits.flag15) &&
				TEST_FIELD_BIT(this->message->flag_bits.flag16))
			{
				item11 = true;
			}
		}
		item12 = !item0 && !item7 && !item3;
		other_title = !online_title_is_this_title(this->message->title_id);
		if (item0)
			list_item_add(this, 0);
		if (item1)
			list_item_add(this, 1);
		if (item2)
			list_item_add(this, 2);
		if (item3)
			list_item_add(this, 3);
		if (item4)
			list_item_add(this, 4);
		if (item5)
			list_item_add(this, 5);
		if (item6)
			list_item_add(this, other_title ? 6 : 8);
		if (item7)
			list_item_add(this, other_title ? 7 : 9);
		list_item_add(this, 10);
		if (item11)
			list_item_add(this, 11);
		if (item12)
			list_item_add(this, 12);
		list_item_add(this, 13);
	}
	function_24c0c4((c_widget *)this);
	v7(child);
}

void online_message_delete(unsigned long controller_index, unsigned long message_id, bool block_sender);
void function_238e42(long controller_index, long type);
void function_239197(long controller_index);
void function_2391e2(long controller_index);

/* replies to the message, then deletes it */
// @retail 0x2c6ea7
void __stdcall function_2c6ea7(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	function_238e42((*controller)->controller_index, 4);
	online_message_delete((*controller)->controller_index, list->message->message_id, false);
}

/* declines the friend request */
// @retail 0x2c6fe5
void function_2c6fe5(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	c_class_1473c9 *screen = list->get_screen();

	function_239197((*controller)->controller_index);
	screen->start_animation(3);
}

/* blocks the sender, once the user confirms */
// @retail 0x2c7008
bool __stdcall function_2c7008(long controller_index)
{
	function_2391e2(controller_index);
	if (g_51ecd4)
	{
		g_51ecd4->get_screen()->start_animation(3);
	}
	return true;
}

// @retail 0x2c702e
void function_2c702e(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	g_51ecd4 = list;
	dialog_choice_show(1, 0xa4, 4, 1 << (*controller)->controller_index, function_2c7008, 0, 0);
}


extern s_clan_task_target g_54e420;
void __stdcall function_23933a(long controller_index);
void __stdcall function_239374(long controller_index);

/* accepts the clan invitation */
// @retail 0x2c7089
void function_2c7089(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	c_class_1473c9 *screen = list->get_screen();
	s_online_message_view *message = list->message;

	g_54e420 = message->sender;
	function_23933a((*controller)->controller_index);
	screen->start_animation(3);
}

// @retail 0x2c70c1
bool __stdcall function_2c70c1(long controller_index)
{
	function_239374(controller_index);
	if (g_51ecd4)
	{
		g_51ecd4->get_screen()->start_animation(3);
	}
	return true;
}

/* declines the clan invitation, once the user confirms */
// @retail 0x2c70e7
void function_2c70e7(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	g_51ecd4 = list;
	s_online_message_view *message = list->message;

	g_54e420 = message->sender;
	dialog_choice_show(1, 0xa4, 4, 1 << (*controller)->controller_index, function_2c70c1, 0, 0);
}

// @retail 0x2b54b2
c_class_1473c9 *__stdcall function_2b54b2(s_screen_parameters *parameters)
{
	c_xbox_live_message_display_screen *screen = new c_xbox_live_message_display_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->m6c = true;
		screen->function_147f6d(parameters);
	}
	return screen;
}

// @retail 0x2c7224
c_xbox_live_message_display_screen::c_xbox_live_message_display_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xd3, a, b, user_flags, &list),
	list(user_flags)
{
	task_2d08 = NONE;
	task_2d0c = NONE;
	value_db8 = 0;
	value2d04 = 0;
	value3510 = 0;
	voice_mail_length = 0;
	value7eb4 = false;
	value7eb6 = 0;
	voice_mail_duration = 0;
	value7ec0 = 0;
	voice_port_mode = 0;
	value7ecc = false;
	message_text[0] = 0;
	message_count = 0x7d;
}

// @retail 0x2c72bd deleting c_xbox_live_message_display_screen
// @retail 0x2c72db destructor c_xbox_live_message_display_screen

// @retail 0x2c73ac
void c_xbox_live_message_display_screen::v2()
{
	if (voice_mail_length > 0)
	{
		voice_mail_stop(get_controller_index());
	}
	voice_set_port_mode(get_controller_index(), voice_port_mode);
	if (task_2d0c != NONE)
	{
		function_6b640(task_2d0c);
		task_2d0c = NONE;
	}
	if (task_2d08 != NONE)
	{
		function_6b640(task_2d08);
		task_2d08 = NONE;
	}
	c_class_1a2c81::v2();
}

// @retail 0x2c6a9f
screen_load_proc c_xbox_live_message_display_screen::get_load_proc()
{
	return function_2b54b2;
}

long online_task_poll(long task_index);
bool online_message_details_get_property(long task_index, long property, void *buffer, DWORD size, bool *too_small, DWORD *required_size);
long online_message_download_attachment(long details_task_index, long property, void *buffer, DWORD size);
bool online_message_download_get_results(long task_index, DWORD *received_size, BYTE **data, DWORD *total_size);
bool online_title_is_this_title(DWORD title_id);
bool function_1906da(long index);
void parse_replace_missing_characters(word *string, long count);
void function_253bc9(c_text_widget_458940 *widget, long subtitle_type);
bool screen_lower_channel_window_in_use(c_class_1473c9 *screen);
void voice_play_voice_mail(long port, const long *data, long size);
void function_236299(long sound);
c_class_1473c9 *__stdcall function_2b7152(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b7162(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b7173(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b7184(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b7195(s_screen_parameters *parameters);

/* the time the shown message was sent */
SYSTEMTIME g_54e7ce;

// @retail 0x2c74f9
void c_xbox_live_message_display_screen::update_details()
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)find_child(6, 3, false);
	c_text_widget_45a5e0 *time_text = (c_text_widget_45a5e0 *)find_child(6, 2, false);
	c_text_widget_45a5e0 *voice_text = (c_text_widget_45a5e0 *)find_child(6, 5, false);

	read_details();
	if (text)
	{
		if (message_text[0] == 0)
		{
			s_online_message_view *message = list.message;

			if (TEST_FIELD_BIT(message->flag_bits.flag11))
			{
				if (!online_title_is_this_title(message->title_id))
				{
					text->function_253b1a(0x110002db);
				}
				else
				{
					text->function_253b1a(0x120002da);
				}
			}
			else if (TEST_FIELD_BIT(message->flag_bits.flag10))
			{
				text->function_253b1a(0x130002dc);
			}
			else if (TEST_FIELD_BIT(message->flag_bits.flag12))
			{
				text->function_253b1a(0x110002dd);
			}
			else
			{
				text->function_253b1a(0x140002de);
			}
		}
		else
		{
			text->function_22f52e()->set_text(message_text);
		}
	}
	if (time_text)
	{
		s_online_message_view *message = list.message;
		FILETIME local_time;
		SYSTEMTIME system_time;

		if (FileTimeToLocalFileTime(&message->times.sent_time, &local_time) &&
			FileTimeToSystemTime(&local_time, &system_time))
		{
			g_54e7ce = system_time;
			if (system_time.wHour < 12)
			{
				time_text->function_253b1a(0x70002df);
			}
			else
			{
				time_text->function_253b1a(0x70002e0);
			}
		}
	}
	if (voice_text)
	{
		if (value7eb4)
		{
			voice_text->value6e = true;
			if (voice_mail_duration > 0)
			{
				voice_text->function_253b1a(0x120002e1);
			}
			else
			{
				voice_text->function_253b1a(0x110002e2);
			}
		}
		else
		{
			voice_text->value6e = false;
		}
	}
	if (value7eb4 && voice_mail_duration > 0)
	{
		subtitle.function_253b1a(0xb0002e3);
	}
	else
	{
		function_253bc9(&subtitle, 1);
	}
}

__forceinline void c_xbox_live_message_display_screen::read_details()
{
	if (task_2d08 != NONE)
	{
		switch (online_task_poll(task_2d08))
		{
		case 0:
			return;
		case 1:
			return;
		case 2:
		{
			bool too_small = false;
			DWORD required_size;

			if (function_1906da(get_controller_index()) &&
				online_message_details_get_property(task_2d08, 3, message_text, sizeof(message_text), &too_small, &required_size))
			{
				parse_replace_missing_characters(message_text, 0x400);
				if (online_message_details_get_property(task_2d08, 4, &value3510, sizeof(value3510), &too_small, &required_size))
				{
					XGetLanguage();
				}
			}
			voice_mail_length = 0;
			value7eb6 = 0;
			voice_mail_duration = 0;
			if (!function_1906da(get_controller_index()))
			{
				value7eb4 = true;
			}
			else if (online_message_details_get_property(task_2d08, 1, &value7eb6, sizeof(value7eb6), &too_small, &required_size) &&
				value7eb6 == 1 &&
				online_message_details_get_property(task_2d08, 2, &voice_mail_duration, sizeof(voice_mail_duration), &too_small, &required_size))
			{
				if (online_message_details_get_property(task_2d08, 0, attachment, sizeof(attachment), &too_small, &required_size) || too_small)
				{
					value7eb4 = true;
					if (too_small)
					{
						task_2d0c = online_message_download_attachment(task_2d08, 0, attachment, sizeof(attachment));
					}
				}
			}
			value7ec0 = 0;
			online_message_details_get_property(task_2d08, 5, &value7ec0, 8, &too_small, &required_size);
		}
		}
		function_6b640(task_2d08);
		task_2d08 = NONE;
	}
}

// @retail 0x2c77fe
void c_xbox_live_message_display_screen::update_attachment()
{
	if (task_2d0c != NONE)
	{
		switch (online_task_poll(task_2d0c))
		{
		case 0:
			return;
		case 1:
			return;
		case 2:
		{
			BYTE *data;
			DWORD total_size;
			bool success = online_message_download_get_results(task_2d0c, &voice_mail_length, &data, &total_size);

			if (success)
			{
				if (voice_mail_length == total_size)
				{
					play_voice_mail(get_controller_index());
				}
				else
				{
					success = false;
				}
			}
			if (!success)
			{
				voice_mail_length = 0;
				value7eb6 = 0;
				voice_mail_duration = 0;
			}
		}
		}
		function_6b640(task_2d0c);
		task_2d0c = NONE;
	}
}

// @retail 0x2c7a6a
void c_xbox_live_message_display_screen::play_voice_mail(long controller_index)
{
	voice_mail_stop(controller_index);
	if (voice_mail_length > 0)
	{
		voice_play_voice_mail(controller_index, (const long *)attachment, voice_mail_length);
	}
	else
	{
		function_236299(2);
	}
}

bool xuid_equal(XUID const *a, XUID const *b, bool compare_guest_number);
long online_message_details(DWORD controller_index, const s_entry *entry);
void function_14887e(s_screen_settings_54dc6c *settings);

/* the settings function_14887e copies out: the mode, then the user's xuid */
struct s_screen_settings_view
{
	long mode;
	dword xuid[2];
	byte unknown0c[0x78 - 0x0c];
};

// @retail 0x2c788a
void c_xbox_live_message_display_screen::show_next_message()
{
	s_screen_settings_view settings;

	function_14887e((s_screen_settings_54dc6c *)&settings);
	/* both settings modes keep the viewer's xuid in the same place */
	XUID const *self_xuid;
	switch (settings.mode)
	{
	case 1:
		self_xuid = (XUID const *)settings.xuid;
		break;
	case 2:
		self_xuid = (XUID const *)settings.xuid;
		break;
	default:
		__assume(0);
	}
	message_text[0] = 0;
	value3510 = 0;
	voice_mail_length = 0;
	value7eb6 = 0;
	voice_mail_duration = 0;
	value7eb4 = false;
	if (value2d04 < message_count) do
	{
		c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)find_child(6, 0, false);
		long controller_index = get_controller_index();
		s_online_message_view *message = &messages[value2d04];
		XUID const *xuid = NULL;
		byte other_title;

		if (message)
			xuid = (XUID const *)&message->xuid;
		if (task_2d08 != NONE)
		{
			function_6b640(task_2d08);
			task_2d08 = NONE;
		}
		if (task_2d0c != NONE)
		{
			function_6b640(task_2d0c);
			task_2d0c = NONE;
		}
		other_title = !online_title_is_this_title(message->title_id);
		if (xuid_equal(xuid, self_xuid, false) &&
			(!TEST_FIELD_BIT(message->flag_bits.flag10) || value_db8 == 1) &&
			(!TEST_FIELD_BIT(message->flag_bits.flag12) || value_db8 == 2))
		{
			if (text)
			{
				long string_handle;

				if (TEST_FIELD_BIT(message->flag_bits.flag10))
					string_handle = 0x1d0002cc;
				else if (TEST_FIELD_BIT(message->flag_bits.flag11))
				{
					string_handle = 0x1b0002ce;
					if (other_title)
						string_handle = 0x1a0002cd;
				}
				else if (TEST_FIELD_BIT(message->flag_bits.flag12))
					string_handle = 0x1b0002d1;
				else if (TEST_FIELD_BIT(message->flag_bits.flag13))
					string_handle = 0x220002d2;
				else if (TEST_FIELD_BIT(message->flag_bits.flag14))
					string_handle = 0x180002d3;
				else if (TEST_FIELD_BIT(message->flag_bits.flag15))
					string_handle = 0x150002d4;
				else
					string_handle = TEST_FIELD_BIT(message->flag_bits.flag16) ? 0x140002d5 : 0x160002d8;
				text->function_253b1a(string_handle);
			}
			task_2d08 = online_message_details(controller_index, (const s_entry *)message);
			list.set_message(message);
			value2d04++;
			return;
		}
		value2d04++;
	} while (value2d04 < message_count);
	value7ecc = true;
}

/* shows the next message, after the list's item was handled */
// @retail 0x2c7215
void function_2c7215(c_xbox_live_message_list *list)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->show_next_message();
}

void function_23914b(long controller_index);
void function_239292(long controller_index);

// @retail 0x2c6fcf
void function_2c6fcf(s_controller_reference **controller, c_xbox_live_message_list *list)
{
	function_23914b((*controller)->controller_index);
	function_2c7215(list);
}

// @retail 0x2c705c
void function_2c705c(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	s_online_message_view *message = list->message;

	g_54e420 = message->sender;
	function_239292((*controller)->controller_index);
	function_2c7215(list);
}

void __stdcall function_238f3f(long controller_index, void *message, unsigned __int64 value);
void __stdcall function_23902b(void *message, long controller_index, unsigned __int64 value);
void function_238f11(long controller_index);

/* answers the game invitation in the message */
// @retail 0x2c7142
void function_2c7142(c_xbox_live_message_list *list, long controller_index)
{
	c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)list->get_screen();

	function_238f3f(controller_index, list->message, screen->value7ec0);
}

// @retail 0x2c712a
bool __stdcall function_2c712a(long controller_index)
{
	if (g_51ecd4)
	{
		function_2c7142(g_51ecd4, controller_index);
	}
	return true;
}

/* accepts the game invitation, once the user confirms when a game is on */
// @retail 0x2c7165
void function_2c7165(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	if (g_4e6948->state == 1)
	{
		g_51ecd4 = list;
		dialog_choice_show(1, 9, 4, 1 << (*controller)->controller_index, function_2c712a, 0, 0);
	}
	else
	{
		function_2c7142(list, (*controller)->controller_index);
	}
}

/* declines what the message asks, by its kind, then shows the next message */
// @retail 0x2c71a0
void function_2c71a0(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	long controller_index = list->get_controller_index();
	s_online_message_view *message = list->message;

	if (TEST_FIELD_BIT(message->flag_bits.flag11))
	{
		c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)list->get_screen();

		function_23902b(message, (*controller)->controller_index, screen->value7ec0);
	}
	else if (TEST_FIELD_BIT(message->flag_bits.flag12))
	{
		function_23933a((*controller)->controller_index);
	}
	else if (TEST_FIELD_BIT(message->flag_bits.flag10))
	{
		function_239197(controller_index);
	}
	else
	{
		online_message_delete(controller_index, message->message_id, false);
	}
	function_2c7215(list);
}

/* plays the voice mail again */
// @retail 0x2c6fbc
void function_2c6fbc(c_xbox_live_message_list *list, s_controller_reference **controller)
{
	((c_xbox_live_message_display_screen *)list->get_screen())->play_voice_mail((*controller)->controller_index);
}

// @retail 0x2c6b20
bool c_xbox_live_message_list::v10(s_widget_event *event)
{
	c_xbox_live_message_display_screen *screen = (c_xbox_live_message_display_screen *)get_screen();
	bool handled = false;

	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
			if (screen)
			{
				handled = true;
				screen->value7ecc = handled;
			}
			break;
		case 2:
			function_2c6fbc(this, (s_controller_reference **)&event);
			handled = true;
			break;
		}
	}
	if (!handled)
	{
		handled = ((c_widget *)this)->c_widget::v18((s_event *)event);
	}
	return handled;
}

// @retail 0x2c7410
void c_xbox_live_message_display_screen::v3()
{
	c_class_2b01eb *meter = (c_class_2b01eb *)find_child(8, 6, false);

	if (meter)
	{
		meter->value84 = (real)voice_mail_duration * (1.0f / 15000.0f);
	}
	if (!value7ecc && list.message)
	{
		update_details();
		update_attachment();
	}
	else if (!screen_lower_channel_window_in_use(this))
	{
		s_screen_parameters parameters;

		parameters.field_c = 0;
		function_149f49((s_message *)&parameters, 0, 0, (word)(1 << get_controller_index()), 3, 4, (long)function_2b7152);
		switch (value_db8)
		{
		case 0:
			parameters.load = function_2b7184;
			break;
		case 1:
			parameters.load = function_2b7162;
			break;
		case 2:
			parameters.load = function_2b7173;
			break;
		case 3:
			parameters.load = function_2b7184;
			break;
		case 4:
			parameters.load = function_2b7195;
			break;
		}
		parameters.load(&parameters);
		start_animation(3);
		value7ecc = false;
	}
	c_class_1a2c81::v3();
}

/* friend requests first, then the older messages first */
// @retail 0x2c72f0
bool __stdcall message_compare(const void *a, const void *b, const void *context)
{
	s_online_message_view const *message_a = (s_online_message_view const *)a;
	s_online_message_view const *message_b = (s_online_message_view const *)b;
	bool result = false;

	if (TEST_FIELD_BIT(message_b->flag_bits.flag11) && !TEST_FIELD_BIT(message_a->flag_bits.flag11))
	{
		result = true;
	}
	else if (TEST_FIELD_BIT(message_a->flag_bits.flag11) && !TEST_FIELD_BIT(message_b->flag_bits.flag11))
	{
		result = false;
	}
	else if (message_a->times.sent_time.dwHighDateTime < message_b->times.sent_time.dwHighDateTime ||
		(message_a->times.sent_time.dwHighDateTime == message_b->times.sent_time.dwHighDateTime &&
		message_a->times.sent_time.dwLowDateTime < message_b->times.sent_time.dwLowDateTime))
	{
		result = true;
	}
	return result;
}

void __stdcall online_messages_enumerate(DWORD controller_index, s_entry *entries, long *count);
typedef bool (__stdcall *t_compare_function)(const void *, const void *, const void *);
void function_13da70(void *elements, unsigned long count, unsigned long element_size, t_compare_function compare, const void *context);
long voice_get_port_mode(long port);

// @retail 0x2c7346
void c_xbox_live_message_display_screen::v19()
{
	online_messages_enumerate(get_controller_index(), (s_entry *)messages, &message_count);
	function_13da70(messages, message_count, sizeof(s_online_message_view), message_compare, 0);
	show_next_message();
	c_class_1473c9::v19();
	voice_port_mode = voice_get_port_mode(get_controller_index());
	voice_set_port_mode(get_controller_index(), 3);
}

// @retail 0x2c6ecf
void c_xbox_live_message_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		switch (((s_list_item_datum *)data->data)[*item & 0xffff].item)
		{
		case 0:
			function_2c6fcf(controller, this);
			break;
		case 1:
			function_2c6fe5(this, controller);
			break;
		case 2:
			function_2c702e(this, controller);
			break;
		case 3:
			function_2c705c(this, controller);
			break;
		case 4:
			function_2c7089(this, controller);
			break;
		case 5:
			function_2c70e7(this, controller);
			break;
		case 6:
			function_2c7165(this, controller);
			break;
		case 8:
			function_2c7165(this, controller);
			break;
		case 10:
			function_2c7215(this);
			break;
		case 7:
			function_2c71a0(this, controller);
			break;
		case 9:
			function_2c71a0(this, controller);
			break;
		case 12:
			function_2c71a0(this, controller);
			break;
		case 13:
			function_238f11((*controller)->controller_index);
			break;
		case 11:
			function_2c6ea7(this, controller);
			break;
		}
	}
}

/* the screen of the list of 0x45d078 (vtable 0x45d140): its screen id is
   set by the create function */
class c_screen_45d140 : public c_screen_with_menu
{
public:
	c_screen_45d140(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual screen_load_proc get_load_proc();

	c_list_45d078 list;
};

// @retail 0x2c7dc3
c_class_1473c9 *__stdcall function_2c7dc3(s_screen_parameters *parameters)
{
	c_screen_45d140 *screen = new c_screen_45d140(parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->screen_id = 0xdd;
	screen->list.alternate = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2c7e0f
c_class_1473c9 *__stdcall function_2c7e0f(s_screen_parameters *parameters)
{
	c_screen_45d140 *screen = new c_screen_45d140(parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->screen_id = 0xde;
	screen->list.alternate = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2c7e5b
c_screen_45d140::c_screen_45d140(long a, long b, word user_flags) :
	c_screen_with_menu(NONE, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2c7e8d deleting c_screen_45d140
// @retail 0x2c7eab destructor c_screen_45d140

// @retail 0x2c7ec0
bool c_screen_45d140::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			if (list.alternate)
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				function_149f49((s_message *)&parameters, 0, 0, 1 << event->controller_index, 3, 4, (long)function_2bbacb);
				parameters.load(&parameters);
			}
			break;
		}
	}
	return c_class_1473c9::v10(event);
}

// @retail 0x2c7a9f
screen_load_proc c_screen_45d140::get_load_proc()
{
	return list.alternate ? function_2c7e0f : function_2c7dc3;
}

/* ---- the variant parameter setting screen (vtable 0x45d0d0): the values
   one setting of the variant can take ---- */

void function_1a0180(long tag_index, long string_handle, word *buffer);
struct s_game_variant_setting_definition;
s_game_variant_setting_definition *game_variant_settings_find_setting(long setting_index);
struct s_game_variant_setting_option;
s_game_variant_setting_option *game_variant_setting_find_option(s_game_variant_setting_definition *setting, long value);
long function_2374f0(void *base, long index);
void function_2373be(long index, void *base, long value);
bool __stdcall function_19a728(s_game_variant *variant);
byte *network_session_interface_get_data_4db0(void);

struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

bool function_2b2327(s_list_item_iterator *iterator);

/* a value a setting can take */
struct s_variant_setting_option
{
	byte unknown00[4];
	long value;
	long string_handle;
};

/* a setting of the variant (a block of the user interface globals tag):
   the field it edits, its strings and its values */
struct s_variant_setting_definition
{
	long field_index;
	byte unknown04[8];
	long string_list_index;
	long name_string_id;
	long title_string_id;
	long description_string_id;
	long option_count;
	s_variant_setting_option *options;
};

/* the item's datum: the value it stands for */
struct s_variant_setting_datum
{
	byte unknown00[4];
	s_variant_setting_option *option;
};

/* the variant being edited, or (alternate) a copy of the session's */
static __forceinline s_game_variant *variant_settings_get_variant(bool alternate, s_game_variant *buffer)
{
	s_game_variant *variant = alternate ? buffer : &g_54e4a0;

	if (alternate)
	{
		byte *data = network_session_interface_get_data_4db0();

		if (data)
		{
			memcpy(variant, data, sizeof(s_game_variant));
		}
		else
		{
			variant = 0;
		}
	}
	return variant;
}

/* "variant parameter setting list" (vtable 0x45d020) */
class c_variant_parameter_setting_list : public c_class_1474e8
{
public:
	c_variant_parameter_setting_list(word user_flags);

	/* builds the items from the setting's values */
	virtual void v17();
	/* folded with c_legalese_acceptance_list's (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	/* folded with c_list_45af88's */
	virtual long get_item_count() { return 6; }
	virtual void v20(c_class_1a2c81 *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);
	/* focuses the item of the setting's current value */
	void select_current_value();

	c_class_14750b items[6];
	c_list_item_handler handler;
	long setting_index;
	s_variant_setting_definition *definition;
	bool alternate;
};

class c_variant_parameter_setting_screen : public c_screen_with_menu
{
public:
	c_variant_parameter_setting_screen(long a, long b, word user_flags);

	/* shows the setting's title and description */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_variant_parameter_setting_list list;
};

// @retail 0x2c7c56
void c_list_45d078::v20(c_class_1a2c81 *item, long unused)
{
	long datum_index = widget_item(item)->value70;

	if (datum_index != NONE)
	{
		s_list_45d078_datum *datum = (s_list_45d078_datum *)record_pool_lookup(data, datum_index);
		c_class_1a2c81 *name_text = item->find_child(6, 0, false);
		c_class_1a2c81 *value_text = item->find_child(6, 1, false);

		if (datum && datum->value && ((s_variant_setting_definition *)datum->value)->string_list_index != NONE)
		{
			if (name_text)
			{
				s_variant_setting_definition *definition = (s_variant_setting_definition *)datum->value;
				word name[0x100];

				name[0] = 0;
				function_1a0180(definition->string_list_index, definition->name_string_id, name);
				name_text->function_22f52e()->set_text(name);
			}
			if (value_text)
			{
				s_game_variant buffer;
				s_game_variant *variant = variant_settings_get_variant(alternate, &buffer);
				long value = function_2374f0(variant, *datum->value);
				s_variant_setting_definition *definition = (s_variant_setting_definition *)datum->value;
				s_variant_setting_option *option = (s_variant_setting_option *)game_variant_setting_find_option((s_game_variant_setting_definition *)definition, value);
				word text[0x100];

				text[0] = 0;
				if (option)
				{
					function_1a0180(definition->string_list_index, option->string_handle, text);
				}
				value_text->function_22f52e()->set_text(text);
			}
		}
	}
}

// @retail 0x2c7f1d
c_variant_parameter_setting_list::c_variant_parameter_setting_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_variant_parameter_setting_list::handle_item)
{
	setting_index = NONE;
	definition = 0;
	alternate = false;
}

// @retail 0x2c7f7f
void c_variant_parameter_setting_list::v17()
{
	definition = (s_variant_setting_definition *)game_variant_settings_find_setting(setting_index);
	if (definition && definition->option_count > 0)
	{
		data = user_interface_data_new("variant parameter setting list", definition->option_count, 8);
		function_16b790(data);
		for (long i = 0; i < data->maximum_count; i++)
		{
			s_variant_setting_option *option = &definition->options[i];

			((s_variant_setting_datum *)data->data)[record_pool_allocate(data) & 0xffff].option = option;
		}
		delegate_register(&item_handlers, &handler);
	}
	else
	{
		data = user_interface_data_new("EMPTY variant parameter setting list", 1, 8);
		function_16b790(data);
		((s_variant_setting_datum *)data->data)[record_pool_allocate(data) & 0xffff].option = 0;
	}
	((c_widget *)this)->c_widget::v1();
}

// @retail 0x2c803b
void c_variant_parameter_setting_list::v20(c_class_1a2c81 *item, long unused)
{
	long datum_index = widget_item(item)->value70;

	if (datum_index != NONE)
	{
		s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, datum_index);
		c_class_1a2c81 *text = item->find_child(6, 0, false);

		if (definition && definition->string_list_index != NONE && datum && text && datum->option)
		{
			word buffer[0x100];

			buffer[0] = 0;
			function_1a0180(definition->string_list_index, datum->option->string_handle, buffer);
			text->function_22f52e()->set_text(buffer);
		}
	}
}

// @retail 0x2c80c6
void c_variant_parameter_setting_list::select_current_value()
{
	s_game_variant buffer;
	s_game_variant *variant = variant_settings_get_variant(alternate, &buffer);

	if (variant)
	{
		long value = function_2374f0(variant, setting_index);
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (function_2b2327(&iterator))
		{
			s_variant_setting_option *option = ((s_variant_setting_datum *)iterator.item)->option;

			if (option && option->value == value)
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* opens the settings of the game engine (unknown_2bb295.cpp's
   0x2bb978 does the same) */
static __forceinline void open_game_engine_settings(long field_xcb8724, s_controller_reference **controller)
{
	long type;

	switch (field_xcb8724)
	{
	case 1:
		type = 0x16;
		break;
	case 2:
		type = 0x17;
		break;
	case 3:
		type = 0x18;
		break;
	case 4:
		type = 0x19;
		break;
	case 7:
		type = 0x1c;
		break;
	case 8:
		type = 0x1d;
		break;
	case 9:
		type = 0x1e;
		break;
	default:
		return;
	}
	function_2c83e6(type, 3, 4, 1 << (*controller)->controller_index);
}

// @retail 0x2c8159
void c_variant_parameter_setting_list::handle_item(s_controller_reference **controller, long *item)
{
	s_variant_setting_datum *datum = (s_variant_setting_datum *)record_pool_lookup(data, *item);

	if (datum && datum->option)
	{
		s_game_variant buffer;
		s_game_variant *variant = variant_settings_get_variant(alternate, &buffer);

		if (variant)
		{
			function_2373be(setting_index, variant, datum->option->value);
			if (alternate)
			{
				function_19a728(variant);
				open_game_engine_settings(variant->field_xcb8724, controller);
			}
		}
	}
	get_screen()->start_animation(3);
}

// @retail 0x2c8252
c_variant_parameter_setting_screen::c_variant_parameter_setting_screen(long a, long b, word user_flags) :
	c_screen_with_menu(0xdf, a, b, user_flags, &list),
	list(user_flags)
{
}

// score 15 (was 15):
// (195 bytes against retail's 194): retail tests
// `definition->string_list_index` through a register it loaded once
// (`mov eax, [ebx + 0xc]; cmp eax, -1`) and reuses it for the first 0x1a0180
// call, while ours folds the test into a memory compare and reloads for the
// call. Nested ifs, a named index local, const locals and a `false` zero all
// kept the same form. The permuter found 9 only with
// `*(volatile long *)&buffer[0] = 0;`, a four-byte store into a two-byte
// buffer element: a type-widening store, so it was not kept; a volatile word
// store changes nothing.
// Conditional list index with description refresh 51; guarded assignment, explicit fallback and memcpy
// index with description refresh 69 each; one-word memset for both buffers 55 and title only 50; copy the
// empty wide string 15; fetch the title string id before clearing 71.
// Round 456: guarded title index in nested definition scope 69, guarded title index with shared refresh
// exit 69, definition declared in guard with title index 69, index reassigned before description 69,
// shared buffer scoped to valid index 71, title text receiver named at lookup 69, title index with
// dereferenced buffer clears 69, guarded index reused on description-only path 93.
// Round 140 (m3 lane 12, fast; control 15): LEAD, the cause of the reload. Any form that reads the list index ahead of
// the buffer clear gives retail's `mov eax, [ebx + 0xc]; cmp eax, -1` with EAX reused by the first call, so retail
// evaluates the call's arguments before the clear: a new inline helper (index, id, buffer) that clears and calls 74
// (203 B), with the buffer first 74, forced inline 74; the index named ahead of the clear in both arms 70 (201 B), in the
// title arm only 69, with the buffer declared inside the outer test 71, index and id both named in both arms 74; the index
// assigned inside the outer test (diagnostic) 69. In each of them the title pointer takes ESI, `this` moves to EDI with a
// stack home and the zero register is gone (`and word ptr`, `test`), where retail keeps `this` in ESI, zero in EDI and
// spills title/description. Two block-scoped buffers as in 0x2c7c56 71.
// String-list field reference 15; saved title index with child declaration or name changes 69 each;
// admitted definition reference 69; buffer clear at list admission with reset after title 16;
// shared validity at both widget tests 78, title tested first 94; shared or block-local output cursor 69 each.
// NOT kept: title buffer clear before list admission 6, before the title test 4, before the list
// load 8; retail clears it only after both guards. All three keep the native extent.
// Matched in a full build with stand-in SDK headers (was 15): the setting index is read into a local before the
// lookup, and the string list index is read once into a local that the NONE test and the title call share (the
// definition test and the list test are two nested ifs).
// @retail 0x2c8287
void c_variant_parameter_setting_screen::v19()
{
	word buffer[0x100];
	c_class_1a2c81 *title = find_child(6, 0, false);
	c_class_1a2c81 *description = find_child(6, 2, false);
	long setting_index = list.setting_index;
	s_variant_setting_definition *definition = (s_variant_setting_definition *)game_variant_settings_find_setting(setting_index);

	if (definition)
	{
		long string_list = definition->string_list_index;
		if (string_list != NONE)
		{
			if (title)
			{
				buffer[0] = 0;
				function_1a0180(string_list, definition->title_string_id, buffer);
				title->function_22f52e()->set_text(buffer);
			}
			if (description)
			{
				buffer[0] = 0;
				function_1a0180(definition->string_list_index, definition->description_string_id, buffer);
				description->function_22f52e()->set_text(buffer);
			}
		}
	}
	list.select_current_value();
	c_class_1473c9::v19();
}

// @retail 0x2c8349
void function_2c8349(c_variant_parameter_setting_screen *screen, bool m6c, s_screen_parameters *parameters, bool alternate)
{
	screen->m6c = m6c;
	screen->list.alternate = alternate;
	screen->function_147f6d(parameters);
}

// @retail 0x2c8362
c_class_1473c9 *__stdcall function_2c8362(s_screen_parameters *parameters)
{
	c_variant_parameter_setting_screen *screen = new c_variant_parameter_setting_screen(parameters->a, parameters->b, parameters->user_flags);

	function_2c8349(screen, true, parameters, false);
	return screen;
}

// @retail 0x2c83a4
c_class_1473c9 *__stdcall function_2c83a4(s_screen_parameters *parameters)
{
	c_variant_parameter_setting_screen *screen = new c_variant_parameter_setting_screen(parameters->a, parameters->b, parameters->user_flags);

	function_2c8349(screen, true, parameters, true);
	return screen;
}

/* the deleting destructor is folded with c_variant_editing_screen's (0x2b778a) */

// @retail 0x2c7ab3
screen_load_proc c_variant_parameter_setting_screen::get_load_proc()
{
	return list.alternate ? function_2c83a4 : function_2c8362;
}

bool function_153850(byte *model);



/* the screen at 0x45d2b8 and the ones that derive from it (0x45d328,
   0x45d398, 0x45d408): a press of B or back copies its settings out */

/* a screen that edits the profile's settings, keeping a copy to restore */
class c_screen_45d2b8 : public c_screen_with_menu
{
public:
	c_screen_45d2b8(long screen_id, long a, long b, word user_flags, void *list);

	virtual bool v10(s_widget_event *event);

	bool changed;
	byte unknown615[3];
	dword settings[0x78];
};

// @retail 0x2c87be
c_screen_45d2b8::c_screen_45d2b8(long screen_id, long a, long b, word user_flags, void *list) :
	c_screen_with_menu(screen_id, a, b, user_flags, list),
	changed(true)
{
	memcpy(settings, &g_54e5d0.settings, sizeof(settings));
}

// Matched in a full build with stand-in SDK headers (was 2): the base handler is called at one place and its result
// returned through a reference-bound local (`handled`), which gives `event` retail's register.
// Before:
// score 2 (was 2): the event push and ECX receiver setup are reversed before the matched base call.
// Earlier: the base-call argument push and this-pointer move are
// reversed; the base handler already matches. Retry, 20 reduced variants:
// flat/nested ifs and do exits 5; one shared call/return 26; direct returns,
// this/base casts, event local/reference, initialized bool, guarded parameter
// switch and saved event fields 2; long result 11; outer switch/early type
// return 7; copy loop 26; memmove 27; changed-first guard 16. Original kept.
// Copy-only forwarding 35, default-button forwarding 2, conditional button selector 27,
// button equalities 9, typed settings assignment 2, non-button guard/shared result 2,
// non-button switch default 2, named short-circuit cancellation 9.
// inherited handler qualified through immediate base 2; base call inside the changed-
// settings branch 29; button guard with base call inside the changed-settings branch
// 29; copy sequenced in the changed-settings return 23; restore result assigned by
// the button dispatch 28; back case before cancel case 2; non-cancel button breaks
// the event case 9; combined restore predicate with copy-path return 28.
// Base pointer in the button arm 2; event view before receiver 2;
// receiver before event view 2; event value for dispatch 47;
// unsigned button selector 2; early forwarding of unhandled events 9;
// changed tested after event type 28; common qualified forwarding 28.
// NOT kept: the best forms leave the final event push and receiver setup reversed.
// Round 211 (m3 lane 4, fast): the one-call forms keep retail's push-then-receiver order, but with the button
// switch the switch value takes EAX, the event EDX and `this` EBX (push/pop ebx, 64 bytes): the plain
// `if (type == 5) { switch (param) ... break; } return base` 28, an outer switch on the type 28, the button
// in a named long 28, the member typed as the profile settings with an aggregate assignment 28; the flat
// `type == 5 && (param == 1 || param == 13) && changed` 7 (retail's registers, receiver order and tail, only
// the button test is `cmp 1`/`cmp 0xd` where retail has the switch's `dec`/`sub 0xc`).
// Round 193 (m3 lane 6; compile-only screen of this file, exact for this body; aligned instruction counts, the body
// below = 2 and the one-call if/switch form = 12). Reading: with one base call the switch value (five references: the
// load, `dec`, `sub`) outranks the event and `this` (four each) and takes EAX, pushing `this` to EBX; with two written
// calls the event and `this` have five each and get retail's EAX/EDX, but the two identical call blocks are joined
// before code generation and that joined block sets ECX ahead of the push. With two different callees (diagnostic) each
// block has retail's `push eax; mov ecx, edx; call`, and so has each call of the form whose changed arm holds its own
// call (4, 28 rows: its ESI/EDI restores follow the call, so the tails stay apart). Matched sibling 0x2c7ec0 has the
// one-call form's EAX switch value in retail too, so this function's source differs from it in more than the copy.
// One-call forms at 12: the copy through an inline member (with or without the changed test), through an inline
// (settings) function, through one taking the controller index too; the base call through an inline member or an
// inline (screen, event) function; qualified by the menu base; `sizeof(settings)` for the count; a `default: break;`;
// the cases 13, 1; `if (!changed) break;`; a `do { } while (false)` for the type test; the selector as `param - 1`
// with cases 0 and 12, as short, as byte, as dword, as a named or const long; the event bound by const reference; the
// type and button in locals; `switch` on the type too; a `this` copy. Others: the two cases with their own bodies 14;
// the button through an inline switch predicate 12, the event through one 12; the changed test outermost 19; the
// button switch outermost 14; a flag set by the switch and tested after 8; `param + 1` with cases 2 and 14 14; a copy
// of the event 24; a `goto` past the switch 15. Two-call forms at 2 (same code as the body): direct returns in the case
// and at the end; a type mismatch returning first; `if (!changed) return base;` in the case; a `default:` returning;
// either or both calls through the inline member or the inline function; an `__assume` ahead of or after the case's
// call, or ahead of the last call. Three calls (one per case) 18; the case's call compared `!= false` 7, as `? true :
// false` 6. Diagnostics, restored: a member store from the event's controller index after the switch gives retail's
// registers and order with one call (3 extra rows); the same store ahead of the type test 18, inside the type test 9,
// inside the case 11; a dead result store ahead of the case's call 2.
// m3 lane 14 r111 (compile-only screen of this file, exact: body 2, one-call if/switch 12). With two different callees
// (diagnostic) both call blocks have retail's push-then-receiver order; only the two identical calls, joined, set ECX
// first. One-call forms, 12 each: inline accessors for the type, the button, both, `changed`, all three, the event
// passed through an identity accessor; `__assume(event != 0)` / `(this != 0)` / both at the top, in the type block, in
// the case, after the copy or before the call; `__assume` on the type or on the button pair; the button read into a
// long ahead of the type test; the button switched as dword; a pointer copy of the event; an outer type switch with
// `default: break;`; a self-assignment of `changed` after the copy. `changed` read into a bool first 11 (it takes BL).
// The flat `event->type == 5 && (event->param == 1 || event->param == 13)` with one call and a bool result 2: retail's
// registers, order and tail; only `cmp ecx, 1` / `cmp ecx, 13` where retail has the switch's `dec` / `sub 0xc`.
// M3 lane 4 r216 (compile-only screen of this file, exact: body 2, one-call form 12; then fast). Diagnostic,
// restored: one more read of the event (a probe store of its controller index to a scratch global in the case, after
// the switch or before the call) gives retail's EAX event, EDX `this`, ECX switch value, one call and push-then-receiver
// order (only the probe's two rows extra); a probe use of `this` instead 9, so only the event's count is short. Forms:
// the copy source as a `dword const *` local at the case's top screen 11, fast 13 (switch value ECX as retail, but
// `this` EAX, the event EDX); that local inside the changed block, typed `void const *` or `dword *`, with or without
// a destination local, at the type block's or the function's top (36 forms) 8-13; the call in the changed arm and
// after the switch screen 4, fast 23 (72 B, the calls stay apart); the parameter read once through its address at the
// call, the type test, the switch or every use 12 each (the address folds); the type mismatch returning first 2, a
// default arm returning 2, the call through a `c_class_1473c9 *` copy of `this` 2, `!!` on the case's call 7, the
// not-changed arm breaking 4, the event or `this` bound by reference for the reads 12/12, the switch on
// `type == 5 ? param : 0` 14, an else-if per button 20.
// @retail 0x2c87fe
bool c_screen_45d2b8::v10(s_widget_event *event)
{
    if (event->type == 5)
    {
        switch (event->param)
        {
        case 1:
        case 13:
            if (changed)
                memcpy(&g_54e5d0.settings, settings, sizeof(g_54e5d0.settings));
            break;
        }
    }

    bool result = c_class_1473c9::v10(event);
    bool const &handled = result;

    return handled;
}

/* the emblem screen (vtable 0x45d328) */
class c_screen_45d328 : public c_screen_45d2b8
{
public:
	c_screen_45d328(long a, long b, word user_flags, long mode);

	/* keeps the focused emblem and shows it */
	virtual void v3();
	virtual bool v10(s_widget_event *event);
	/* focuses the emblem the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_emblem_list list;
	long mode;
};

// @retail 0x2c8858
c_class_1473c9 *__stdcall function_2c8858(s_screen_parameters *parameters)
{
	c_screen_45d328 *screen = new c_screen_45d328(parameters->a, parameters->b, parameters->user_flags, 0);

	screen->m6c = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2c8896
c_class_1473c9 *__stdcall function_2c8896(s_screen_parameters *parameters)
{
	c_screen_45d328 *screen = new c_screen_45d328(parameters->a, parameters->b, parameters->user_flags, 1);

	screen->m6c = true;
	screen->function_147f6d(parameters);
	return screen;
}

/* the screen id of each kind of emblem */
static __forceinline long emblem_screen_id(long mode)
{
	long screen_id;

	switch (mode)
	{
	case 0:
		screen_id = 0x31;
		break;
	case 1:
		screen_id = 0xe9;
		break;
	default:
		__assume(0);
	}
	return screen_id;
}

// @retail 0x2c88d5
c_screen_45d328::c_screen_45d328(long a, long b, word user_flags, long mode) :
	c_screen_45d2b8(emblem_screen_id(mode), a, b, user_flags, &list),
	list(user_flags, mode),
	mode(mode)
{
}

// @retail 0x2cb1d4
bool c_screen_45d328::v10(s_widget_event *event)
{
    bool result;
	switch (event->type)
	{
	case 5:
		switch (event->param)
		{
		case 2:
			if (mode == 0)
			{
				g_54e5d0.settings.flag ^= true;
                result = true;
                goto done;
			}
			break;
		}
		break;
	}
	result = c_screen_45d2b8::v10(event);
done:
    return result;
}

// @retail 0x2c8920
screen_load_proc c_screen_45d328::get_load_proc()
{
	screen_load_proc result;

	switch (mode)
	{
	case 0:
		result = function_2c8858;
		break;
	case 1:
		result = function_2c8896;
		break;
	default:
		__assume(0);
	}
	return result;
}

// @retail 0x2c8936 deleting c_screen_45d328
// @retail 0x2c8a7a destructor c_screen_45d328

struct s_widget_view_2b0a;
void function_2b12ca(s_widget_view_2b0a *widget, short b, short a, void const *bounds);

// @retail 0x2cb174
void c_screen_45d328::v3()
{
	if (!ANIMATION_FLAG(animation, 1))
	{
		long datum = list.get_focused_datum();
		s_widget_view_2b0a *emblem;

		if (datum != NONE)
		{
			switch (mode)
			{
			case 0:
				g_54e5d0.settings.unknown11d[0] = (byte)datum;
				break;
			case 1:
				g_54e5d0.settings.unknown11d[1] = (byte)datum;
				break;
			default:
				__assume(0);
			}
		}
		emblem = (s_widget_view_2b0a *)find_child(9, 0, false);
		if (emblem)
		{
			function_2b12ca(emblem, NONE, NONE, g_54e5d0.settings.colors);
		}
	}
	c_class_1a2c81::v3();
}

// @retail 0x2cb144
void c_screen_45d328::v19()
{
	byte emblem;

	switch (mode)
	{
	case 0:
		emblem = g_54e5d0.settings.unknown11d[0];
		break;
	case 1:
		emblem = g_54e5d0.settings.unknown11d[1];
		break;
	default:
		__assume(0);
	}
	list.select_item(emblem);
	c_class_1473c9::v19();
}

// @retail 0x2c89db
screen_load_proc function_2c89db(long index)
{
	screen_load_proc result = 0;

	switch (index)
	{
	case 0:
		result = function_2c8998;
		break;
	case 1:
		result = function_2c89a8;
		break;
	case 2:
		result = function_2c89b9;
		break;
	case 3:
		result = function_2c89ca;
		break;
	}
	return result;
}

/* the player color screen (vtable 0x45d398): one screen for each of the
   four colors */
class c_screen_45d398 : public c_screen_45d2b8
{
public:
	c_screen_45d398(long a, long b, word user_flags);
	virtual void v3();

	/* focuses the color the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_player_color_list list;
	long index;
};

// @retail 0x2c8954
c_class_1473c9 *function_2c8954(s_screen_parameters *parameters, long index)
{
	c_screen_45d398 *screen = new c_screen_45d398(parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->index = index;
	screen->list.value2a0 = index;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2c8998
c_class_1473c9 *__stdcall function_2c8998(s_screen_parameters *parameters)
{
	return function_2c8954(parameters, 0);
}

// @retail 0x2c89a8
c_class_1473c9 *__stdcall function_2c89a8(s_screen_parameters *parameters)
{
	return function_2c8954(parameters, 1);
}

// @retail 0x2c89b9
c_class_1473c9 *__stdcall function_2c89b9(s_screen_parameters *parameters)
{
	return function_2c8954(parameters, 2);
}

// @retail 0x2c89ca
c_class_1473c9 *__stdcall function_2c89ca(s_screen_parameters *parameters)
{
	return function_2c8954(parameters, 3);
}

// @retail 0x2c8a02
c_screen_45d398::c_screen_45d398(long a, long b, word user_flags) :
	c_screen_45d2b8(0x32, a, b, user_flags, &list),
	list(user_flags)
{
	list.value2a0 = 0;
}

// @retail 0x2c8a6f
screen_load_proc c_screen_45d398::get_load_proc()
{
	return function_2c89db(index);
}

// @retail 0x2c8a3d
void c_screen_45d398::v19()
{
	char color = (char)g_54e5d0.settings.colors[0];

	if (color >= -1 && color < 18)
	{
		list.select_item((char)g_54e5d0.settings.colors[index]);
	}
	c_class_1473c9::v19();
}

/* the model screen (vtable 0x45d408) */
class c_screen_45d408 : public c_screen_45d2b8
{
public:
	c_screen_45d408(long a, long b, word user_flags);

	/* keeps the focused model */
	virtual void v3();
	/* focuses the model the profile has */
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_choose_model_list list;
};

// @retail 0x2c8a8f
c_class_1473c9 *__stdcall function_2c8a8f(s_screen_parameters *parameters)
{
	c_screen_45d408 *screen = new c_screen_45d408(parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2c8acb
c_screen_45d408::c_screen_45d408(long a, long b, word user_flags) :
	c_screen_45d2b8(0x34, a, b, user_flags, &list),
	list(user_flags)
{
}

// @retail 0x2c8aff
screen_load_proc c_screen_45d408::get_load_proc()
{
	return function_2c8a8f;
}

// @retail 0x2c8b32 deleting c_screen_45d408
// @retail 0x2c8b50 destructor c_screen_45d408

// @retail 0x2cb4e2
void c_screen_45d408::v3()
{
	if (!ANIMATION_FLAG(animation, 1))
	{
		g_54e5d0.settings.model = (byte)list.get_focused_datum();
	}
	c_class_1a2c81::v3();
}

// @retail 0x2c8b05
void c_screen_45d408::v19()
{
	if (function_153850(&g_54e5d0.settings.model))
	{
		list.select_item((char)g_54e5d0.settings.model);
	}
	c_class_1473c9::v19();
}

/* ---- the settings menus ---- */

/* a player's profile (player_slots.cpp) */
struct s_player_profile
{
	dword data[0x78];
};

void player_slot_get_profile(long index, s_player_profile *profile, long *profile_index);

/* the controller settings screens (unknown_2b116a.cpp) */
c_class_1473c9 *__stdcall function_2b4274(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b4397(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b4485(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b4565(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b46a6(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2b47a7(s_screen_parameters *parameters);

/* loads a screen for these controllers (not decompiled yet) */
c_class_1473c9 *window_manager_open_channel_3_screen(word user_flags, long load); /* window_manager_events.cpp */

// @retail 0x2c5b35
c_xbox_live_appear_offline_list::c_xbox_live_appear_offline_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_xbox_live_appear_offline_list::handle_item)
{
	data = user_interface_data_new("xbox live appear offline list", 2, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c5bc5
void c_xbox_live_appear_offline_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	if (g_54e5d0.profile_index == NONE)
	{
		s_player_profile profile;
		long profile_index;

		player_slot_get_profile(get_controller_index(), &profile, &profile_index);
		select_item(((s_player_profile_settings *)&profile)->unknown150 == 0);
	}
	else
	{
		select_item(g_54e5d0.settings.unknown150 == 0);
	}
}

// @retail 0x2c5c23
void c_xbox_live_appear_offline_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x7000183;
			break;
		case 1:
			string_handle = 0x8000184;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c5c63
void c_xbox_live_appear_offline_list::handle_item(s_controller_reference **controller, long *item)
{
	short index = *(short *)item;
	long controller_index = (*controller)->controller_index;
	c_xbox_live_appear_offline_list *list = this;
	bool end_edit = true;
	bool begin_edit = true;
	s_player_profile profile;
	long profile_index;

	player_slot_get_profile(controller_index, &profile, &profile_index);
	if (g_54e5d0.profile_index == NONE)
	{
		profile_edit_begin(controller_index, (s_player_profile_settings *)&profile, profile_index);
		begin_edit = false;
	}
	else if (g_54e5d0.profile_index != profile_index)
	{
		end_edit = false;
	}
	switch (index)
	{
	case 0:
		g_54e5d0.settings.unknown150 = true;
		break;
	case 1:
		g_54e5d0.settings.unknown150 = false;
		break;
	}
	if (end_edit)
	{
		profile_edit_end();
		if (begin_edit)
		{
			controller_index = (*controller)->controller_index;
			player_slot_get_profile(controller_index, &profile, &profile_index);
			profile_edit_begin(controller_index, (s_player_profile_settings *)&profile, profile_index);
		}
	}
	function_14800c(list->v11(), list->v12());
}

// @retail 0x230573 deleting c_xbox_live_appear_offline_list
// @retail 0x1474b2 destructor c_xbox_live_appear_offline_list

// @retail 0x2c84b8
c_controller_settings_edit_list::c_controller_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_controller_settings_edit_list::handle_item)
{
	data = user_interface_data_new("controller settings edit list", 6, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// Matched in a full build with stand-in SDK headers (was 7): the looked-up record is kept in a local read through a
// reference (`kept`), so the test stays a register compare as in retail.
// Before:
// score 7 (was 7): retail clears ESI before the lookup-result comparison and uses that zero for field_c.
// Early null return 7, typed pointer test 7, success-path request value initialization 62,
// function-scope value initialization 64, callback local 49, separate request-mode test 54,
// split selector dispatch 45, selector read after setup 58, shared word flag setter 14.
// Retail clears ESI before comparing the pool result, then uses it in the parameter setup. Ours tests EAX
// first. Parameter clear before lookup 58; saved lookup before unconditional clear 18; shared null-loader
// tail 62; early guard with direct mask, short mask by value, unsigned mask, controller pointer local and
// clear before selector 14 each.
// Round 140 (m3 lane 12, fast; control 7): the lookup tested `!= NULL` 7; the field_c clear ahead of the index read 7; the
// parameter block declared at function scope 7; the lookup result in a named byte pointer tested plainly 7; the index as
// `short const` 7 (all the same code: the compare stays `test eax, eax` and the zero register starts at the field_c store).
// Matched siblings that get retail's zero-register compare (0x2c51a2, 0x2c7b7d, 0x2c7f7f, 0x265680) use the zero again in
// the same block or the null arm; here the null arm is the plain exit.
// Common optional callback result 49; selector from one full item read 23; selector before lookup 22;
// carried open decision 65; default first in ascending or descending case order 7 each;
// named selected callback at invocation 7; callback table 73; alternate mode assigned after dispatch 50.
// @retail 0x2c8719
void c_controller_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte *found = record_pool_lookup(data, *item);
	byte *const &kept = found;

	if (kept)
	{
		short index = *(short *)item;
		s_screen_parameters parameters;

		parameters.field_c = 0;
		long const &controller_mask = 1 << (*controller)->controller_index;
		function_149f49((s_message *)&parameters, 0, 0, controller_mask, 5, 4, 0);
		switch (index)
		{
		case 0:
			parameters.load = function_2b4274;
			break;
		case 1:
			parameters.load = function_2b4565;
			break;
		case 2:
			parameters.a = 3;
			parameters.load = function_2b4397;
			break;
		case 3:
			parameters.a = 3;
			parameters.load = function_2b4485;
			break;
		case 4:
			parameters.a = 3;
			parameters.load = function_2b46a6;
			break;
		default:
			parameters.a = 3;
			parameters.load = function_2b47a7;
			break;
		}
		if (parameters.load)
		{
			parameters.load(&parameters);
		}
	}
}

// @retail 0x2c8b65
c_multiplayer_settings_edit_list::c_multiplayer_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_multiplayer_settings_edit_list::handle_item)
{
	data = user_interface_data_new("multiplayer settings edit list", 7, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c8cfc
void c_multiplayer_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	if (record_pool_lookup(data, *item))
	{
		switch (*(short *)item)
		{
		case 0:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c8a8f);
			break;
		case 1:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c8998);
			break;
		case 2:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c89a8);
			break;
		case 3:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c89b9);
			break;
		case 4:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c89ca);
			break;
		case 5:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c8858);
			break;
		default:
			window_manager_open_channel_3_screen(1 << (*controller)->controller_index, (long)function_2c8896);
			break;
		}
	}
}

// @retail 0x2bb731 deleting c_multiplayer_settings_edit_list
// @retail 0x2b783c destructor c_multiplayer_settings_edit_list

/* ---- the settings edit lists: each item sets one of the edited profile's
   settings, then the list's window goes back ---- */

void function_53810(long voice_mask, long controller_index);
void function_54fc0(long controller_index, long voice_through_tv);
bool function_153850(byte *model);

// @retail 0x2c5dca deleting c_voice_mask_list

// @retail 0x2c5d34
c_voice_mask_list::c_voice_mask_list(word user_flags) :
	c_class_1474e8(user_flags),
	value188(false),
	handler(this, (list_item_method)&c_voice_mask_list::handle_item)
{
	data = user_interface_data_new("voice mask list", 2, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c5de8
void c_voice_mask_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	select_item((short)g_54e5d0.settings.voice_mask);
}

// @retail 0x2c5e02
void c_voice_mask_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x400021c;
			break;
		case 1:
			string_handle = 0x9000303;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c5e42
void c_voice_mask_list::handle_item(s_controller_reference **controller, long *item)
{
	switch (*(short *)item)
	{
	case 0:
		g_54e5d0.settings.voice_mask = 0;
		break;
	case 1:
		g_54e5d0.settings.voice_mask = 1;
		break;
	}
	if (value188)
	{
		profile_edit_save();
	}
	function_53810(g_54e5d0.settings.voice_mask, (*controller)->controller_index);
	function_14800c(v11(), v12());
}

// @retail 0x2b8cb1 deleting c_voice_through_tv_list

// @retail 0x2c5ea7
c_voice_through_tv_list::c_voice_through_tv_list(word user_flags) :
	c_class_1474e8(user_flags),
	value288(false),
	handler(this, (list_item_method)&c_voice_through_tv_list::handle_item)
{
	data = user_interface_data_new("voice through tv list", 4, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c5f3c
void c_voice_through_tv_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	select_item((short)g_54e5d0.settings.voice_through_tv);
}

// @retail 0x2c5f56
void c_voice_through_tv_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0xd000304;
			break;
		case 1:
			string_handle = 0x25000305;
			break;
		case 2:
			string_handle = 0x21000306;
			break;
		case 3:
			string_handle = 0xe000307;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c5fab
void c_voice_through_tv_list::handle_item(s_controller_reference **controller, long *item)
{
	switch (*(short *)item)
	{
	case 0:
		g_54e5d0.settings.voice_through_tv = 0;
		break;
	case 1:
		g_54e5d0.settings.voice_through_tv = 1;
		break;
	case 2:
		g_54e5d0.settings.voice_through_tv = 2;
		break;
	case 3:
		g_54e5d0.settings.voice_through_tv = 3;
		break;
	}
	if (value288)
	{
		profile_edit_save();
	}
	function_54fc0((*controller)->controller_index, g_54e5d0.settings.voice_through_tv);
	function_14800c(v11(), v12());
}

// @retail 0x2c602e
c_thumbstick_settings_edit_list::c_thumbstick_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	value288(false),
	handler(this, (list_item_method)&c_thumbstick_settings_edit_list::handle_item)
{
	data = user_interface_data_new("thumbstick settings edit list", 4, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c60c3
void c_thumbstick_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x7000001;
			break;
		case 1:
			string_handle = 0x80002f5;
			break;
		case 2:
			string_handle = 0x60002f6;
			break;
		case 3:
			string_handle = 0xf0002f7;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c6118
void c_thumbstick_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte layout;

	switch (*(short *)item)
	{
	case 0:
		layout = 0;
		break;
	case 1:
		layout = 1;
		break;
	case 2:
		layout = 2;
		break;
	case 3:
		layout = 3;
		break;
	default:
		layout = 0;
		break;
	}
	g_54e5d0.settings.thumbstick_layout = layout;
	if (value288)
	{
		profile_edit_save();
	}
	function_14800c(v11(), v12());
}

// @retail 0x2c61ce
c_look_sensitivity_settings_edit_list::c_look_sensitivity_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	value288(false),
	handler(this, (list_item_method)&c_look_sensitivity_settings_edit_list::handle_item)
{
	data = user_interface_data_new("look sensitivity settings edit list", 10, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6264
void c_look_sensitivity_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch ((short)(widget_item(widget)->value70 + 1))
		{
		case 1:
			string_handle = 0x120003cf;
			break;
		case 2:
			string_handle = 0x120003d0;
			break;
		case 3:
			string_handle = 0x120003d1;
			break;
		case 4:
			string_handle = 0x120003d2;
			break;
		case 5:
			string_handle = 0x120003d3;
			break;
		case 6:
			string_handle = 0x120003d4;
			break;
		case 7:
			string_handle = 0x120003d5;
			break;
		case 8:
			string_handle = 0x120003d6;
			break;
		case 9:
			string_handle = 0x120003d7;
			break;
		case 10:
			string_handle = 0x130003d8;
			break;
		default:
			string_handle = 0;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c630e
void c_look_sensitivity_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	long sensitivity = *(short *)item + 1;
	byte value;

	if (sensitivity < 1)
	{
		value = 1;
	}
	else if (sensitivity > 10)
	{
		value = 10;
	}
	else
	{
		value = (byte)sensitivity;
	}
	g_54e5d0.settings.look_sensitivity = value;
	if (value288)
	{
		profile_edit_save();
	}
	function_14800c(v11(), v12());
}

// @retail 0x2c635b
c_invert_look_settings_edit_list::c_invert_look_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	value188(false),
	handler(this, (list_item_method)&c_invert_look_settings_edit_list::handle_item)
{
	data = user_interface_data_new("invert look settings edit list", 2, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c63f1
void c_invert_look_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x6000308;
			break;
		case 1:
			string_handle = 0x7000309;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c6431
void c_invert_look_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	bool invert;
	switch (*(short *)item)
	{
	case 0:
		invert = true;
		break;
	case 1:
		invert = false;
		break;
	default:
		__assume(0);
	}
	if (invert)
		g_54e5d0.settings.controller_flags.invert_look = true;
	else
		g_54e5d0.settings.controller_flags.invert_look = false;
	if (value188)
	{
		profile_edit_save();
	}
	function_14800c(v11(), v12());
}

// @retail 0x2c647d
c_button_settings_edit_list::c_button_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	value288(false),
	handler(this, (list_item_method)&c_button_settings_edit_list::handle_item)
{
	data = user_interface_data_new("button settings edit list", 4, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6512
void c_button_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x7000001;
			break;
		case 1:
			string_handle = 0x90003e4;
			break;
		case 2:
			string_handle = 0x50003e5;
			break;
		case 3:
			string_handle = 0xb0003e6;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c6567
void c_button_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	byte layout;

	switch (*(short *)item)
	{
	case 0:
		layout = 0;
		break;
	case 1:
		layout = 1;
		break;
	case 2:
		layout = 2;
		break;
	case 3:
		layout = 3;
		break;
	default:
		layout = 0;
		break;
	}
	g_54e5d0.settings.button_layout = layout;
	if (value288)
	{
		profile_edit_save();
	}
	function_14800c(v11(), v12());
}

// @retail 0x2c661f
c_auto_level_settings_edit_list::c_auto_level_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	value188(false),
	handler(this, (list_item_method)&c_auto_level_settings_edit_list::handle_item)
{
	data = user_interface_data_new("auto level settings edit list", 2, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

/* the item texts (the same body as c_invert_look_settings_edit_list's, which it
   folds onto) */
void c_auto_level_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x6000308;
			break;
		case 1:
			string_handle = 0x7000309;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c66b5
void c_auto_level_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	bool auto_level;
	switch (*(short *)item)
	{
	case 0:
		auto_level = true;
		break;
	case 1:
		auto_level = false;
		break;
	default:
		__assume(0);
	}
	if (auto_level)
		g_54e5d0.settings.controller_flags.auto_level = true;
	else
		g_54e5d0.settings.controller_flags.auto_level = false;
	if (value188)
	{
		profile_edit_save();
	}
	function_14800c(v11(), v12());
}

// @retail 0x2c6701
c_vibration_settings_edit_list::c_vibration_settings_edit_list(word user_flags) :
	c_class_1474e8(user_flags),
	value188(false),
	handler(this, (list_item_method)&c_vibration_settings_edit_list::handle_item)
{
	data = user_interface_data_new("vibration settings edit list", 2, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c6797
void c_vibration_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x2000181;
			break;
		case 1:
			string_handle = 0x3000182;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c67d7
void c_vibration_settings_edit_list::handle_item(s_controller_reference **controller, long *item)
{
	bool vibration;
	switch (*(short *)item)
	{
	case 0:
		vibration = false;
		break;
	case 1:
		vibration = true;
		break;
	default:
		vibration = true;
		break;
	}
	if (vibration)
		g_54e5d0.settings.controller_flags.vibration = true;
	else
		g_54e5d0.settings.controller_flags.vibration = false;
	if (value188)
	{
		profile_edit_save();
	}
	function_14800c(v11(), v12());
}

// @retail 0x2b52b7 deleting c_subtitle_setting_list

// @retail 0x2c8ded
c_subtitle_setting_list::c_subtitle_setting_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_subtitle_setting_list::handle_item)
{
	data = user_interface_data_new("subtitle setting list", 3, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c8e7d
void c_subtitle_setting_list::v1()
{
	short item;

	((c_widget *)this)->c_widget::v9();
	item = 0;
	switch (g_54e5d0.settings.subtitles)
	{
	case 0:
		item = 0;
		break;
	case 1:
		item = 1;
		break;
	case 2:
		item = 2;
		break;
	}
	select_item(item);
}

// @retail 0x2c8eaa
void c_subtitle_setting_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		long string_handle;

		switch (((short)widget_item(widget)->value70))
		{
		case 0:
			string_handle = 0x7000001;
			break;
		case 1:
			string_handle = 0x2000181;
			break;
		case 2:
			string_handle = 0x3000182;
			break;
		default:
			string_handle = NONE;
			break;
		}
		text->function_253b1a(string_handle);
	}
}

// @retail 0x2c8ef5
void c_subtitle_setting_list::handle_item(s_controller_reference **controller, long *item)
{
	byte subtitles = 0;

	switch (*(short *)item)
	{
	case 0:
		subtitles = 0;
		break;
	case 1:
		subtitles = 1;
		break;
	case 2:
		subtitles = 2;
		break;
	}
	g_54e5d0.settings.subtitles = subtitles;
	function_14800c(v11(), v12());
}

// @retail 0x2b4bd2 deleting c_choose_player_color_list

bool function_0bfe60(const dword *flags, long bit);

// @retail 0x2cb018
c_choose_emblem_list::c_choose_emblem_list(word user_flags, long mode) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_choose_emblem_list::handle_item),
	mode(mode)
{
	dword available[2];

	data = user_interface_data_new("choose emblem list", 64, 4);
	function_16b790(data);
	function_2cb200(available, this->mode);
	for (long i = 0; i < data->maximum_count; i++)
	{
		if (function_0bfe60(available, i))
		{
			function_16b990(data, i);
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2cb102
void c_choose_emblem_list::handle_item(s_controller_reference **controller, long *item)
{
	short emblem = *(short *)item;

	switch (mode)
	{
	case 0:
		g_54e5d0.settings.unknown11d[0] = (byte)emblem;
		break;
	case 1:
		g_54e5d0.settings.unknown11d[1] = (byte)emblem;
		break;
	default:
		__assume(0);
	}
	function_14800c(v11(), v12());
}

/* ---- the custom game maps list ---- */

s_record_pool *function_19c6a0();
long function_19c4e0(long key0);
long function_190565();
struct s_entry_c;
s_entry_c *function_19c5f0(long key);
struct s_localized_short_name;
wchar_t *localized_short_name_get(s_localized_short_name *definition);
void function_23625d(long tag_index);
bool function_19a6f2(long campaign_id, long map_id);
bool data_datum_iterator_next(s_data_datum_iterator *iterator);

/* the multiplayer maps' table (unknown_19c1d0.cpp): a map's id and whether
   it is downloaded content */
struct s_map_entry
{
	short salt;
	bool downloaded;
	byte unknown03;
	long map_id;
};

/* a map's definition: its id and bitmap */
struct s_map_definition
{
	long map_id;
	byte unknown04[4];
	long bitmap_tag_index;
};


// @retail 0x2c9928
c_custom_game_maps_list::c_custom_game_maps_list(word user_flags) :
	c_class_1474e8(user_flags),
	coop(false),
	handler(this, (list_item_method)&c_custom_game_maps_list::handle_item)
{
	s_record_pool *maps = function_19c6a0();
	bool all_maps;
	s_list_item_iterator iterator;

	data = user_interface_data_new("custom game maps", maps->high_water_index, 8);
	function_16b790(data);
	all_maps = false;
	if (function_190565() >= function_19c4e0(1))
	{
		all_maps = true;
	}
	iterator.iterator.index = NONE;
	iterator.iterator.datum_index = NONE;
	iterator.iterator.data = maps;
	while (function_2b2327(&iterator))
	{
		s_map_entry *entry = (s_map_entry *)iterator.item;

		if (!entry->downloaded || all_maps)
		{
			s_map_entry *item = &((s_map_entry *)data->data)[record_pool_allocate(data) & 0xffff];
			s_map_definition *map = (s_map_definition *)function_19c5f0(entry->map_id);

			item->downloaded = entry->downloaded;
			item->map_id = entry->map_id;
			if (map && map->bitmap_tag_index != NONE)
			{
				function_23625d(map->bitmap_tag_index);
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c9a3a deleting c_custom_game_maps_list
// @retail 0x2bb3a2 destructor c_custom_game_maps_list

/* selects the map chosen last (v1 reaches it by a tail jump) */
// score 30 (was 30): the 0x10 frame agrees; the saved-map load and compare stay in EBX instead of passing through EAX.
// Ours is 80 bytes against retail's 81. Retail copies `this` first (mov edi, eax at 0x2c9a7b),
// loads the global into eax (0x2c9a7d), tests it (cmp eax, -1 at 0x2c9a82) and only then copies it to ebx (mov ebx,
// eax at 0x2c9a85); ours loads the global straight into ebx and moves `this` into edi after the test. The loop body,
// the iterator stack slots (ebp-0x10..-4) and the calls to 0x6b380, 0x19c5f0 and 0x24c515 are retail's. The old
// `volatile long map_id` (29, 84 bytes) spilled map_id to [ebp-4] where retail keeps it in ebx, so it was dropped.
// b13L (11-17) walk against retail, fast build on r846: logic matches (test, iterator init from [this + 0x70], datum
// match on definition->map_id, select_datum on the hit); only the prologue register choice differs. Tried, all 30 or
// worse: early return on NONE; test of g_51098c then a second read into the local (CSE'd to the same ebx load);
// assignment inside the test; iterator initialised before the load (29, same ebx load); dword local; copy of the
// local; reversed ==; a found flag (40); a parameter helper (no change); an inline accessor for the global (29, spills
// the local like the volatile form).
// Iterator aggregate initialization 15, NOT kept: added a datum clear retail lacks and grew from 80 to 84
// bytes against retail's 81. Pool-first and chained sentinel writes 29 each, NOT kept: one-point gains
// only. Chosen datum after loop 31; use the iterator's result for loop and selection 56; named lookup
// definition and pool read ahead of the guard 30 each; mismatch continue and hit return 33.
// Round 456: iterator declared before saved ID 30, pool supplied by for initializer 30, absolute index
// reset by for initializer 29 (NOT kept: gain below the retention threshold), success declared in while
// condition 30, const current entry at lookup 30, named entry map ID at lookup 30, const saved ID and
// qualified base selection 30, continue on mismatch and break on selection 33.
// Round 459: last map compared at both direct reads 30, named validity of saved map before iteration 30,
// iterator success carried by for loop 30, loop condition saves the next result before mismatch 33, pool
// read between guard and sentinel writes 30, map definition through a read-only reference 30, selection
// through named inherited list pointer 30, loop skips mismatched definitions and publishes current datum
// 27 (NOT kept: gain of three with prologue still differing), selected datum named only at the hit 30.
// Round 462 void selection return 30, common exit 30, selected definition/entry after the scan
// 30/30, sentinels before the guard 31, empty invalid arm 30, signed int snapshot 30, unsigned
// one-based sentinel test 9 (NOT kept: 82 bytes and LEA/TEST in place of the native EAX compare
// and EBX copy). Complemented sentinel test 32. The opening 0x10 frame and body were restored.
// Round 211 (m3 lane 4, fast): the saved id is the preferences' +0x16c field at 0x51098c (0x19a6f2 stores it
// there), so the separate global was dropped and the field read directly: 30 (same code, kept as a value fix).
// On the field: the second read after the iterator stores 30, the test on the field with the copy inside the
// block 30, the field read at the test and the loop compare 30, the copy first with the test on the field 30
// (all the same direct EBX load).
// Round 624: iterator pool stored before/after the map capture 27/27; three iterator fields initialized
// before/after the capture 29/29; direct guard with snapshot after all setup or before the pool write
// 30/30; guard-scope snapshot transferred into the scan 30; derived receiver reference 30. NOT kept:
// all remain one byte short of retail. The pool-first variants gain three at most without the EAX handoff.
// Round 193 (m3 lane 6, fast with 0x2c9a58, which matched in each). A byte scan of retail finds this sequence (a global
// loaded into EAX, `cmp eax, -1`, `mov ebx, eax`, `je`) in no other function; after a call retail has the copy first
// (`mov r, eax; cmp r, -1`, 199 sites) and the compare first only where an inlined helper's own result local sits in EAX
// (7 sites, 0x11a570's family). Diagnostic: the id fetched by an out-of-line file-local getter gives 3 (81 bytes, every
// row retail's but the 5-byte call where retail has the 5-byte load, and the copy before the compare), so retail's id
// reaches EBX the way a call result does. Same code as the body (30): `long const &` bound to a cast of the field or to
// an inline getter's result; a plain inline getter; the id in a one-member local aggregate, in a one-element array,
// copied out of the field as a one-member aggregate, returned by value as one from an inline getter (read whole or by
// member), copied out with memcpy; tested through an inline `long const *` predicate; read through a `long const *`
// to the field at both uses; the loop compare through an inline `(long const &, long const &)` equality; a code-free
// `__assume` after the load, between a first local and its copy, at the top of the block, or on the preferences'
// ready flag ahead of the load. Diagnostics, restored: a volatile read of the field 30 (same EBX load); one or two extra
// member stores through `this` 30/34 (87/94 bytes: `this`'s use count does not move its home ahead of the load); the
// body as a file-local function of the list returning nothing 30, returning the id 27 (82 bytes: `mov eax, ebx` at the
// exit, so an ignored result is not dropped at link time), returning `id != NONE` 38 (88 bytes); the load written as
// inline assembly 32 (85 bytes, `this` then arrives in ECX and the caller 0x2c9a58 stops matching). Also the same code
// (30): the id held in the map_id member of a local map entry, of a local map definition, of a local two-long
// aggregate (assigned alone, or both members initialised), or in the second element of a two-long array.
// m3 lane 14 r111 (fast with 0x2c9a58, which matched in each): the id as a value with two definitions gives retail's
// opening: `if (field != NONE) map_id = field; else map_id = NONE;` 36 (87 B: `this` to EDI, the field loaded into EAX
// and copied to EBX as retail, but NONE kept in ECX and the else arm not threaded), the same through an inline
// getter with an if/else result 36, as a ternary on the field or on a local copy 36/36; started NONE and set when the
// field is valid, directly 13 (80 B, NOT kept: a conditionally set value, match-only), through an inline getter 13,
// with the arms swapped (`if (field == NONE) map_id = NONE; else ...`) 13: the else path threads, the id is loaded
// straight into EBX again and NONE is kept in EAX for the compare and both iterator stores. The field read once into a
// local and then conditionally copied 30; `if (field == NONE) return;` then the read 30; the id cleared on the hit as
// the loop's exit 35 (the caller 0x2c9a58 stops matching); an inline getter through an out-pointer 30; two returns in
// an inline getter 30; the pool read into a local ahead of the id 30.
// M3 lane 4 r216 (fast with 0x2c9a58, matched in each): the id from a new getter beside 0x19a6f2 in another file, so
// LTCG inlines it across modules: fast 3 (the reduced image keeps the call), plain 30 (inlined at link time, the same
// direct EBX load; retail has no out-of-line reader of the field to call); the guard written `NONE != map_id` 30; the
// iterator at function scope with the selection after the loop on `iterator.datum` 28 (84 B); `return` in place of
// `break` after the selection 30; `if (map_id == NONE) return;` with the walk unnested and the hit returning 30.
// M3 lane 3 r266 (fast with 0x2c9a58, matched in each): re-measured the if/else two-definition id 36 (87 B: `this` to
// EDI, the field into EAX and copied to EBX as retail, but NONE held in ECX and the NONE arm's outer test kept) and the
// NONE-default conditional id 13 (80 B: folded to one definition, NONE in EAX); arms swapped (`== NONE` first) 13; the
// two-definition id with the walk after `if (map_id == NONE) return;` 36; the two-definition id with the outer test on
// the field again 30 (the repeated test threads early and the NONE arm dies); a dead `= NONE` initialiser ahead of the
// read 30; the id set to NONE after the selection 30 (dead, removed); the test as a switch with a NONE case 30; the
// iterator by aggregate initialiser re-measured 15 (84 B). Reading: retail's EAX load and EBX copy is what an id with
// two definitions still live at copy propagation gives; its NONE arm must then thread without NONE held in a register.
// M3 lane 4 r221 (fast with 0x2c9a58, matched in each): the iterator's two NONE stores chained (`iterator.index =
// iterator.datum_index = NONE;`) 29 (one store order swapped, the EBX load unchanged); on the id started NONE and set
// when the field is valid (13): with the chained stores 13, with `if (map_id == NONE) return;` and the walk unnested
// 13, with the field compared against the id (`!= map_id`, one NONE literal fewer) 13 (NONE still kept in EAX for the
// compare and both iterator stores, the id loaded straight into EBX); the if/else two-definition id with the chained
// stores 36 (87 B). Plain: an out-pointer getter beside the preferences file's other out-pointer getters (0x1210a0,
// 0x121100), called with the id's address from here, 30 (inlined at link time to the same direct EBX
// load; the file's 14 functions still matched). A retail byte scan finds a memory load into a scratch register,
// compared with a constant and then copied to a callee-saved register, in no other function. Compile-only under /O2
// (diagnostic): no frame and a rotated loop, so retail's body is an /O1 one. All restored.
// M3 lane 2 r112 (fast with 0x2c9a58, matched in each): a redundant `if (map_id == NONE) map_id = NONE;` after the read 30
// (folded); the id assigned in both arms of a test on the field, the `== NONE` arm first, 13 (the NONE-default code);
// `if (map_id == NONE) return; else` the walk 30; the walk in a file-local `static inline` helper taking (list, id) or
// (id, list) 100/100 (14 B: the helper stays a call), as `__forceinline` 30 (the inlined parameter loads straight into
// EBX). Re-measured the if/else two-definition id 36: NONE has five uses there (two tests, the else store and the two
// iterator stores), so it is kept in ECX.
// M3 lane 8 r197 (fast with 0x2c9a58, matched in each): `long map_id;` then the test on the field with the id assigned
// inside the block 30; `if (field != NONE) map_id = field; else return;` with the walk unconditional 30 (both give
// retail's EAX load, compare and later copy in a compile-only build, where `this` arrives in ECX, but under LTCG,
// with `this` in EAX at entry, the load goes straight to EBX again); the id as a for variable reset to NONE at its
// step (diagnostic, loop-carried second definition) 30; the loop compare written id first 30; the id typed dword 30.
// Compile-only only (same direct load): the read assigned in the condition, a by-value inline validity predicate, an
// inline getter with a result local. All restored.
// M3 lane 3 r274 (fast with 0x2c9a58, matched in each): the iterator's pool stored before the id read with the NONE
// stores after the test re-measured 27 (the id still straight into EBX); `long const` id 30; the id read into a first
// local and copied into the id 30 (propagated); the NONE-default id with `else return;` and the outer test kept 13 (NONE in
// EAX for the compare and both iterator stores; match-only); the iterator declared at function scope ahead of the id 30;
// the NONE default with `else return;` and the walk unconditional 30 (the dead default is dropped before NONE is counted:
// NONE takes a register only with four uses).
// M3 lane 11 r132 (fast with 0x2c9a58, matched in each): the field through a file-local inline getter taking the list 30; the
// iterator's NONE stores chained datum_index first 30; the if/else two-definition id with the walk guarded by the field itself 33
// (85 B: the head is retail's, `mov edi, eax; mov eax, [field]; cmp; mov ebx, eax`, and the guard threads, but the dead NONE arm
// stays as `mov ebx, ecx; jmp` with NONE cached in ECX); the same with the arms swapped 30; the id read and reset to NONE under
// `if (field == NONE)`, walk guarded by the field, 30; a NONE default with the copy made inside the field test 30. A one-object
// LTCG screen is not faithful here (`this` arrives in EBX). All restored.
// M3 lane 6 r210 (fast with 0x2c9a58, matched in each): the id assigned in the guard's condition 30; the id read through
// a `long const &` bound to the named local at the guard and the loop compare 30; the hit clearing the id with the loop
// as `while (map_id != NONE && next(&iterator))` 35 (88 B; 0x2c9a58 then 8); the id started NONE and set from the field
// inside a guard on the field 30; the loop compare on the field with the guard on the local 30. Diagnostic, not
// keepable: a compiler barrier intrinsic after the read 30 (all 30s the same direct EBX load).
// M3 lane 16 r156 (fast with 0x2c9a58, matched in each): the preferences' saved-map field typed `dword` in its header
// (0x19a6f2 and 0x19a864 still matched) 30; a `list` copy of the receiver declared first and used for the pool and the
// selection 30; the id read through a const reference to the preferences' current block 30; `register` on the id 30
// (all four the same direct EBX load); the iterator set up ahead of the test and the id tested in the loop condition
// (`map_id != NONE && next(&iterator)`, no early test) 33 (76 B). Re-measured the NONE-default id 13 (NONE cached in
// EAX, the id loaded straight into EBX). A byte scan of retail finds only three references to the field: the store in
// 0x19a6f2, the read in 0x19a864 (loaded straight into ESI there) and this function's EAX load.
// M3 lane 12 r164 (fast with 0x2c9a58, matched in each): retail's three NONE uses are immediates, so its id has one
// definition when NONE is counted. The iterator by aggregate initializer re-measured 15 (84 B: an extra datum store); that
// with the NONE-default id 33 (84 B), with the if/else two-definition id 41 (91 B); the id read through a const pointer to
// the preferences' current block 30 (same code), that with the NONE default and the initializer 33; the NONE default
// re-measured 13 (80 B: loaded straight into EBX, NONE in EAX). The campaign list's v1 reads its id from a getter call,
// but a call result gives the copy before the compare (round 193's diagnostic). All restored.
// M3 lane 3 r281 (fast with 0x2c9a58, matched in each): under LTCG (earlier only compile-only) a by-value inline
// validity predicate for the guard 30 and an inline getter with a result local 30; an inline out-pointer getter that
// stores the id and returns `*id != NONE` 30 (`__forceinline` 30); a getter storing the id only when valid and
// returning a result flag, `static inline` 27 (83 B: it stays a call in this /O1 file), `__forceinline` 30 (all the
// 30s the same direct EBX load). Retail's shape (compare in EAX, then the EBX copy) matches 0x11a570's inlined
// result phi, whose second definition (NONE) is reached on a live path; no single-definition form reproduces it.
// M3 lane 8 r210 (fast with 0x2c9a58, matched in each): a const entry pointer named for the lookup argument 30; the lookup
// result cast to a const definition pointer 30; the iterator's pool written `this->data` 30; the selection written
// `this->select_datum` 30; the guard as `if (map_id == NONE) return;` with the iterator in the following block 30 (all the
// same direct EBX load).
// M3 lane 16 r161 (fast with 0x2c9a58, matched in each): the guard on the field with an `unsigned long` id copied from
// it at the block's top 30, or assigned after the iterator set-up 30; the loop compare through a file-local by-value
// (entry, id) predicate, `static inline` 32 (78 B: /O1 keeps it a call), `__forceinline` 30; the guard on the field
// with a `long const` id read from the field inside the loop body 30 (LTCG keeps the one load in EBX across the calls);
// a receiver copy declared first (used for the pool) with the else-return two-definition id 30 (same direct EBX load).
// M3 lane 7 r204 (h2m fast with 0x2c9a58, matched in each): the id typed `int` 30; no id local, the field read at the
// guard and at the loop compare 30 (one load, straight into EBX); the entry and the looked-up definition named in the
// loop body 30; the hit as `if (... != map_id) continue;` then the selection and break 33 (76 B); the iterator's stores
// written pool, datum_index, index 29 (two NONE stores swap). Re-measured: the iterator by aggregate initialiser 15
// (84 B, the head unchanged; the extra bytes only realign the listing).
// M3 lane 12 r168 (h2m fast with 0x2c9a58, matched in each): the guard through a named `bool const` (`map_id != NONE`) 30;
// the iterator declared at function scope between the id and the guard 30; the map entry alone named in the loop body 30;
// a valid flag set with the id inside a test on the field and tested for the walk (diagnostic, match-only) 30; a NONE
// default with the id set from the field inside the walk's own field test 30; a pool local declared in the block with the
// iterator's pool stored first 30 (all the same direct EBX load). Re-measured the NONE-default conditional id 13 (`this` to
// EDI first, then NONE in EAX for the compare and both iterator stores, the id loaded straight into EBX). All restored.
// M3 lane 7 r206 (h2m fast with 0x2c9a58, matched in each): `inline` on the out-of-line definition 30; a file-local
// forceinline getter writing the field or NONE through an out-pointer and returning a flag, the walk under
// `if (getter(&map_id))` 30 (the NONE store dies on the threaded path); `inline` with the if/else two-definition id 36
// (87 B); `long const &` bound straight to the field 30; the hit breaking the loop and the selection after it on
// `iterator.datum` with the iterator block-scoped 28 (84 B). A 606 s annealing permuter run (32 tries) reached 26 only
// with a volatile id and a local holding NONE (both forbidden).
// M3 lane 13 r138 (h2m fast with 0x2c9a58, matched in each): the walk ended by a found flag in the loop condition in place
// of the break 40 (90 B); the selection as a file-local free function taking the list pointer, v1 passing `this`, 30 (the
// list still arrives in EAX); the definition placed after v1's, in retail's address order, 30; the id read into its local
// and the guard reading the field again 30; the guard through a named bool 30 (all the 30s the same direct EBX load).
// M3 lane 4 r245 (h2m fast with 0x2c9a58, matched in each): re-measured the if/else two-definition id 36 (87 B); its NONE
// arm as `{ map_id = NONE; return; }` 13 (the NONE-default code; a dead store); the iterator's three stores in a file-local
// inline begin helper 30; `if (map_id == NONE) map_id = field;` after the read 33 (85 B: the head is then retail's, `this`
// to EDI, the field loaded into EAX and copied to EBX, so any second definition alone gives the EAX load; the redundant
// test stays, NONE cached in ECX with four references); `if (map_id != NONE) map_id = field;` ahead of the guard 13 (four
// NONE references at the caching point, the tests merged later); a second named local for the value (test on the first,
// walk on the copy) at the top or as the block's first statement 30/30 (propagated). All restored.
// M3 lane 7 r212 (h2m fast with 0x2c9a58, matched in each): the guard negated with an empty first arm and the walk in the
// else arm 30 (same code); the id given two definitions by a switch on the field (a NONE case and a default) 36 (87 B, the
// if/else code); the id as a ternary on the field with the walk guarded by the field itself 33 (85 B); the if/else
// two-definition id with the iterator's pool stored first and the two NONE stores chained 36 (87 B: NONE still cached in
// ECX); the field bound to a `long const &` for the guard with the id copied from it for the hit test 30 (same code).
// Re-measured the if/else two-definition id 36: its head is retail's through `mov eax, [field]`, then `or ecx, -1`.
// M3 lane 14 r143 (h2m fast with 0x2c9a58, matched in each): the id from a file-local inline getter switching on a
// constant selector into a NONE-initialised result 30, with a return per case 30 (the switch folds before allocation);
// the walk as `while (next(&iterator) && definition->map_id != map_id) {}` with the selection after it on
// `iterator.datum` 27 (80 B, not retail's rotated loop; the head unchanged); that with the pool stored before the guard
// 25 (layout only, the same direct EBX load); the guard joined with `&& data` 33 (84 B); `if (map_id == NONE) return;`
// with `return` after the selection 30. All restored.
// M3 lane 3 r296 (H2M_FAST with 0x2c9a58, matched unless noted): the walk (iterator loop and selection) as a file-local
// `__forceinline` helper taking (list, map id by value) 30 (same code), the id as `long const &` 30 (same code), the
// helper plain `inline` 91 (23 B: it stays out of line and this function is expanded into 0x2c9a58, which scores 8);
// the id declared `long const` 30; the loop's compare written `map_id == definition->map_id` 30 (all the 30s the same
// direct EBX load).
// M3 lane 13 r144 (h2m fast with 0x2c9a58, matched in each): the id assigned through a non-const reference bound to
// it (`long &saved_map_id = map_id;`) 30; the if/else two-definition id with the iterator's datum index stored from
// `iterator.index` (one NONE literal fewer) 36 (87 B: NONE still in ECX, the NONE arm not threaded); the id left
// uninitialised and set under a test of the field, the walk guarded by a second test of the field, 30; the guard as
// `map_id ^ NONE` 32 (83 B, `not` and `test`); as `map_id - NONE` 9 (82 B: the one-based `lea`/`test` form, the load
// still straight into EBX). All restored.
// M3 lane 1 r156 (h2m fast with 0x2c9a58, matched in each): on the NONE-default id (re-measured 13, match-only: NONE
// cached in EAX for the compare and both iterator stores, the id loaded straight into EBX): the iterator's datum index
// stored from `iterator.index` 13; the loop compare reading the field again 13; the iterator declared at function scope
// 13; the id typed `dword` 13; the iterator's two NONE stores chained with the default at the top (`map_id =
// iterator.index = iterator.datum_index = NONE;`) 13 (the stores then precede the guard, NONE still in EAX).
// M3 lane 1 r158 (h2m fast with 0x2c9a58, matched in each): the guard and the walk in a file-local `__forceinline`
// (list, id) helper called with the field 30; the iterator set up at the top ahead of the id read 29 (layout only:
// its two NONE stores move ahead of the load, the id still straight into EBX); `return` in place of `break` at the hit
// 30; `__assume(map_id != NONE)` inside the guarded block 30; the guard written `NONE != map_id` 30; the iterator first
// with the NONE-default id 15 (match-only base: NONE cached in EAX, the id loaded straight into EBX).
// M3 lane 8 r226 (h2m fast with 0x2c9a58, matched in each): the id stored or read through a reference bound to it or to
// a first copy (store through the reference with the guard or the loop compare on the local, the guard through the
// reference, a block copy read through it; six forms) 30 each; a second definition under a repeated `map_id == NONE`
// test inside the guard (`map_id = 0`), also with the test against `iterator.index`, 30/30 (the inner test folds before
// copy propagation); the first local reused in the loop for each entry's map id with the walk on a copy 30 (all the
// 30s the same direct EBX load); the if/else two-definition id with 0 in the invalid arm and the walk guarded by the
// field 37 (88 B). Diagnostics (arms of equal value, not keepable): `long saved = field; if (saved != NONE) map_id =
// saved; else map_id = field;` with the walk under `if (saved != NONE)` 27 (81 B, retail's length: `this` to EDI, the
// field into EAX, `mov ebx, eax` ahead of the `je` as retail, the invalid arm gone, but NONE cached in ECX for the
// compare and both iterator stores), with the walk under `if (map_id != NONE)` 26 (81 B); those with the iterator's NONE
// stores chained or the datum index stored from `iterator.index` 27/26 (NONE still cached: two tests and two stores);
// with a named bool for both tests 32 (86 B: NONE no longer cached, `cmp eax, -1` and both `or` stores as retail, but
// the bool is built with setne and tested). Reading: retail's copy ahead of the branch is what two definitions of equal
// value on the two paths give once they are merged; retail's three immediate NONE uses mean its source tests the id
// once, so the second definition comes without a second NONE test.
// HELD (not kept, a ruled-out form held as a patch): the same two definitions selected by a test that
// has nothing to do with the id, `long saved = field; if (coop) map_id = saved; else map_id = field;` with the walk
// under `if (saved != NONE)` and compared against map_id, MATCH (fast and plain; the caller 0x2c9a58 and the file's
// other functions still match). The selecting test and its branch leave no code once both arms are the same copy,
// and NONE then has retail's three immediate uses. It is an if/else whose two arms give the same value, which the
// 10-30 ruling reverts even with a match, so the body stays as it was. With both arms reading the field (no `saved`
// copy) the arms merge before copy propagation, 30. What a natural form needs: the id copied from an earlier read
// on one path and read from the field again on another, the two paths joining ahead of the guard.
// M3 lane 13 r157 (fast with 0x2c9a58, matched in each): the id assigned again from the field under `if (coop)` after
// its initialiser (diagnostic) 37 (90 B, the coop test stays); 1, 2, 4 or 8 initialised dead locals at the top 30 each; the
// definition pointer declared at the guard block's top and assigned in the loop 30 (same code). Allocator view: with the id
// assigned inside a guard on the field the copy is propagated and one value covers the entry block and the loop (so the load
// goes straight to EBX); in the NONE-default form NONE is a register value with four references and no single forced
// register or ranking choice gives retail's head. A retail scan for a scratch load, `cmp -1` and a copy to a callee-saved
// register finds this function only.
// M3 lane 7 r229 (fast with 0x2c9a58, matched in each): v1 calls this only when the list is not in coop mode, so a
// coop test here would always see false. Forms: the id reset to NONE when the list has no pool (`if (!data) map_id =
// NONE;`) 37 (86 B, the pool test stays); the id as a loop variable, `while (map_id != NONE) { walk; map_id = NONE; }`
// 30 (the reset folds); the guard as an early return with the walk's id copied from the saved id after the iterator's
// set-up 30 (propagated); the NONE default set from a block-scoped saved id, then the guard on the id 30 (the repeated
// test folds); the guard with a redundant `map_id >= 0` 33 (84 B). All the 30s the same direct EBX load.
// M3 lane 6 r245 (h2m fast with 0x2c9a58, matched in each): the walk inside `do { if (map_id == NONE) break; ... }
// while (false)` 30; the loop compare through a `long const *` to the id local 30 (diagnostic); a `const` definition
// pointer named in the loop with the compare written id first 30; the guard on the field, the id read inside it and read
// again after the iterator's set-up 30 (the second read folds); the iterator at function scope with `if (map_id ==
// NONE) return;` and `return` at the hit 30 (all the same direct EBX load). A forced-ranking search (12 decisions) moves
// nothing below 20, and that only by forcing a register for a temporary this build does not have: retail's head is a
// separate load temporary copied into the id, a difference in the intermediate code, not in register choice.
// M3 lane 6 r246 (h2m fast with 0x2c9a58 and 0x2c9ac4, both matched in each; control 30): the map entry bound to an
// `s_map_entry const &` for the lookup's argument 30; the iterator declared at the top with its index store ahead of
// the id read and the other two stores in the guard 30 (first difference +0x6); the lookup's result kept as its own
// return type and read through the definition view at the compare 30; the matched datum index named before the
// selection 30; the walk's call tested `!= false` 30 (all the same direct EBX load). Re-measured: the iterator's stores
// pool, datum index, index 29; `return` at the hit 30; `if (map_id == NONE) return; else` 30; the iterator by
// aggregate initialiser 13 (84 B, the extra datum store).
// M3 lane 15 r150 (h2m fast with 0x2c9a58, matched in each; control 30). Allocator view: the id is one candidate (EBX,
// priority 16) defined by the load itself, so no ranking choice gives retail's EAX temporary and copy. Forms: the id as
// `coop ? NONE : field` 38 (89 B, the coop test stays); the field read, then `if (coop) map_id = NONE;` 42 (91 B); a
// fallback to the saved block's copy of the field when the current one is NONE 41 (90 B: both loads straight into EBX);
// the id NONE unless the preferences are initialised 36 (89 B, the flag test leads); the field read into a `dword` and
// converted into the long id 30 (same code: the conversion is propagated).
// M3 lane 2 r157 (h2m fast with 0x2c9a58, matched in each; control 30): the id held in a file-local enum type with a NONE
// enumerator 30; the field read through the preferences global's address (`(&globals)->current...`) 30; the guard as
// `if (map_id == NONE) goto done;` with the walk unnested and the label at the end (single exit) 30; the definition
// pointer declared at the top and assigned in the loop 30; re-measured the iterator at function scope ahead of the id 30
// (all the same direct EBX load). Diagnostic: global optimisation off from the marker on 45 (94 B; 0x2c9a58 26).
// M3 lane 1 r177 (fast screen with 0x2c9a58, matched in each; control 30): with the iterator set up first, the if/else
// two-definition id taking its invalid arm from the iterator's stored index (no NONE literal there) 37 (87 B), from its
// stored datum index 37 (87 B), with the two NONE stores chained 37 (87 B); the same with the walk guarded by the field
// 34 (85 B); the id defaulted from the iterator's stored index and set from the field when valid 15 (80 B, a
// conditionally set value, match-only). All restored.
// M3 lane 1 r178 (fast screen with 0x2c9a58, matched in each; control 30; allocator view: the id is one candidate, 16, B1
// +12 and the loop compare +6, coloured first with only EDI/EBX free across its calls, so no split piece reaches EAX):
// the iterator's stores ordered datum index, index, pool 29 and datum index, pool, index 29 (two stores move, the id
// still straight into EBX); the id declared, then assigned on the next line 30; a pool local read from the list at the
// top ahead of the id 30; the guard as `if (~map_id)` 32 (83 B, `not`/`test`). All restored.
// M3 lane 6 r255 (fast screen with 0x2c9a58 and 0x2c9ac4, both matched in each; control 30): the id from a file-local
// inline getter of the saved map id, called at the declaration: the getter reading the field into a local and
// returning NONE or it from two returns 30; testing the field and returning it again or NONE 36 (87 B); returning
// `id != NONE ? id : NONE` 36 (87 B); a NONE-defaulted result set from the local when valid 30; a bool getter writing
// the local through an out pointer under `if (getter(&map_id))` 30 (the 30s the same direct EBX load: an inlined
// return value is propagated like a plain read). All restored.
// M3 lane 2 r164 (fast screen with 0x2c9a58, matched in each; control 30): diagnostics, restored: the id read through a
// 32-bit bit-field overlay of the field (a load the optimiser simplifies late) 30, the id as `field ^ 0` 30 (both the
// same direct EBX load); the iterator set up first with `if (map_id == NONE) return;`, the walk unnested and `return` at
// the hit 29; the iterator first with the id bound as a `long const &` to the field 29; the iterator first with no id
// local (the field read at the guard and the loop compare) 29 (the 29s layout only: the two NONE stores move ahead of the
// load, which still goes straight into EBX). All restored.
// M3 lane 2 r165 (fast screen with 0x2c9a58, matched in each; control 30): the id copied into place by a 4-byte
// memcpy from the field 30; a named bool for the guard (`bool has_saved_map = map_id != NONE;`) 30; the field read into
// a saved id and copied into the walk's id inside the guard 30 (the 30s the same direct EBX load). Diagnostics, not
// kept: the guard as `map_id + 1 != 0` 9 (82 B) and as `(dword)map_id + 1` 9 (82 B): the test then runs on a scratch
// temporary (`lea eax, [ebx + 1]; test eax, eax`) and `this` moves to EDI ahead of it as in retail, but the load still
// goes straight into EBX. All restored.
// M3 lane 2 r166 (fast screen with 0x2c9a58, matched in each; control 30): a negative id clamped to NONE ahead of the
// guard 37 (86 B, the `test`/`jge` stays); `register` on the id 30; the id read through a const reference bound to the
// current preferences block 30; the loop compare against the field itself (main's guard and local kept) 30 (the field
// load is shared across the loop's calls, so the walk still compares EBX); diagnostic, not kept: `map_id = NONE;` after
// the selection 30 (removed as dead before allocation). A forced-ranking search (17 single decisions) leaves 20 at best,
// by moving a temporary this build does not have. All restored.
// M3 lane 1 r184 (fast screen with 0x2c9a58 and 0x2c9ac4, matched in each unless noted; control 30; allocator view
// re-read: the id is one candidate, 16, defined by the load in the entry block, coloured first with EDI/EBX free; a
// forced-ranking search over twelve single decisions gives 20 at best, by moving a temporary). Forms: the hit clearing
// the id with the loop as `while (map_id != NONE && next(&iterator))` re-measured 35 (88 B; 0x2c9a58 8); the guard as a
// switch with a NONE case and the walk in the default 30; a bool for the guard read from the field ahead of the id's
// read 30; the iterator's pool stored first, the test on the field and the id assigned inside it with the two NONE
// stores 27 (80 B; the id still loaded straight into EBX); the loop compare through a file-local inline predicate
// taking the entry and the id 32 (78 B). All restored.
// M3 lane 7 r245 (fast screen with 0x2c9a58, matched in each; control 30). Allocator view: on main the id is one
// candidate (16) coloured first into EBX; on the if/else two-definition form the field's load is a candidate of its own
// (20, EAX) copied into the id (EBX) as in retail, and NONE is a candidate too (9: five references, ECX), but a
// forced-ranking search on that form (31 single decisions, NONE among them forced out of a register) leaves it at 36 at
// best, so its cost there is the unthreaded NONE arm, not NONE's register. Forms: the if/else two-definition id with
// the iterator's NONE stores chained and the walk guarded by the field 33 (85 B); a ternary id from a named copy of the
// field with the stores chained 36 (87 B); the id assigned inside the field test with an `else map_id = NONE;` after
// the walk 30 (the dead arm goes); the `== NONE`-first if/else id with the stores chained 13 (80 B, the NONE-default
// code); the if/else id with the pool stored first and the stores chained 36 (87 B). All restored.
// M3 lane 11 r185 (fast screen with 0x2c9a58, matched in each unless noted; control 30): the guard negated with an empty
// first arm and the walk in the else 30; the looked-up entry and definition named in the loop body with `return` at the
// hit 30; the id bound as a `long const &` to the field 30 (the three the same direct EBX load); the iterator declared at
// function scope ahead of the id with `if (map_id == NONE) return;` and the walk unnested, `return` at the hit 30;
// re-measured the found flag in the loop condition 40 (90 B); the entry read from the list's pool by the iterator's
// absolute index 53 (100 B; 0x2c9a58 8). All restored.
// M3 lane 11 r187 (fast screen with 0x2c9a58 and 0x2c9ac4, both matched in each; control 30): the id assigned inside
// the guard, `if ((map_id = field) != NONE)`, 30; no id local, the guard on the field and the loop compare reading
// the field through a named definition pointer 30; a saved id for the guard with the walk's id set in a `for`
// loop's first clause 30; a `const` pointer to the current preferences block for the guard and the loop compare 30;
// the id from a file-scope inline accessor called at the guard and in the loop compare (no local) 30; the hit kept
// in a found flag with the selection after the loop 30 (all the same direct EBX load). All restored.
// M3 lane 5 r266 (fast screen with 0x2c9a58 and 0x2c9ac4, both matched in each; control 30). The other reader of the
// field (0x19a864, matched) has two real definitions of its id and loads straight into ESI, and the compare-then-copy
// shape of 0x11a570's family comes from an id that a call redefines inside its loop, so neither names a source form
// for this head. Forms: the id started from the first read and read again from the field under a test of the list's
// pool, no else (`if (!data) map_id = field;`), guard on the first read 33 (85 B) and on the id 33 (the pool test
// stays: only an if/else of equal copies is dropped); the id read again from the field when the first read is NONE,
// guard on the id 33 (85 B: the field into EAX and copied to EBX as retail, but the copy ahead of the compare, both
// tests on EBX and NONE cached in ECX); the same second read with the guard on the first read 30 (the dead arm goes
// early, the direct EBX load); the two adjacent preference fields copied by value as a two-long record with the id its
// first member, guard on the id 37 (88 B: the id still straight into EBX, the other member copied to the frame), guard
// on the record's member 37, the record returned by value from a file-local inline 37 (the three the same code). The
// id through a 64-bit value truncated back: one truncation, at the declaration or from a first local that the guard
// reads, signed or unsigned, or a 64-bit read of the field for the walk's id beside a plain read for the guard, 30 each
// (five spellings, the direct EBX load: a single truncation folds at once); a signed 64-bit local truncated at the guard
// and again for the walk 31 (85 B: the field into EAX, `cdq`, a copy to EBX, the high half stored), with no id local 31;
// the unsigned local 12 (84 B, not kept: the id straight into EBX, the zero high half stored), with no id local 12; the
// id itself 64-bit 55 (99 B; 0x2c9a58 8). Diagnostic (equal arms, the held form's shape on another test): the two
// definitions selected by the list's pool pointer 4 at 81 B (retail's head, but the pool is then loaded into ECX ahead
// of the branch and kept for the iterator's store). All restored.
// Searching the current iterator and selecting on success scores 30. Returning the matching handle from the
// iterator or from a pool search scores 36, also 36 when the pool search checks the saved id before setup.
// Advancing to a resolved map id, a typed entry or a resolved definition scores 33 each. Scanning to the
// matching definition with selection after the scan scores 34. Guarding only the initial advance and carrying
// its success scores 29 (80 bytes; the sentinel stores precede the register saves), 56 with selection after
// skipping mismatches, or 60 carrying the current typed entry. NOT kept: the one-point gain moved the first
// difference to +0x6 and still loaded the saved id into EBX.
// The widget item iterator scores 33; the record iterator, its occupied-slot search form and its bitmap
// walk score 34/34/34. Occupied handles with the salted lookup or its inline form 43/41. Searching absolute
// slots and converting the selected slot to a handle scores 32 at 81 bytes, but the id loads into EBP.
// Resolving the saved map first scores 44 for definition identity or 60 for its key; with the widget
// iterator and definition identity 40, or the record iterator and definition key 57. The identity
// comparison tests the saved id in EAX, but EBX receives the lookup result.
// Initially absent observed key with iterator-handle selection 37, returning on exhaustion 36.
// Carry the resolved definition or observed key and selected handle 49/36. Salt the selected absolute
// slot inline or through the shared conversion 38/39. Recover the slot from the matched item 45.
// Resolve each iterated candidate by its salted handle or by its occupied absolute slot 37/37.
// The observed-key scan keeps the saved id in EBX and changes the caller. Resolving each iterated item adds a lookup.
// M3 lane 4 r284 (fast screen with 0x2c9a58 and 0x2c9ac4, both matched in each; control 30): the id as a `for`
// variable reset to NONE in the increment (a second definition, threaded away) 30; the id in its own block with
// `if (map_id == NONE) return;` and the iterator at function scope 30; the id assigned by a comma expression in the
// guard 30; the guard also testing the list's pool 33 (84 B); a NONE arm that assigns NONE again with the walk in the
// else 30 (the 30s the same direct EBX load). Re-measured: the iterator declared first 30, the NONE-default id 13,
// `map_id = NONE;` after the selection 30, `continue` on a mismatch with `return` at the hit 33. All restored.
// M3 lane 8 r262 (fast screen with 0x2c9a58 and 0x2c9ac4, matched in each; control 30). A forced-ranking search finds no
// range-cut decision here (one colour pass, three picks), so retail's EAX temporary and copy need a second value for the
// id in the source, not an allocator choice. On the NONE-default id (re-measured 13, 80 B, match-only): the loop compare
// written id first 14; the iterator's stores ordered datum index, index, pool 13; `return` at the hit 13; the id typed
// dword 13; the pool stored first 15 (the id still loaded straight into EBX, NONE in EAX). Body unchanged.
// Optional pool for the datum walk 39, guarding its pool member 33. Optional first occupied
// handle 39, first absolute position 59, bounded absolute range 54, counted live handles 63.
// Publishing the optional pool's hit after the scan 47, retaining an absolute slot through
// publication 60. Optional pool with record iterator 18 at 81 bytes. NOT kept: the iterator
// frame shrinks to 0xc and its pointer-returning step replaces the retail boolean call.
// M3 lane 12 r216 (fast screen with 0x2c9a58, matched in each; control 30): the id read through a non-const reference
// to the preferences' current block 30; the iterator declared and fully set up first, then the NONE-default id set
// under a test of the field and the walk guarded by the id 15 (80 B, NOT kept: a conditionally set value, and the
// iterator set up ahead of the guard; NONE kept in EAX for the compare and both iterator stores, the id loaded
// straight into EBX); `long map_id;` declared beside the iterator and assigned as its own statement 30; the looked-up
// definition's map id named before the hit test 30; the iterator set up first and the id assigned after it 29 (the
// stores move ahead of the load, the id still straight into EBX). Allocator reading: the id ranks 16 (B1 def and test,
// the loop compare), `this` 5, all blocks weight 1, so the id takes EBX whole; retail's EAX head needs a second value
// in the source, as earlier rounds found. All restored.
// Using the list admitted by the saved key scored 37. Carrying the matched list, alone or with its
// handle, scored 30/30. Retiring the key on exhaustion scored 33. Consuming the list on a hit scored 41,
// clearing it on exhaustion 27 at 86 bytes. Skipping mismatches with a live key scored 67. Guarded
// advances with the receiver, the admitted receiver or its key scored 66/70/74. Guarding setup before
// retiring the receiver scored 33. Admitting the receiver on the first advance with direct selection,
// selection after mismatches or a refreshed receiver scored 48/51/57. NOT kept: the 27 form grew past
// retail and still loaded the preference into EBX.
// M3 lane 5 r276 (fast screens with 0x2c9a58 and 0x2c9ac4, matched in each; control 30): the id read through a
// `(dword)` conversion 30; `if (field != NONE) map_id = field; else return;` ahead of the walk 30 (one definition,
// propagated into the EBX load); the guard written `(dword)map_id != (dword)NONE` 30; the if/else two-definition id
// re-measured 36 (87 B), with `do {} while (false);` between it and the guard 36 (NONE in ECX, the NONE arm's guard
// kept); that id with its arms swapped (`== NONE` first, no default) 13 (80 B: folded to one definition, NONE in EAX,
// the known NONE-default code). Body unchanged.
// One-based search keys admitted in biased or native form scored 30/24, decoding at a biased
// guard's native comparison 39. Inverted keys with encoded or native admission scored 27/33. Resolving only matching
// list keys through the item or saved ID scored 41/38, skipping mismatches before lookup 35.
// Validating the definition before comparing its item or carrying the resolved item scored 34/40.
// Selecting its surviving handle scored 32. Decoding at native comparison scored 30/43,
// comparing the one-based distance or full complement 26/45. The native guard with an inverted
// key reproduces the EAX test and EBX copy but retains a NOT before the branch.
// NOT kept: the 24 form grew to 85 bytes and computed the carried key with LEA.
// M3 lane 6 r276 (h2m fast with 0x2c9a58 and 0x2c9ac4, matched in each; control 30): the id declared `long const` with
// direct initialisation 30; the walk as `for (; next(&iterator); )` 30 (both the same direct EBX load). Diagnostics, not
// kept: 32, 150 or 300 initialised dead locals at the top 30 each (the head is not a symbol-count state); the held
// equal-valued two-definition form re-measured, still a byte MATCH with both companions matched (held as before).
// The saved-map load still goes straight to EBX. Caching the last rejected list key, resolved key,
// item or definition scored 49/48/58/57 with immediate selection, 49/52/63/62 with selection after
// the scan. Skipping a whole equal-key run by its list or resolved key scored 83/84, publishing after
// the run 101/99. The latter two load and test the preference in EAX but take the receiver on the
// stack. Gating the saved key on pool occupancy or slot extent scored 43/43, checking the preference
// first 41/41. First-advance and subsequent-advance admission of the requested ID scored 38 with
// immediate selection, 45 with a saved handle.
// Scanning live salts with immediate or deferred slot selection scored 37/47 with the saved-map
// guard and 56/63 with an empty range for NONE. A packed scan for dense pools with a salt-checked
// sparse path scored 103/114 and 121/132. Resolving the saved key or the first matching list key
// after traversal scored 42/48 with the iterator handle, 37/37 with its item, 45/47 with a saved
// handle and 32/34 with a saved item. The saved-item forms kept the 0x10 frame and direct EBX load.
// M3 lane 13 r190 (fast screen with 0x2c9a58, matched in each; control 30): the iterator's address taken once into a
// pointer passed only to the step call 30; that with `if (map_id == NONE) return;`, the walk unnested and `return` at the
// hit 30; the entry and the looked-up definition named as in the file's map-list builder, with the hit's datum index
// named 30; the iterator at function scope with its pool stored ahead of the guard and its two NONE stores inside it 29
// (layout only, the id still straight into EBX); the walk ended by a selected index in the loop condition 41 (89 B).
// All restored.
// Four-byte comparison with the catalogue or saved key first scored 33/33 for immediate
// selection, 43/43 with a retained datum, 39/32 with the iterator left on a hit, and
// 41/41 with the matched definition retained. Copying each examined key for a native
// comparison scored 36 with the current or saved datum, comparing the copied bytes 62/62.
// The direct byte comparison loaded and tested the preference in EAX but gave it a stack
// slot at EBP-4 in a 0x14 frame. Retail carries it in EBX in a 0x10 frame.
// Testing the previous catalogue definition, list entry or salted handle at the loop head
// scored 33/27/54. Resolving preference and row at one call site scored 62/70/68 by identity
// and 69/76/69 by key for immediate selection, a saved handle or a saved definition.
// Resolving after the first advance instead scored 75/83/81 and 97/104/97.
// NOT kept: the list-entry form gained three at 84 bytes and still loaded the ID into EBX.
// M3 lane 16 r230 (H2M_FAST with 0x2c9a58 and 0x2c9ac4, matched in each; control 30): combinations of earlier partial
// forms. The iterator's pool stored first, then a `long const` id and `if (map_id == NONE) return;` ahead of the two
// NONE stores 27 (layout only, the id still straight into EBX); that with the id as a `long const &` bound to the field
// 27; the NONE-default id with the pool stored first at the top 15 (NONE cached in EAX; match-only); the NONE-default id
// with the NONE stores chained, the compare written id first and `return` at the hit 16; the if/else two-definition id
// with the pool and index stored first and the datum index taken from `iterator.index` 37 (87 B). All restored.
// Catalogue difference at the row, at the saved-key guard or at both scored 20/9/26. Selecting the
// surviving iterator or a saved handle scored 39/41. Carrying the difference, comparing both keys
// at one site or selecting immediately scored 43/43/28. Sort-order equivalence at the guard, row or
// both scored 31/33/37, skipping greater rows 33, mixed sort and difference tests 34/29, one search
// from the absent key 43. One fill for both invalid indices or a fill per index scored 30/35.
// Moving the initial pool cursor by named fields or as a whole scored 30/49. An absent candidate
// with the pair fill or complete cursor scored 31/52, a preference and pool-count guard 56/71.
// NOT kept: the 9 form loads the key into EBX and tests EBX+1 in EAX. The 20 form adds a row
// load and subtraction to the loop. Retail compares the saved key in EAX and the row in memory.
// M3 lane 6 r286 (h2m fast with 0x2c9a58 and 0x2c9ac4, matched in each unless noted; control 30). Finding: retail's
// head is what this build gives when the id is copied first and the guard reads the field again (`long map_id =
// field; if (field != NONE)`) and the link-time compiler cannot assume that the walk's callees leave the preferences
// field unchanged. Diagnostics (other functions edited, restored at once): with a call to an empty stub added to
// 0x19c5f0's own body that form is retail's code row for row at 81 B (1: the call row to the edited callee), and
// with the stub call added to 0x16bc00 instead (the iterator step's callee) it is a byte MATCH with both companions
// matched; without either edit the same form is 30 (the field then lives in EBX across the walk and the copy merges
// with it). On the image with 0x19c5f0 edited: main's form 30 (one value, the direct EBX load); the guard on the
// field with the id copied inside the block 13 (81 B, the copy after the branch); of 0x19c5f0's 19 callers only
// 0x194660 changes (44: it reloads its count local after each call where retail reads it once, so retail knew that
// 0x19c5f0 writes through no pointer). An opaque stub call inside the walk with main's form 20 (85 B, direct EBX
// load), with the guard on the field and the copy inside 33 (86 B: the EAX load and compare, the copy after the
// branch); the field's address passed to an opaque function after the walk 39 (90 B, direct EBX load: an escaping
// address alone does not end the field's register life). Forms on the unedited image, each 30 and the same code: the
// guard on the field with the copy inside the block; the copy first with the guard on the field; both reads through
// a file-local inline getter returning the current preferences block's address (copy first with the guard on the
// field, or main's shape); that address held in a pointer local for both reads; both reads by raw offset from the
// preferences global. LEAD: no spelling is missing here; in retail one of the walk's calls ends the field's register
// life, which this build's link-time view of 0x19c5f0 and 0x16bc00 does not (both are matched leaves here, so why
// retail's compiler did not see through them is open). BLOCKED-BY 0x19c5f0 and 0x16bc00 in that sense. Body unchanged.
// M3 lane 4 r307 (reduced-image screen with 0x2c9a58 and 0x2c9ac4, MATCH in each; control 30), following lane 6
// r286's lead (a walk callee that this build sees as writing no memory): forms in the walk's callees, each callee
// screened with it. 0x6b380's body as a call of the header's data_datum_iterator_next_called 30 (0x6b380 110: it
// becomes a 5-byte jump); its found branch through the header's data_datum_iterator_set_current 30 (0x6b380 32, 90
// B); 0x16bc00's bitmap test through bit_vector_test 30 (0x16bc00 MATCH, same code). Diagnostics (not keepable, a
// pointer to a whole local): 0x16bc00 storing its result through a pointer to its own local 30, 0x6b380 storing its
// datum that way 30 (both callees MATCH): a store through a pointer to the callee's own local does not change what
// this caller assumes; only lane 6's opaque call did. Body unchanged; callees unchanged.
// @retail 0x2c9a73
void c_custom_game_maps_list::select_last_map()
{
	long map_id = global_preferences_globals.current.unknown16c;

	if (map_id != NONE)
	{
		s_data_datum_iterator iterator;

		iterator.index = NONE;
		iterator.datum_index = NONE;
		iterator.data = data;
		while (data_datum_iterator_next(&iterator))
		{
			if (((s_map_definition *)function_19c5f0(((s_map_entry *)iterator.datum)->map_id))->map_id == map_id)
			{
				select_datum(iterator.datum_index);
				break;
			}
		}
	}
}

// @retail 0x2c9a58
void c_custom_game_maps_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	if (!coop)
	{
		select_last_map();
	}
}

/* shows the map's name */
// @retail 0x2c9ac4
void c_custom_game_maps_list::v20(c_class_1a2c81 *widget, long index)
{
	long datum = widget_item(widget)->value70;

	if (datum != NONE)
	{
		s_entry_c *map = function_19c5f0(((s_map_entry *)data->data)[datum & 0xffff].map_id);
		c_class_1a2c81 *text = widget->find_child(6, 0, false);

		if (text)
		{
			wchar_t *name = localized_short_name_get((s_localized_short_name *)map);

			text->function_22f52e()->set_text(name);
		}
	}
}

// @retail 0x2c9b17
void c_custom_game_maps_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_map_entry *map = &((s_map_entry *)data->data)[*item & 0xffff];

		if (coop)
		{
			function_148044(v11(), v12(), 0xb4);
		}
		else
		{
			function_19a6f2(NONE, map->map_id);
			get_screen()->start_animation(3);
		}
	}
}

// @retail 0x2c9c12
c_difficulty_list::c_difficulty_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_difficulty_list::handle_item),
	alternate(false),
	value2a1(false)
{
	data = user_interface_data_new("difficulty list", 4, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

void function_121100(long *value);
void function_1210a0(long *value);
void function_24c1c5(c_widget *widget, char direction);

/* focuses the difficulty last played */
// @retail 0x2c9cad
void c_difficulty_list::v1()
{
	long difficulty;
	long i;

	((c_widget *)this)->c_widget::v9();
	if (alternate)
	{
		function_121100(&difficulty);
	}
	else
	{
		function_1210a0(&difficulty);
	}
	for (i = difficulty; i > 0; i--)
	{
		function_24c1c5((c_widget *)this, 1);
	}
}

// @retail 0x2c9ce7
void c_difficulty_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);
	long string_handle;

	switch (((short)widget_item(widget)->value70))
	{
	case 0:
		string_handle = 0x400028e;
		break;
	case 1:
		string_handle = 0x60000b8;
		break;
	case 2:
		string_handle = 0x600028f;
		break;
	case 3:
		string_handle = 0x9000290;
		break;
	default:
		string_handle = NONE;
		break;
	}
	text->function_253b1a(string_handle);
}

void function_148d42(long value);
bool function_19a76d(short index);
void function_1210c0(long value);
void function_121060(long value);
c_class_1473c9 *__stdcall function_2b1467(s_screen_parameters *parameters);
extern bool g_54e7cc;
bool function_592f0(void);

/* the screen the level select loads (its +0x610) */
struct s_screen_view_610
{
	byte unknown000[0x610];
	long value610;
};

/* the campaign's difficulty: starts the level, or goes on to choose it */
// @retail 0x2c9d38
void c_difficulty_list::handle_item(s_controller_reference **controller, long *item)
{
	long index = *item & 0xffff;
	long difficulty = index < 0 ? 0 : (index > 3 ? 3 : index);

	function_148d42(difficulty);
	g_54e7cc = false;
	if (function_592f0())
	{
		function_19a76d((short)difficulty);
	}
	if (alternate)
	{
		function_1210c0(difficulty);
		get_screen()->start_animation(3);
	}
	else
	{
		s_screen_parameters parameters;
		s_screen_view_610 *screen;

		function_121060(difficulty);
		parameters.field_c = 0;
		function_149f49((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)function_2b1467);
		screen = (s_screen_view_610 *)parameters.load(&parameters);
		screen->value610 = 0;
	}
}

// @retail 0x2cb23f
c_choose_player_color_list::c_choose_player_color_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_choose_player_color_list::handle_item)
{
	value2a0 = 0;
	data = user_interface_data_new("choose player color list", 18, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2cb30a
void c_choose_player_color_list::handle_item(s_controller_reference **controller, long *item)
{
	short color = *(short *)item;
	long value = 0;

	if (color >= -1 && color < 18)
	{
		value = color;
	}
	g_54e5d0.settings.colors[value2a0] = (byte)value;
	function_14800c(v11(), v12());
}

// @retail 0x2cb3e0
c_choose_model_list::c_choose_model_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_choose_model_list::handle_item)
{
	data = user_interface_data_new("choose model list", 2, 4);
	function_16b790(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2cb4a2
void c_choose_model_list::handle_item(s_controller_reference **controller, long *item)
{
	g_54e5d0.settings.model = *(byte *)item;
	if (!function_153850(&g_54e5d0.settings.model))
	{
		g_54e5d0.settings.model = 0;
	}
	function_14800c(v11(), v12());
}

/* ---- the campaign level select screen and its list ---- */

struct s_entry_b;
struct s_entry_a;
s_entry_b *function_19c1f0(long key);
s_record_pool *function_19c670();
s_entry_a *function_19c270(long key0, long key1);
long function_1910d9(void);
long player_slot_get_single_profile_index(void);
bool function_124770(long profile_index);
bool function_592f0(void);
void function_19040d(long value);
bool __stdcall function_163890(char const *field_8_5, long a);
c_class_1473c9 *__stdcall function_2bb3ed(s_screen_parameters *parameters);
struct s_localized_name;
struct s_localized_description;
wchar_t *localized_name_get(s_localized_name *definition);
wchar_t *localized_description_get(s_localized_description *definition);
struct s_type_7ba8e9;
s_type_7ba8e9 *function_137550(long group_index, short bitmap_index);
struct s_widget_view_2b0a;
void function_2b0a7b(s_widget_view_2b0a *widget, s_type_7ba8e9 *bitmap);


/* a campaign level's definition: its map id, its picture and its scenario */
struct s_campaign_level
{
	long campaign_id;
	long map_id;
	char field_8_5[4];
	long bitmap_tag_index;
};

/* the standard marker on a constructor (docs/DECOMPILING.md): (1) retail
   keeps the plain thiscall here (`this` in ecx, both arguments pushed,
   `ret 8`); without the marker LTCG passes `this` in edi, and with it the
   two callers 0x2b130a and 0x2b13b3 match. (2) retail holds no reference to
   its address and both callers are LTCG code; retail's LTCG kept the
   default convention because the constructor lies on a call cycle through
   0x18f1c0, which is still a stub here. (3) tried: a virtual destructor,
   five body shapes, register pressure, probe callers sorted first or last,
   and a throwaway LTCG 0x18f1c0 that closed the cycle (it fixed 0x1483c3
   but not this one): `this` stayed in edi in every one. */
// @retail 0x2c4ea0 standard
c_campaign_level_handles_list::c_campaign_level_handles_list(word user_flags, bool alternate) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_campaign_level_handles_list::handle_item)
{
	this->alternate = alternate;
	*(volatile bool *)&unlocked = false;
	s_data_datum_iterator iterator;

	s_record_pool *levels = function_19c670();
	long last_level = function_190565();

	bool const *alternate_reference = &alternate;
	if (*alternate_reference && last_level <= 0x68)
	{
		last_level = 0x68;
	}
	g_54e7c0 = 1;
	data = user_interface_data_new("campaign level handles", levels->high_water_index, 8);
	function_16b790(data);
	iterator.index = NONE;
	iterator.datum_index = NONE;
	iterator.data = levels;
	while (data_datum_iterator_next(&iterator))
	{
		s_map_entry *level = (s_map_entry *)iterator.datum;

		if (!this->alternate || level->map_id >= 0x69)
		{
			s_map_entry *item = &((s_map_entry *)data->data)[record_pool_allocate(data) & 0xffff];
			s_campaign_level *definition = (s_campaign_level *)function_19c1f0(level->map_id);

			item->downloaded = level->downloaded;
			item->map_id = level->map_id;
			last_map_id = level->map_id;
			if (definition && definition->bitmap_tag_index != NONE)
			{
				function_23625d(definition->bitmap_tag_index);
			}
			if (level->map_id > last_level)
			{
				break;
			}
		}
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c4fd7 deleting c_campaign_level_handles_list

// @retail 0x2c4ff5
void c_campaign_level_handles_list::v1()
{
	long map_id = function_1910d9();

	((c_widget *)this)->c_widget::v9();
	if (map_id <= last_map_id)
	{
		s_data_datum_iterator iterator;

		iterator.index = NONE;
		iterator.datum_index = NONE;
		iterator.data = data;
		while (data_datum_iterator_next(&iterator))
		{
			if (map_id == ((s_map_entry *)iterator.datum)->map_id)
			{
				select_datum(iterator.datum_index);
				break;
			}
		}
	}
}

/* shows the level's name */
// @retail 0x2c5049
void c_campaign_level_handles_list::v20(c_class_1a2c81 *widget, long index)
{
	long datum = widget_item(widget)->value70;

	if (datum != NONE)
	{
		s_entry_b *level = function_19c1f0(((s_map_entry *)data->data)[datum & 0xffff].map_id);

		if (level)
		{
			c_class_1a2c81 *text = widget->find_child(6, 0, false);
			wchar_t *name = localized_name_get((s_localized_name *)level);

			text->function_22f52e()->set_text((word *)name);
		}
	}
}

/* plays the level */
// @retail 0x2c509c
void c_campaign_level_handles_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		long profile_index = player_slot_get_single_profile_index();

		if (profile_index != NONE)
		{
			if (function_124770(profile_index))
			{
				unlocked = true;
			}
			else
			{
				dialog_ok_show(1, 0x80, 4, 1 << (*controller)->controller_index, 0, 0);
			}
		}
		if (unlocked || alternate)
		{
			s_campaign_level *level = (s_campaign_level *)function_19c270(1, ((s_map_entry *)data->data)[*item & 0xffff].map_id);

			char const *name = level->field_8_5;
			g_54e7c4 = level->map_id;
			if (function_592f0())
			{
				long map_id = *(volatile long *)&level->map_id;
				function_19a6f2(1, map_id);
			}
			function_19040d(level->map_id);
			function_163890(name, 0);
			if (alternate)
			{
				get_screen()->start_animation(3);
			}
			else
			{
				s_screen_parameters parameters;

				parameters.field_c = 0;
				function_149f49((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index, 5, 4, (long)function_2bb3ed);
				parameters.load(&parameters);
			}
		}
	}
}

// @retail 0x2c51a2
void c_level_select_screen::v3()
{
	s_map_entry *datum = (s_map_entry *)record_pool_lookup(list.data, list.get_focused_datum());

	if (datum)
	{
		s_campaign_level *level = (s_campaign_level *)function_19c1f0(datum->map_id);

		if (level)
		{
			c_class_1a2c81 *bitmap = find_child(8, 0, false);
			c_class_1a2c81 *text = find_child(6, 2, false);

			if (bitmap)
			{
				function_2b0a7b((s_widget_view_2b0a *)bitmap, function_137550(level->bitmap_tag_index, 0));
			}
			word *description = (word *)localized_description_get((s_localized_description *)level);
			text->function_22f52e()->set_text(description);
		}
	}
	c_class_1a2c81::v3();
}

/* ---- the game engine variant category list ---- */

long __stdcall function_120e70(byte *buffer);
bool __stdcall function_215f40(long arg_9db745, byte *buffer);
long function_212380(long arg_9db745, long controller_index, byte *buffer);
bool function_212bc0(long file_index, s_game_variant *variant);
void function_148aa3(long error, word controller_flags);
void function_238c21(long controller, long type, word *name, long maximum_count);
c_class_1473c9 *__stdcall function_2ca4cd(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca525(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca580(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca5d8(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca630(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca68b(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca6e3(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca73b(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca796(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca7ee(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca846(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca8a1(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca8f9(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca951(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2ca9ac(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2caa04(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2caa5c(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2caab7(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2cab0f(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2cab67(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2cabc2(s_screen_parameters *parameters);

// @retail 0x2c55f8
c_game_engine_variant_category_list::c_game_engine_variant_category_list(word user_flags) :
	c_class_1474e8(user_flags),
	edit_settings(false),
	create(false),
	edit_alternate(false),
	handler(this, (list_item_method)&c_game_engine_variant_category_list::handle_item)
{
	data = user_interface_data_new("game engine variant category list", 9, 4);
	function_16b790(data);
	list_item_add(this, 0);
	list_item_add(this, 1);
	list_item_add(this, 3);
	if (!g_54d598.value08)
	{
		list_item_add(this, 4);
	}
	list_item_add(this, 6);
	list_item_add(this, 7);
	if (!g_54d598.value08)
	{
		list_item_add(this, 8);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c573b deleting c_game_engine_variant_category_list

// @retail 0x2c5759
void c_game_engine_variant_category_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	if (!edit_settings && !create && !edit_alternate)
	{
		select_variant_engine();
	}
}

/* whether an item stands for this game engine */
static __forceinline bool variant_category_is_game_engine(short item, long arg_9db745)
{
	bool result;

	switch (item)
	{
	case 0:
		result = arg_9db745 == 2;
		break;
	case 1:
		result = arg_9db745 == 4;
		break;
	case 3:
		result = arg_9db745 == 3;
		break;
	case 4:
		result = arg_9db745 == 7;
		break;
	case 6:
		result = arg_9db745 == 1;
		break;
	case 7:
		result = arg_9db745 == 9;
		break;
	default:
		result = arg_9db745 == 8;
		break;
	}
	return result;
}

// @retail 0x2c5782
void c_game_engine_variant_category_list::select_variant_engine()
{
	s_game_variant variant;

	if (function_120e70((byte *)&variant) != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (function_2b2327(&iterator))
		{
			if (variant_category_is_game_engine(((s_list_item_datum *)iterator.item)->item, variant.field_xcb8724))
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

// @retail 0x2c5823
void c_game_engine_variant_category_list::v20(c_class_1a2c81 *widget, long index)
{
	s_list_item_text table[7];

	table[0].item = 0;
	table[0].string_handle = 0x600010f;
	table[1].item = 1;
	table[1].string_handle = 0x4000237;
	table[2].item = 3;
	table[2].string_handle = 0x7000110;
	table[3].item = 4;
	table[3].string_handle = 0xa000113;
	table[4].item = 6;
	table[4].string_handle = 0x3000439;
	table[5].item = 7;
	table[5].string_handle = 0x700010e;
	table[6].item = 8;
	table[6].string_handle = 0xb000115;
	function_24c75c(this, widget, table, 0, 7);
}

// @retail 0x2c5897
void c_game_engine_variant_category_list::handle_item(s_controller_reference **controller, long *item)
{
	s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

	if (datum)
	{
		short type = datum->item;

		if (create)
		{
			long arg_9db745;
			byte buffer[0x100];
			s_game_variant variant;
			long file_index;

			switch (type)
			{
			case 0:
				arg_9db745 = 1;
				break;
			case 1:
				arg_9db745 = 2;
				break;
			case 3:
				arg_9db745 = 4;
				break;
			case 4:
				arg_9db745 = 5;
				break;
			case 6:
				arg_9db745 = 7;
				break;
			case 7:
				arg_9db745 = 8;
				break;
			default:
				arg_9db745 = 9;
				break;
			}
			g_55c154 = 0;
			if (function_215f40(arg_9db745, buffer) &&
				(file_index = function_212380(arg_9db745, (*controller)->controller_index, buffer)) != NONE &&
				function_212bc0(file_index, &variant))
			{
				g_54e49c = file_index;
				memcpy(&g_54e4a0, &variant, sizeof(g_54e4a0));
				function_238c21((*controller)->controller_index, 5, g_54e4a0.name, 0x20);
			}
			else
			{
				function_148aa3(g_55c154, user_flags);
			}
		}
		else
		{
			s_screen_parameters parameters;

			parameters.field_c = 0;
			long const &controller_mask = 1 << (*controller)->controller_index;
			function_149f49((s_message *)&parameters, 0, 0, controller_mask, 5, 4, 0);
			switch (type)
			{
			case 0:
				if (edit_settings)
					parameters.load = function_2ca4cd;
				else if (edit_alternate)
					parameters.load = function_2ca580;
				else
				{
					parameters.load = function_2ca525;
					parameters.a = 3;
				}
				break;
			case 1:
				if (edit_settings)
					parameters.load = function_2ca5d8;
				else if (edit_alternate)
					parameters.load = function_2ca68b;
				else
				{
					parameters.load = function_2ca630;
					parameters.a = 3;
				}
				break;
			case 3:
				if (edit_settings)
					parameters.load = function_2ca6e3;
				else if (edit_alternate)
					parameters.load = function_2ca796;
				else
				{
					parameters.load = function_2ca73b;
					parameters.a = 3;
				}
				break;
			case 4:
				if (edit_settings)
					parameters.load = function_2ca7ee;
				else if (edit_alternate)
					parameters.load = function_2ca8a1;
				else
				{
					parameters.load = function_2ca846;
					parameters.a = 3;
				}
				break;
			case 6:
				if (edit_settings)
					parameters.load = function_2ca8f9;
				else if (edit_alternate)
					parameters.load = function_2ca9ac;
				else
				{
					parameters.load = function_2ca951;
					parameters.a = 3;
				}
				break;
			case 7:
				if (edit_settings)
					parameters.load = function_2caa04;
				else if (edit_alternate)
					parameters.load = function_2caab7;
				else
				{
					parameters.load = function_2caa5c;
					parameters.a = 3;
				}
				break;
			default:
				if (edit_settings)
					parameters.load = function_2cab0f;
				else if (edit_alternate)
					parameters.load = function_2cabc2;
				else
				{
					parameters.load = function_2cab67;
					parameters.a = 3;
				}
				break;
			}
			parameters.load(&parameters);
		}
	}
}

/* ---- the clan member privileges list ---- */

struct s_window_manager_754;
struct s_window_manager_df6;
void function_14896e(s_window_manager_754 *a, s_window_manager_df6 *b);
void __stdcall function_2393ae(long controller, long privilege);

/* the list waiting for the dialog's answer */
c_clan_member_privileges_list *g_51ecd0;

// @retail 0x2c6824
c_clan_member_privileges_list::c_clan_member_privileges_list(word user_flags) :
	c_class_1474e8(user_flags),
	handler(this, (list_item_method)&c_clan_member_privileges_list::handle_item)
{
	privilege = 1;
	data = user_interface_data_new("clan member privileges", 4, 4);
	function_16b790(data);
	list_item_add(this, 0);
	list_item_add(this, 1);
	list_item_add(this, 2);
	list_item_add(this, 3);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2b53a7
c_clan_member_privileges_list::~c_clan_member_privileges_list()
{
	g_51ecd0 = 0;
}

/* the clan member the screens are about (the window manager keeps it at a
   two-byte aligned offset, so it is packed) */
#pragma pack(push, 4)
struct s_clan_member
{
	unsigned __int64 xuid;
	byte unknown08[0x1c - 0x08];
	long privilege;
	byte unknown20[0x94 - 0x20];
};
#pragma pack(pop)

// @retail 0x2c6905
void c_clan_member_privileges_list::v1()
{
	((c_widget *)this)->c_widget::v9();
	select_current_privilege();
}

// @retail 0x2c6915
void c_clan_member_privileges_list::select_current_privilege()
{
	byte clan[0x6a4];
	s_clan_member member;

	function_14896e((s_window_manager_754 *)clan, (s_window_manager_df6 *)&member);
	if (member.xuid)
	{
		switch (member.privilege)
		{
		case 0:
			select_item(0);
			break;
		case 1:
			select_item(1);
			break;
		case 2:
			select_item(2);
			break;
		case 3:
			select_item(3);
			break;
		}
	}
}

// @retail 0x2c6966
void c_clan_member_privileges_list::v20(c_class_1a2c81 *widget, long index)
{
	s_list_item_text table[4];

	table[0].item = 0;
	table[0].string_handle = 0x40002c6;
	table[1].item = 1;
	table[1].string_handle = 0x60002c7;
	table[2].item = 2;
	table[2].string_handle = 0xd0002c8;
	table[3].item = 3;
	table[3].string_handle = 0x90002c9;
	function_24c75c(this, widget, table, 0, 4);
}

/* the dialog's answer: gives the member the privilege */
// @retail 0x2c69b3
bool __stdcall function_2c69b3(long controller)
{
	if (g_51ecd0)
	{
		function_2393ae(controller, g_51ecd0->privilege);
		g_51ecd0->get_screen()->start_animation(3);
	}
	return true;
}

// @retail 0x2c69e4
void c_clan_member_privileges_list::handle_item(s_controller_reference **controller, long *item)
{
	if (*item != NONE)
	{
		s_list_item_datum *datum = (s_list_item_datum *)record_pool_lookup(data, *item);

		if (datum)
		{
			privilege = datum->item;
			g_51ecd0 = this;
			dialog_choice_show(1, 0xa6, 4, 1 << (*controller)->controller_index, function_2c69b3, 0, 0);
		}
	}
}

/* a player color, passed by value */
struct s_player_color
{
	char index;
};

long player_color_get_string_id(s_player_color color);

/* shows the color's name */
// @retail 0x2cb2d5
void c_choose_player_color_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		s_player_color color;

		color.index = (char)widget_item(widget)->value70;
		text->function_253b1a(player_color_get_string_id(color));
	}
}

long player_emblem_list_get_string_id(byte index);
long player_model_get_string_id(long model);

// @retail 0x2cb0d3
void c_choose_emblem_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		text->function_253b1a(player_emblem_list_get_string_id((byte)widget_item(widget)->value70));
	}
}

// @retail 0x2cb470
void c_choose_model_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);

	if (text)
	{
		text->function_253b1a(player_model_get_string_id(widget_item(widget)->value70 & 0xffff));
	}
}

/* shows the setting's name and the edited profile's value of it */
// @retail 0x2c8548
void c_controller_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *name = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);
	c_text_widget_45a5e0 *value = (c_text_widget_45a5e0 *)widget->find_child(6, 1, false);
	long name_handle;
	long value_handle;

	switch ((short)widget_item(widget)->value70)
	{
	case 0:
		name_handle = 0x130003dd;
		switch (g_54e5d0.settings.thumbstick_layout)
		{
		case 0:
			value_handle = 0x7000001;
			break;
		case 1:
			value_handle = 0x80002f5;
			break;
		case 2:
			value_handle = 0x60002f6;
			break;
		case 3:
			value_handle = 0xf0002f7;
			break;
		default:
			value_handle = 0;
			break;
		}
		break;
	case 1:
		name_handle = 0xf0003de;
		switch (g_54e5d0.settings.button_layout)
		{
		case 0:
			value_handle = 0x7000001;
			break;
		case 1:
			value_handle = 0x90003e4;
			break;
		case 2:
			value_handle = 0x50003e5;
			break;
		case 3:
			value_handle = 0xb0003e6;
			break;
		default:
			value_handle = 0;
			break;
		}
		break;
	case 2:
	{
		byte sensitivity = g_54e5d0.settings.look_sensitivity;

		name_handle = 0x100003df;
		switch (sensitivity < 1 ? (short)1 : (sensitivity > 10 ? (short)10 : (short)sensitivity))
		{
		case 1:
			value_handle = 0x120003cf;
			break;
		case 2:
			value_handle = 0x120003d0;
			break;
		case 3:
			value_handle = 0x120003d1;
			break;
		case 4:
			value_handle = 0x120003d2;
			break;
		case 5:
			value_handle = 0x120003d3;
			break;
		case 6:
			value_handle = 0x120003d4;
			break;
		case 7:
			value_handle = 0x120003d5;
			break;
		case 8:
			value_handle = 0x120003d6;
			break;
		case 9:
			value_handle = 0x120003d7;
			break;
		case 10:
			value_handle = 0x130003d8;
			break;
		default:
			value_handle = 0;
			break;
		}
		break;
	}
	case 3:
		name_handle = 0xb0003e0;
		value_handle = TEST_FIELD_BIT(g_54e5d0.settings.controller_flags.invert_look) ? 0x6000308 : 0x7000309;
		break;
	case 4:
		name_handle = 0xb0003e1;
		value_handle = TEST_FIELD_BIT(g_54e5d0.settings.controller_flags.auto_level) ? 0x6000308 : 0x7000309;
		break;
	case 5:
		name_handle = 0x90003e2;
		value_handle = TEST_FIELD_BIT(g_54e5d0.settings.controller_flags.vibration) ? 0x3000182 : 0x2000181;
		break;
	default:
		name_handle = NONE;
		value_handle = 0;
		break;
	}
	if (name)
	{
		name->function_253b1a(name_handle);
	}
	if (value)
	{
		value->function_253b1a(value_handle);
	}
}

long player_emblem_foreground_get_string_id(byte index);
long player_emblem_background_get_string_id(byte index);

/* shows the setting's name and the edited profile's value of it */
// @retail 0x2c8bf5
void c_multiplayer_settings_edit_list::v20(c_class_1a2c81 *widget, long index)
{
	c_text_widget_45a5e0 *name = (c_text_widget_45a5e0 *)widget->find_child(6, 0, false);
	c_text_widget_45a5e0 *value = (c_text_widget_45a5e0 *)widget->find_child(6, 1, false);

	if (name && value)
	{
		switch ((short)widget_item(widget)->value70)
		{
		case 0:
			name->function_253b1a(0xc0002f8);
			value->function_253b1a(player_model_get_string_id((char)g_54e5d0.settings.model));
			break;
		case 4:
			name->function_253b1a(0x120002fc);
			value->function_253b1a(player_color_get_string_id(*(s_player_color *)&g_54e5d0.settings.colors[3]));
			break;
		case 3:
			name->function_253b1a(0x120002fb);
			value->function_253b1a(player_color_get_string_id(*(s_player_color *)&g_54e5d0.settings.colors[2]));
			break;
		case 2:
			name->function_253b1a(0x120002fa);
			value->function_253b1a(player_color_get_string_id(*(s_player_color *)&g_54e5d0.settings.colors[1]));
			break;
		case 1:
			name->function_253b1a(0x120002f9);
			value->function_253b1a(player_color_get_string_id(*(s_player_color *)&g_54e5d0.settings.colors[0]));
			break;
		case 5:
			name->function_253b1a(0x110002fd);
			value->function_253b1a(player_emblem_foreground_get_string_id(g_54e5d0.settings.unknown11d[0]));
			break;
		case 6:
			name->function_253b1a(0x110002fe);
			value->function_253b1a(player_emblem_background_get_string_id(g_54e5d0.settings.unknown11d[1]));
			break;
		}
	}
}

char *function_148d73();
long map_location_progress_get(char const *map_name);
void function_28950();

// @retail 0x2c52af
void c_level_select_screen::v2()
{
    if (*(long *)((byte *)this + 0x610) == 0)
    {
        char *map_name = function_148d73();
        if (map_name && map_location_progress_get(map_name) == 1)
            function_163890(map_name, 0);
    }
    c_class_1a2c81::v2();
    function_28950();
}

void network_session_manager_leave_session_a(bool close);
void network_session_manager_leave_session_b(bool close);
void function_1906b4();
void __stdcall function_18f1c0(long reason);

// @retail 0x2c55c4
bool __stdcall function_2c55c4(long unused)
{
    network_session_manager_leave_session_a(true);
    network_session_manager_leave_session_b(true);
    if (!function_148044(5, 4, 0xb))
    {
        function_1906b4();
        function_18f1c0(0);
    }
    return true;
}

void function_2b10a3(dword const *appearance, c_class_2b0b5e *widget, long type);
