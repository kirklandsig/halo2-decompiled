// @flags /O1 /Gr
/* The dialogs that report an error or ask a question. Each shows the title and message of its definition.
   Start at dialog_ok_show for an "ok" button or dialog_choice_show for two choices, each with its own
   optional callback. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"
#include "window_manager.h"
#include "localized_string_tables.h"
#include "record_pool.h"

/* The labels of a dialog by their index among the screen's labels. Label 1 is the subtitle, and label 2 is the
   first text of the pane. */
enum
{
	_dialog_title_label = 0,
	_dialog_message_label = 2
};

// The definition numbers choices from one; zero leaves the initial focus alone.
enum
{
	_dialog_focus_unspecified = 0,
	_dialog_focus_first,
	_dialog_focus_second
};

/* The items of a dialog's list (pool slots, numbered from zero). */
enum
{
	_dialog_first_choice = 0,
	_dialog_second_choice,
	k_dialog_choice_count
};

/* The texts of the choices when the dialog's definition has none of its own. */
enum
{
	_text_dialog_ok = 0xf000146,
	_text_dialog_cancel = 0x13000147
};

/* The two choices of a dialog as a list, with the callback of each. */
class c_dialog_choice_list : public c_ui_item_list
{
public:
	c_dialog_choice_list(word user_flags);

	virtual void *get_item_data()
	{
		return items;
	}
	virtual long get_item_count();
	virtual void bind_item_row(c_ui_widget *item, long unused);

	void handle_item(s_widget_event_header **controller, long *item);

	c_ui_list_entry items[k_dialog_choice_count];
	dialog_choice_callback first_chosen;
	dialog_choice_callback second_chosen;
	c_list_item_handler handler;
};

/* The dialog with an "ok" button. Pressing it calls chosen if supplied. Otherwise the dialog closes. */
class c_dialog_ok_screen : public c_dialog_screen
{
public:
	c_dialog_ok_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void handle_button(s_widget_event_header **controller, long *item);

	c_menu_push_button button;
	c_list_item_handler handler;
	dialog_choice_callback chosen;
};

/* The dialog with two choices. */
class c_dialog_choice_screen : public c_dialog_screen
{
public:
	c_dialog_choice_screen(long channel, long window_slot, word user_flags);

	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();

	c_dialog_choice_list list;
};

c_ui_screen *__stdcall dialog_ok_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall dialog_choice_screen_load(s_screen_parameters *parameters);

/* Returns the function that makes this screen. A window with a screen history can save it to reopen the screen. */
// @retail 0x19b510
screen_load_proc c_dialog_ok_screen::get_load_proc()
{
	return dialog_ok_screen_load;
}

// @retail 0x19b51d
long c_dialog_choice_list::get_item_count()
{
	return NUMBEROF(items);
}

/* Returns the function that makes this screen, for the screen history. */
// @retail 0x19b521
screen_load_proc c_dialog_choice_screen::get_load_proc()
{
	return dialog_choice_screen_load;
}

/* Opens the "ok" dialog. user_flags has a bit for each controller that can answer. */
// @retail 0x19b527
void dialog_ok_show(long channel, long dialog_id, long window_slot, short user_flags, dialog_choice_callback chosen,
	dialog_update_callback on_update)
{
	s_screen_parameters parameters;
	c_dialog_ok_screen *screen;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, user_flags, channel, window_slot,
		(long)dialog_ok_screen_load);
	screen = (c_dialog_ok_screen *)parameters.load(&parameters);
	if (screen)
	{
		s_dialog_definition definition;

		ui_definition_get_dialog(&definition, dialog_id);
		screen->set_dialog(dialog_id, false);
		screen->chosen = chosen;
		screen->on_update = on_update;
		screen->default_choice = definition.default_choice;
	}
}

/* Opens a two-choice dialog with a callback for the first choice only.
   The second choice closes the dialog. OK and Cancel fill in for missing labels. */
// @retail 0x19b590
void dialog_confirm_show(long channel, long window_slot, short user_flags, dialog_choice_callback first_chosen,
	long dialog_id)
{
	dialog_choice_show(channel, dialog_id, window_slot, user_flags, first_chosen, 0, 0);
}

/* Opens the two-choice dialog. A choice without a callback just closes it. The volatile casts match the original's
   code. */
// @retail 0x19b5af
void dialog_choice_show(long channel, long dialog_id, long window_slot, short user_flags,
	dialog_choice_callback first_chosen, dialog_choice_callback second_chosen, dialog_update_callback on_update)
{
	s_screen_parameters parameters;
	c_dialog_choice_screen *screen;

	parameters.unused0c = 0;
	screen_parameters_initialize(&parameters, 0, 0, user_flags, channel, window_slot,
		(long)dialog_choice_screen_load);
	screen = (c_dialog_choice_screen *)parameters.load(&parameters);
	if (screen)
	{
		s_dialog_definition definition;

		ui_definition_get_dialog(&definition, dialog_id);
		screen->set_dialog(dialog_id, true);
		screen->list.first_chosen = first_chosen;
		screen->list.second_chosen = second_chosen;
		screen->on_update = on_update;
		((c_dialog_screen volatile *)screen)->default_choice = definition.default_choice;
		screen->set_screen_id(((s_dialog_definition const volatile *)&definition)->screen_id);
	}
}

