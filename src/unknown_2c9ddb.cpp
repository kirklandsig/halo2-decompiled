// @flags /O1 /Oi /Gr
/* UNKNOWN_2C9DDB.CPP: the custom game profile screen (vtable 0x45d6f8),
   which lists the saved variants of one game type, and its list (vtable
   0x45d768). The 21 create functions are the screen for each game type, in
   three modes. */

#include "unknown_11c920.h"
#include "screen_widgets.h"
#include "unknown_234c64.h"
#include "user_interface_lists.h"
#include "unknown_19b516.h"
#include "saved_game_storage.h"

void function_148a58();

/* unknown_2b116a.cpp */
struct s_list_item_iterator
{
	byte *item;
	s_record_pool_iterator iterator;
};

bool function_2b2327(s_list_item_iterator *iterator);

/* the last variant saved (lane L, not decompiled yet) */
long __stdcall function_120e70(byte *buffer);
/* a variant's name (not decompiled yet) */
word *function_215b50(long variant, word *buffer);

/* the variant being edited and the one chosen last */
long g_50933c;



/* an item of the list's data */
struct s_variant_item
{
	short salt;
	short value2;
	long variant;
	long string_handle;
};

#include "unknown_19b510.h"
#include "unknown_13fd90.h"

bool function_212bc0(long file_index, s_game_variant *variant);
bool __stdcall function_215f40(long type, byte *buffer);
long function_212380(long type, long controller_index, byte *buffer);
void ui_game_variant_build_default(s_game_variant *variant, long type);
void function_148aa3(long error, word controller_flags);
long saved_game_file_type_from_variant(s_game_variant *variant);
void function_238c69(long controller, long mode, long type, word *name, long maximum_count);
bool __stdcall function_19a728(s_game_variant *variant);
bool __stdcall function_2cb001(long controller_index);
c_class_1473c9 *__stdcall function_2baae7(s_screen_parameters *parameters);
c_class_1473c9 *__stdcall function_2bb31d(s_screen_parameters *parameters);