/* Sets up a dialog screen with empty texts, no update callback and no default choice. */
// @retail 0x19b62e abstract
c_dialog_screen::c_dialog_screen(long screen_id, long channel, long window_slot, word user_flags) :
	c_ui_screen(screen_id, channel, window_slot, user_flags),
	dialog_id(0)
{
	// Keep the four buffer addresses together for the original compiler.
	struct
	{
		word *title;
		word *message;
		word *first;
		word *second;
	} buffers = { title, message, first_choice, second_choice };

	buffers.title[0] = 0;
	buffers.message[0] = 0;
	buffers.first[0] = 0;
	buffers.second[0] = 0;
	on_update = 0;
	default_choice = _dialog_focus_unspecified;
}

/* Updates the title and message. The on_update callback runs on every update, even during the
   closing animation. It can change the dialog or return true to start closing it. */
// @retail 0x19b682
void c_dialog_screen::update_tree()
{
	c_ui_widget *title_widget = find_child(_ui_widget_label, _dialog_title_label, false);
	c_ui_widget *message_widget = find_child(_ui_widget_label, _dialog_message_label, false);

	((c_widget *)(void *)this)->widget_update_tree();
	if (title_widget)
		title_widget->widget_get_text()->set_text(title);
	if (message_widget)
		message_widget->widget_get_text()->set_text(message);
	if (on_update && on_update(this, dialog_id) && !ANIMATION_FLAG(animation, _animation_closing_bit))
		start_animation(_widget_animation_close);
}

/* Makes B, Y and Back do nothing. Returns true for them, as if they were handled, and false for any other event.
   This replaces c_ui_screen::on_event, where B and Back ask the window to go back.
   The derived screen can handle these buttons first. */
// @retail 0x19b70b
bool c_dialog_screen::on_event(s_widget_event *event)
{
	bool result = false;

	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_y:
		case _gamepad_button_back:
			result = true;
			break;
		}
	}
	return result;
}

// Loads the dialog's title, message, choice texts and default choice from its definition.
// Both kinds of dialog use the screen's string list if the dialog has none.
// The reference to the unused flag matches the original's code.
// @retail 0x19b72a
void c_dialog_screen::set_dialog(long dialog_id, bool unused)
{
	s_dialog_definition definition;

	bool const *unused_reference = &unused;

	ui_definition_get_dialog(&definition, dialog_id);
	title[0] = 0;
	message[0] = 0;
	first_choice[0] = 0;
	second_choice[0] = 0;
	this->dialog_id = dialog_id;
	if (definition.string_list_index != NONE)
	{
		long string_list_index = definition.string_list_index;

		localized_text_copy(string_list_index, definition.title, title);
		localized_text_copy(string_list_index, definition.message, message);
		localized_text_copy(string_list_index, definition.first_choice, first_choice);
		localized_text_copy(string_list_index, definition.second_choice, second_choice);
	}
	else
	{
		((c_widget *)(void *)this)->screen_get_string(definition.title, title);
		((c_widget *)(void *)this)->screen_get_string(definition.message, message);
		((c_widget *)(void *)this)->screen_get_string(definition.first_choice, first_choice);
		((c_widget *)(void *)this)->screen_get_string(definition.second_choice, second_choice);
	}
	default_choice = definition.default_choice;
}

/* Makes an "ok" dialog and queues it in the window that the parameters name. Returns NULL if allocation
   fails. If no window accepts the request, the function returns the address of a freed screen. */
// @retail 0x19b7f8
c_ui_screen *__stdcall dialog_ok_screen_load(s_screen_parameters *parameters)
{
	c_dialog_ok_screen *screen = new c_dialog_ok_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* Sets up the dialog with its button and no callback. load puts the button on the screen. */
// @retail 0x19b83c
c_dialog_ok_screen::c_dialog_ok_screen(long channel, long window_slot, word user_flags) :
	c_dialog_screen(k_ok_dialog_screen_id, channel, window_slot, user_flags),
	button(0, user_flags),
	handler((c_ui_item_list *)(void *)this, (list_item_method)&c_dialog_ok_screen::handle_button),
	chosen(0)
{
}

// @retail 0x19b895 deleting c_dialog_ok_screen
// @retail 0x19b8d0 destructor c_dialog_ok_screen

/* Adds the OK button, connects it to the choice callback and gives it focus. */
// @retail 0x19b8f9
void c_dialog_ok_screen::load(void *parameters)
{
	// The lookup records missing screen definitions. The original compiler reuses the tag lookup slot for the button
	// pointer.
	c_ui_widget *volatile widget = (c_ui_widget *)ui_definition_get_screen_tag(screen_id);
	widget = &button;
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 1, (c_ui_widget **)&widget, 0, 0 } // one pane with one button and no list
		}
	};

	build(&layout);
	{
		c_ui_widget **parent = &button.parent;

		if (!*parent)
			*parent = this;
	}
	delegate_register(&button.handlers, &handler);
	focus_first_child(&button);
	c_ui_widget::initialize();
}

/* closes the dialog, unless there is a callback and it returns false */
// @retail 0x19b97a
void c_dialog_ok_screen::handle_button(s_widget_event_header **controller, long *item)
{
	bool close;

	if (chosen)
		close = chosen((*controller)->controller_index);
	else
		close = true;
	if (close)
		start_animation(_widget_animation_close);
}

/* The OK dialog consumes B, Y and Back without choosing anything. */
// @retail 0x19b9a7
bool c_dialog_ok_screen::on_event(s_widget_event *event)
{
	return c_dialog_screen::on_event(event);
}

/* Makes a list of two records, one for each choice, and has handle_item called when a player picks one. */
// @retail 0x19b9ac
c_dialog_choice_list::c_dialog_choice_list(word user_flags) :
	c_ui_item_list(user_flags),
	first_chosen(0),
	second_chosen(0),
	handler(this, (list_item_method)&c_dialog_choice_list::handle_item)
{
	// The two record slots identify the choices. The handlers use the low half of the datum index.
	data = user_interface_data_new("error ok/cancel list", k_dialog_choice_count, (long)sizeof(s_list_item_record));
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x19ba48 deleting c_dialog_choice_list
// @retail 0x19ba66 destructor c_dialog_choice_list

/* shows the text of a choice: the dialog's own, or else "ok" for the first and "cancel" for the second */
// @retail 0x19ba9c
void c_dialog_choice_list::bind_item_row(c_ui_widget *item, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(_ui_widget_label, 0, false);

	if (text)
	{
		c_dialog_screen *screen = (c_dialog_screen *)get_screen();
		word *first = screen->first_choice;
		word *second = screen->second_choice;

		switch ((short)((c_ui_list_entry *)item)->datum_index)
		{
		case _dialog_first_choice:
			if (first && *first)
				text->widget_get_text()->set_text(first);
			else
				text->widget_text_set_from_screen(_text_dialog_ok);
			break;
		case _dialog_second_choice:
			if (second && *second)
				text->widget_get_text()->set_text(second);
			else
				text->widget_text_set_from_screen(_text_dialog_cancel);
			break;
		}
	}
}

/* closes the dialog, unless the choice has a callback and it returns false */
// @retail 0x19bb1e
void c_dialog_choice_list::handle_item(s_widget_event_header **controller, long *item)
{
	dialog_choice_callback callback;

	switch ((short)*item)
	{
	case _dialog_first_choice:
		callback = first_chosen;
		break;
	case _dialog_second_choice:
		callback = second_chosen;
		break;
	default:
		__assume(0);
	}
	if (!callback || callback((*controller)->controller_index))
	{
		c_ui_screen *screen = get_screen();
		if (screen)
			screen->start_animation(_widget_animation_close);
	}
}

/* Makes a two-choice dialog and queues it in the window that the parameters name. Returns NULL if the screen
   allocation fails. The constructor assumes the list's record pool allocation succeeds.
   If no window accepts the request, the function returns the address of a freed screen. */
// @retail 0x19bb66
c_ui_screen *__stdcall dialog_choice_screen_load(s_screen_parameters *parameters)
{
	c_dialog_choice_screen *screen = new c_dialog_choice_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

/* Sets up the dialog with its list of choices. load puts the list on the screen. */
// @retail 0x19bba8
c_dialog_choice_screen::c_dialog_choice_screen(long channel, long window_slot, word user_flags) :
	c_dialog_screen(k_choice_dialog_screen_id, channel, window_slot, user_flags),
	list(user_flags)
{
}

// @retail 0x19bbd9 deleting c_dialog_choice_screen
// @retail 0x19bbf7 destructor c_dialog_choice_screen

// Build a single pane containing the choice list.
// @retail 0x19bc0c
void c_dialog_choice_screen::load(void *parameters)
{
	// The lookup records missing screen IDs; the unused result matches the original's code.
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, &list, 0 } // one pane with a list and no buttons
		}
	};

	build(&layout);
	c_ui_widget::initialize();
}

// Gives focus to the dialog's default choice, if it specifies one.
// @retail 0x19bc60
void c_dialog_choice_screen::on_loaded()
{
	if (default_choice)
	{
		if (default_choice == _dialog_focus_first)
			list.select_item(_dialog_first_choice);
		else if (default_choice == _dialog_focus_second)
			list.select_item(_dialog_second_choice);
	}
	c_ui_screen::on_loaded();
}

// Returns true for B, Back and Y. B and Back take the second choice even when the first
// has focus. The base dialog handles Y without choosing an item.
// @retail 0x19bc8e
bool c_dialog_choice_screen::on_event(s_widget_event *event)
{
	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
		{
			long item = _dialog_second_choice;

			// Both event views put the controller index at offset 4.
			list.handle_item((s_widget_event_header **)&event, &item);
			return true;
		}
		}
	}
	return c_dialog_screen::on_event(event);
}