/* opens, deletes, selects or creates a saved game variant from the list */
// @retail 0x2ca284
void c_class_2c9e69::handle_item(s_controller_reference **controller, long *item)
{
	if (*item == NONE) return;

	s_variant_item *entry = &((s_variant_item *)data->data)[*item & 0xffff];
	byte name[0x100];
	long selected = entry->variant;
	if (selected != NONE && !(flag_a && (bool)(((dword)entry->variant >> 21) & 1)))
	{
		if (entry->value2 != NONE)
		{
			s_game_variant variant;
			if (function_212bc0(selected, &variant))
			{
				s_screen_parameters parameters;
				if (flag_a)
				{
					g_54e49c = entry->variant;
					g_54e4a0 = variant;
					parameters.field_c = 0;
					function_149f49((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index,
						3, 4, (long)function_2baae7);
					parameters.load(&parameters);
				}
				else if (flag_b)
				{
					parameters.field_c = 0;
					function_149f49((s_message *)&parameters, 0, 0, 1 << (*controller)->controller_index,
						5, 4, (long)function_2bb31d);
					parameters.load(&parameters);
				}
				else
				{
					function_19a728(&variant);
					get_screen()->start_animation(3);
				}
				return;
			}
			flag_c = true;
			g_50933c = entry->variant;
		}
		else g_50933c = selected;
		dialog_choice_show(1, 0x79, 4, 1 << (*controller)->controller_index, function_2cb001, 0, 0);
		return;
	}
	g_55c154 = 0;
	if (function_215f40(game_type, name))
	{
		long saved = function_212380(game_type, (*controller)->controller_index, name);
		if (saved != NONE)
		{
			s_game_variant variant;
			selected = entry->variant;
			if (selected == NONE)
			{
				if (function_212bc0(saved, &variant))
				{
					g_54e49c = saved;
					g_54e4a0 = variant;
					ui_game_variant_build_default(&g_54e4a0, game_type);
					long maximum_count = 0x20;
					unicode_string_copy(g_54e4a0.name, variant.name, maximum_count);
					function_238c69((*controller)->controller_index, 5,
						saved_game_file_type_from_variant(&g_54e4a0), g_54e4a0.name, maximum_count);
					return;
				}
			}
			else if (function_212bc0(selected, &variant))
			{
				g_54e49c = saved;
				g_54e4a0 = variant;
				g_54e4a0.flags &= ~1;
				function_238c69((*controller)->controller_index, 7,
					saved_game_file_type_from_variant(&g_54e4a0), g_54e4a0.name, 0x20);
				return;
			}
		}
	}
	function_148aa3(g_55c154, user_flags);
}


/* the custom game profile screen (vtable 0x45d6f8) */
class c_custom_game_profile_screen : public c_screen_with_menu
{
public:
	c_custom_game_profile_screen(long screen_id, long a, long b, word user_flags);

	virtual void v3();
	virtual void v17();
	__declspec(noinline) void update_variant_info();
	virtual screen_load_proc get_load_proc();

	c_class_2c9e69 list;
	long game_type;
	bool flag_a;
	bool flag_b;
};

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

// @retail 0x2c9ddb
c_custom_game_profile_screen::c_custom_game_profile_screen(long screen_id, long a, long b, word user_flags) :
	c_screen_with_menu(screen_id, a, b, user_flags, &list),
	list(user_flags),
	game_type(1),
	flag_a(false),
	flag_b(false)
{
}

// @retail 0x2c9e26
void c_custom_game_profile_screen::v17()
{
	list.game_type = game_type;
	list.flag_a = flag_a;
	list.flag_b = flag_b;
}

// @retail 0x2c9e4b deleting c_custom_game_profile_screen
// @retail 0x2c9e9f destructor c_custom_game_profile_screen
// @retail 0x2c9f55 deleting c_class_2c9e69
// @retail 0x2c9e69 destructor c_class_2c9e69

// @retail 0x2c9eb4
c_class_2c9e69::c_class_2c9e69(word user_flags) :
	c_class_1474e8(user_flags),
	game_type(1),
	value49a0(NONE),
	value49a4(NONE),
	flag_a(false),
	flag_b(false),
	flag_c(false),
	handler(this, (list_item_method)&c_class_2c9e69::handle_item)
{
	data = user_interface_data_new("custom game profile list", 0x1066, sizeof(s_variant_item));
	function_16b790(data);
	delegate_register(&item_handlers, &handler);
}

// @retail 0x2c9f73
void c_class_2c9e69::v1()
{
	fill_and_select_first();
	function_148a58();
	((c_widget *)this)->c_widget::v9();
	if (!flag_a && !flag_b)
	{
		select_last_variant();
	}
}

// @retail 0x2c9fa2
void c_class_2c9e69::select_last_variant()
{
	byte buffer[0x130];
	long variant = function_120e70(buffer);

	if (variant != NONE)
	{
		s_list_item_iterator iterator;

		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.iterator.data = data;
		while (function_2b2327(&iterator))
		{
			if (((s_variant_item *)iterator.item)->variant == variant)
			{
				select_datum(iterator.iterator.datum_index);
				break;
			}
		}
	}
}

/* shows the item's variant name */
// @retail 0x2c9ff4
void c_class_2c9e69::v20(c_class_1a2c81 *item, long unused)
{
	long datum = ((c_class_14750b *)item)->value70;
	c_text_widget_45a5e0 *text = (c_text_widget_45a5e0 *)item->find_child(6, 0, false);
	c_class_1a2c81 *icon = item->find_child(8, 2, false);

	if (datum != NONE)
	{
		s_variant_item *entry = &((s_variant_item *)data->data)[datum & 0xffff];

		if (entry->variant == NONE)
		{
			if (text)
			{
				text->function_253b1a(0x120001db);
			}
			if (icon)
			{
				icon->value6e = false;
			}
		}
		else
		{
			if (text)
			{
				word name[0x80];

				function_215b50(entry->variant, name);
				text->function_22f52e()->set_text(name);
			}
			if (icon)
			{
				icon->value6e = false;
			}
		}
	}
}

// @retail 0x2ca091
void c_class_2c9e69::v3()
{
	if (value49a4 != NONE && g_54e49c == NONE || flag_c && g_50933c == NONE)
	{
		fill_and_keep_focus();
		flag_c = false;
	}
	value49a4 = g_54e49c;
	((c_widget *)this)->c_widget::v11();
}

// @retail 0x2ca225
void c_class_2c9e69::fill_and_select_first()
{
	fill();
	select_datum(record_pool_next_used(data, NONE));
}

// @retail 0x2ca244
void c_class_2c9e69::fill_and_keep_focus()
{
	long index = get_focused_datum() & 0xffff;

	fill();
	if (index < 0)
	{
		index = 0;
	}
	else if (index > data->actual_count - 1)
	{
		index = data->actual_count - 1;
	}
	select_datum(index_to_datum_index(data, index));
}

// @retail 0x2cac1a
screen_load_proc c_custom_game_profile_screen::get_load_proc()
{
    if (game_type != 1) {
        if (game_type != 2) {
            if (game_type > 4) {
                if (game_type != 5) {
                    if (game_type > 7) {
                        if (game_type != 8) {
                            if (flag_a) return function_2cab0f;
                            if (flag_b) return function_2cabc2;
                            return function_2cab67;
                        } else {
                            if (flag_a) return function_2caa04;
                            if (flag_b) return function_2caab7;
                            return function_2caa5c;
                        }
                    } else {
                        if (flag_a) return function_2ca8f9;
                        if (flag_b) return function_2ca9ac;
                        return function_2ca951;
                    }
                } else {
                    if (flag_a) return function_2ca7ee;
                    if (flag_b) return function_2ca8a1;
                    return function_2ca846;
                }
            } else {
                if (flag_a) return function_2ca6e3;
                if (flag_b) return function_2ca796;
                return function_2ca73b;
            }
        } else {
            if (flag_a) return function_2ca5d8;
            if (flag_b) return function_2ca68b;
            return function_2ca630;
        }
    } else {
        if (flag_a) return function_2ca4cd;
        if (flag_b) return function_2ca580;
        return function_2ca525;
    }
}

/* the create functions: the screen for one game type */

// @retail 0x2ca4cd
c_class_1473c9 *__stdcall function_2ca4cd(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 1;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca525
c_class_1473c9 *__stdcall function_2ca525(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 1;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca580
c_class_1473c9 *__stdcall function_2ca580(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 1;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca5d8
c_class_1473c9 *__stdcall function_2ca5d8(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 2;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca630
c_class_1473c9 *__stdcall function_2ca630(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 2;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca68b
c_class_1473c9 *__stdcall function_2ca68b(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 2;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca6e3
c_class_1473c9 *__stdcall function_2ca6e3(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 4;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca73b
c_class_1473c9 *__stdcall function_2ca73b(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 4;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca796
c_class_1473c9 *__stdcall function_2ca796(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 4;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca7ee
c_class_1473c9 *__stdcall function_2ca7ee(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 5;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca846
c_class_1473c9 *__stdcall function_2ca846(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 5;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca8a1
c_class_1473c9 *__stdcall function_2ca8a1(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 5;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca8f9
c_class_1473c9 *__stdcall function_2ca8f9(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 7;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca951
c_class_1473c9 *__stdcall function_2ca951(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 7;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2ca9ac
c_class_1473c9 *__stdcall function_2ca9ac(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 7;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2caa04
c_class_1473c9 *__stdcall function_2caa04(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 8;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2caa5c
c_class_1473c9 *__stdcall function_2caa5c(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 8;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2caab7
c_class_1473c9 *__stdcall function_2caab7(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 8;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2cab0f
c_class_1473c9 *__stdcall function_2cab0f(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 9;
	screen->flag_a = true;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2cab67
c_class_1473c9 *__stdcall function_2cab67(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xd0, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 9;
	screen->flag_a = false;
	screen->flag_b = false;
	screen->function_147f6d(parameters);
	return screen;
}

// @retail 0x2cabc2
c_class_1473c9 *__stdcall function_2cabc2(s_screen_parameters *parameters)
{
	c_custom_game_profile_screen *screen = new c_custom_game_profile_screen(0xf, parameters->a, parameters->b, parameters->user_flags);

	screen->m6c = true;
	screen->game_type = 9;
	screen->flag_a = false;
	screen->flag_b = true;
	screen->function_147f6d(parameters);
	return screen;
}


#include <string.h>
#include "unknown_19d220.h"
void __stdcall function_215900(long controller, long type, word *capacity, long *indices, bool include_cached);
bool function_212bc0(long file_index, s_game_variant *variant);
long function_19fd00(long index);
void function_24c0c4(c_widget *widget);

// @retail 0x2ca0d9
void c_class_2c9e69::fill()
{
    long indices[0x1065];
    word count = 0x1065;
    function_215900(get_controller_index(), game_type, &count, indices, true);
    record_pool_release_all(data);
    memset(variants, 0xff, sizeof(variants));
    if (flag_a)
    {
        long index = record_pool_allocate(data);
        s_variant_item *item = &((s_variant_item *)data->data)[index & 0xffff];
        item->variant = NONE;
        item->value2 = 0;
        item->string_handle = 0x1b000289;
    }
    long i = 0;
    long limit = count < 0x1065 ? count : 0x1065;
    for (; i < limit; ++i)
    {
        long index = record_pool_allocate(data);
        s_variant_item *item = &((s_variant_item *)data->data)[index & 0xffff];
        long file_index = indices[i];
        item->value2 = 0;
        item->variant = file_index;
        item->string_handle = 0x0400021c;
        s_game_variant variant;
        if (function_212bc0(indices[i], &variant) && (bool)(((dword)indices[i] >> 21) & 1))
        {
            char value = *((char *)&variant + 3);
            long clamped = value < 0 ? 0 : (value > 100 ? 100 : value);
            if (clamped == value)
                item->string_handle = function_19fd00(value);
        }
        variants[i] = index;
    }
    function_24c0c4((c_widget *)this);
}

void __stdcall function_148b27(long index);

// @retail 0x2cb001
bool __stdcall function_2cb001(long unused)
{
    /* retail keeps the unused argument, so it returns with ret 4 */
    long const *unused_reference = &unused;
    (void)unused_reference;
    function_148b27(g_50933c);
    g_50933c = NONE;
    return true;
}

void function_253af2(c_class_1a2c81 *widget, word *string);
void __stdcall function_253b65(c_class_1a2c81 *widget, long string_handle);
struct s_widget_view_2b0a;
void function_2b0a14(s_widget_view_2b0a *widget, short frame);

// @retail 0x2caf0f
void c_custom_game_profile_screen::update_variant_info()
{
    long selected = list.get_focused_datum();
    s_record_pool *data = list.data;
    if (selected != NONE && data)
    {
        s_variant_item *entry = &((s_variant_item *)data->data)[selected & 0xffff];
        if (entry)
        {
            c_class_1a2c81 *saved = find_child(6, 6, false);
            c_class_1a2c81 *bitmap = find_child(8, 2, false);
            c_class_1a2c81 *name = find_child(6, 3, false);
            c_class_1a2c81 *description = find_child(6, 4, false);
            bool is_saved = false;
            if (entry->variant != NONE && (bool)(((dword)entry->variant >> 21) & 1))
                is_saved = true;
            if (saved) saved->value6e = is_saved;
            if (bitmap) bitmap->value6e = false;
            if (name)
            {
                if (entry->variant == NONE)
                    function_253b65(name, 0x120001db);
                else
                {
                    word text[128];
                    function_215b50(entry->variant, text);
                    function_253af2(name, text);
                }
            }
            if (description) function_253b65(description, entry->string_handle);
        }
    }
}

// @retail 0x2cad45
void c_custom_game_profile_screen::v3()
{
    c_text_widget_45a5e0 *title = (c_text_widget_45a5e0 *)find_child(6, 2, false);
    c_text_widget_45a5e0 *help = (c_text_widget_45a5e0 *)find_child(6, 5, false);
    c_class_1a2c81 *bitmap = find_child(8, 4, false);
    if (title) title->value6e = true;
    if (help) help->value6e = true;
    if (bitmap) bitmap->value6e = true;
    switch (game_type)
    {
    case 8:
        if (title) title->function_253b1a(0x180001ce);
        if (help) help->function_253b1a(0x110001d8);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 7);
        break;
    case 7:
        if (title) title->function_253b1a(0x210001cd);
        if (help) help->function_253b1a(0x1a0001d7);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 6);
        break;
    case 1:
        if (title) title->function_253b1a(0x170001c7);
        if (help) help->function_253b1a(0x100001d1);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 0);
        break;
    case 4:
        if (title) title->function_253b1a(0x180001ca);
        if (help) help->function_253b1a(0x110001d4);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 3);
        break;
    case 2:
        if (title) title->function_253b1a(0x210001c8);
        if (help) help->function_253b1a(0x1a0001d2);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 1);
        break;
    case 3:
    case 5:
    case 6:
        if (title) title->function_253b1a(0x1b0001cb);
        if (help) help->function_253b1a(0x140001d5);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 4);
        break;
    case 9:
        if (title) title->function_253b1a(0x1c0001cf);
        if (help) help->function_253b1a(0x150001d9);
        if (bitmap) function_2b0a14((s_widget_view_2b0a *)bitmap, 8);
        break;
    }
    update_variant_info();
    c_class_1a2c81::v3();
}
