// @flags /O1 /Gr
/* DIALOG_SCREENS.CPP: the error dialogs. The base dialog screen (vtable
   0x454640) shows a definition's title and message; the "ok" dialog (vtable
   0x4545d0) has a button, the ok/cancel dialog (vtable 0x454560) an "error
   ok/cancel list" of its two choices (vtable 0x454508). Each calls back the
   code that opened it when the player chooses. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "dialog_screens.h"

void game_variant_commit_changes();
long ui_definition_get_screen_tag(long screen_id);
void localized_text_copy(long tag_index, long string_handle, word *buffer);

/* the "error ok/cancel list" (vtable 0x454508) */
class c_dialog_choice_list : public c_ui_item_list
{
public:
	c_dialog_choice_list(word user_flags);

	/* folded with c_legalese_acceptance_list's (user_interface_list_methods.cpp) */
	virtual void *get_item_data() { return items; }
	virtual long get_item_count();
	virtual void v20(c_ui_widget *item, long unused);

	void handle_item(s_controller_reference **controller, long *item);

	c_ui_list_entry items[2];
	dialog_choice_callback first_chosen;
	dialog_choice_callback second_chosen;
	c_list_item_handler handler;
};

/* the "ok" dialog (vtable 0x4545d0) */
class c_dialog_ok_screen : public c_dialog_screen
{
public:
	c_dialog_ok_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	void handle_button(s_controller_reference **controller, long *item);

	/* the button widget at +0xe1c (screen_widgets.h) */
	c_menu_push_button button;
	c_list_item_handler handler;
	dialog_choice_callback chosen;
};

/* the ok/cancel dialog (vtable 0x454560) */
class c_dialog_choice_screen : public c_dialog_screen
{
public:
	c_dialog_choice_screen(long a, long b, word user_flags);

	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual void v19();
	virtual screen_load_proc get_load_proc();

	c_dialog_choice_list list;
};

c_ui_screen *__stdcall dialog_ok_screen_load(s_screen_parameters *parameters);
c_ui_screen *__stdcall dialog_choice_screen_load(s_screen_parameters *parameters);

// @retail 0x19b510
screen_load_proc c_dialog_ok_screen::get_load_proc()
{
	return dialog_ok_screen_load;
}

// @retail 0x19b51d
long c_dialog_choice_list::get_item_count()
{
	return 2;
}

// @retail 0x19b521
screen_load_proc c_dialog_choice_screen::get_load_proc()
{
	return dialog_choice_screen_load;
}

/* opens the "ok" dialog */
// @retail 0x19b527
void dialog_ok_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback chosen, dialog_closed_callback closed)
{
	s_screen_parameters parameters;
	c_dialog_ok_screen *screen;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, a, b, (long)dialog_ok_screen_load);
	screen = (c_dialog_ok_screen *)parameters.load(&parameters);
	if (screen)
	{
		s_dialog_definition definition;

		ui_definition_get_dialog(&definition, dialog_id);
		screen->set_dialog(dialog_id, false);
		screen->chosen = chosen;
		screen->closed = closed;
		screen->choices = definition.choices;
	}
}

/* opens the ok/cancel dialog without choice callbacks */
// @retail 0x19b590
void dialog_choice_show_default(long a, long b, short user_flags, dialog_choice_callback first_chosen, long dialog_id)
{
	dialog_choice_show(a, dialog_id, b, user_flags, first_chosen, 0, 0);
}

/* opens the ok/cancel dialog */
// @retail 0x19b5af
void dialog_choice_show(long a, long dialog_id, long b, short user_flags, dialog_choice_callback first_chosen, dialog_choice_callback second_chosen, dialog_closed_callback closed)
{
	s_screen_parameters parameters;
	c_dialog_choice_screen *screen;

	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, 0, user_flags, a, b, (long)dialog_choice_screen_load);
	screen = (c_dialog_choice_screen *)parameters.load(&parameters);
	if (screen)
	{
		s_dialog_definition definition;

		ui_definition_get_dialog(&definition, dialog_id);
		screen->set_dialog(dialog_id, true);
		screen->list.first_chosen = first_chosen;
		screen->list.second_chosen = second_chosen;
		screen->closed = closed;
		((c_dialog_screen volatile *)screen)->choices = definition.choices;
		screen->set_screen_id(((s_dialog_definition const volatile *)&definition)->screen_id);
	}
}

// @retail 0x19b62e abstract
c_dialog_screen::c_dialog_screen(long screen_id, long a, long b, word user_flags) :
	c_ui_screen(screen_id, a, b, user_flags),
	dialog_id(0)
{
	struct { word *title; word *message; word *first; word *second; } buffers = { title, message, first_choice, second_choice };
	buffers.title[0] = 0;
	buffers.message[0] = 0;
	buffers.first[0] = 0;
	buffers.second[0] = 0;
	closed = 0;
	choices = 0;
}

/* shows the title and message, and closes the dialog when its callback says
   so */
// @retail 0x19b682
void c_dialog_screen::v3()
{
	c_ui_widget *title_widget = find_child(6, 0, false);
	c_ui_widget *message_widget = find_child(6, 2, false);

	((c_widget *)(void *)this)->widget_update_tree();
	if (title_widget)
		title_widget->widget_get_text_buffer()->set_text(title);
	if (message_widget)
		message_widget->widget_get_text_buffer()->set_text(message);
	if (closed && closed(this, dialog_id) && !ANIMATION_FLAG(animation, 1))
		start_animation(3);
}

// @retail 0x19b70b
bool c_dialog_screen::v10(s_widget_event *event)
{
	bool result = false;

	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 3:
		case 13:
			result = true;
			break;
		}
	}
	return result;
}

/* reads the dialog's strings from its definition. Retail still passes the
   unused flag on the stack: taking its address keeps it there */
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
	choices = definition.choices;
}

// @retail 0x19b7f8
c_ui_screen *__stdcall dialog_ok_screen_load(s_screen_parameters *parameters)
{
	c_dialog_ok_screen *screen = new c_dialog_ok_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x19b83c
c_dialog_ok_screen::c_dialog_ok_screen(long a, long b, word user_flags) :
	c_dialog_screen(8, a, b, user_flags),
	button(0, user_flags),
	handler((c_ui_item_list *)(void *)this, (list_item_method)&c_dialog_ok_screen::handle_button),
	chosen(0)
{
}

// @retail 0x19b895 deleting c_dialog_ok_screen
// @retail 0x19b8d0 destructor c_dialog_ok_screen

/* builds the dialog around its button */
// @retail 0x19b8f9
void c_dialog_ok_screen::v18(void *parameters)
{
	c_ui_widget *volatile widget = (c_ui_widget *)ui_definition_get_screen_tag(screen_id);
	widget = &button;
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 1, (c_ui_widget **)&widget, 0, 0 }
		}
	};

	build(&layout);
	{
		c_ui_widget **parent = &button.parent;

		if (!*parent)
			*parent = this;
	}
	delegate_register(&button.handlers, &handler);
	v7(&button);
	c_ui_widget::v1();
}

/* closes the dialog when the callback says so */
// @retail 0x19b97a
void c_dialog_ok_screen::handle_button(s_controller_reference **controller, long *item)
{
	bool close;

	if (chosen)
		close = chosen((*controller)->controller_index);
	else
		close = true;
	if (close)
		start_animation(3);
}

// @retail 0x19b9a7
bool c_dialog_ok_screen::v10(s_widget_event *event)
{
	return c_dialog_screen::v10(event);
}

// @retail 0x19b9ac
c_dialog_choice_list::c_dialog_choice_list(word user_flags) :
	c_ui_item_list(user_flags),
	first_chosen(0),
	second_chosen(0),
	handler(this, (list_item_method)&c_dialog_choice_list::handle_item)
{
	data = user_interface_data_new("error ok/cancel list", 2, 4);
	record_pool_activate(data);
	for (long i = 0; i < data->maximum_count; i++)
	{
		record_pool_allocate(data);
	}
	delegate_register(&item_handlers, &handler);
}

// @retail 0x19ba48 deleting c_dialog_choice_list
// @retail 0x19ba66 destructor c_dialog_choice_list

/* shows the choice's text: the dialog's, or "ok" or "cancel" */
// @retail 0x19ba9c
void c_dialog_choice_list::v20(c_ui_widget *item, long unused)
{
	c_label_widget_base *text = (c_label_widget_base *)item->find_child(6, 0, false);

	if (text)
	{
		c_dialog_screen *screen = (c_dialog_screen *)get_screen();
		word *first = screen->first_choice;
		word *second = screen->second_choice;

		switch ((short)((c_ui_list_entry *)item)->datum_index)
		{
		case 0:
			if (first && *first)
				text->widget_get_text_buffer()->set_text(first);
			else
				text->widget_text_set_from_screen(0xf000146);
			break;
		case 1:
			if (second && *second)
				text->widget_get_text_buffer()->set_text(second);
			else
				text->widget_text_set_from_screen(0x13000147);
			break;
		}
	}
}

/* closes the dialog when the choice's callback says so */
// @retail 0x19bb1e
void c_dialog_choice_list::handle_item(s_controller_reference **controller, long *item)
{
	dialog_choice_callback callback;

	switch ((short)*item)
	{
	case 0:
		callback = first_chosen;
		break;
	case 1:
		callback = second_chosen;
		break;
	default:
		__assume(0);
	}
	if (!callback || callback((*controller)->controller_index))
	{
		c_ui_screen *screen = get_screen();
		if (screen)
			screen->start_animation(3);
	}
}

// @retail 0x19bb66
c_ui_screen *__stdcall dialog_choice_screen_load(s_screen_parameters *parameters)
{
	c_dialog_choice_screen *screen = new c_dialog_choice_screen(parameters->a, parameters->b, parameters->user_flags);

	if (screen)
	{
		screen->is_heap_allocated = true;
		screen->screen_queue_in_window(parameters);
	}
	return screen;
}

// @retail 0x19bba8
c_dialog_choice_screen::c_dialog_choice_screen(long a, long b, word user_flags) :
	c_dialog_screen(7, a, b, user_flags),
	list(user_flags)
{
}

// @retail 0x19bbd9 deleting c_dialog_choice_screen
// @retail 0x19bbf7 destructor c_dialog_choice_screen

/* builds the dialog, its list making its one pane */
// @retail 0x19bc0c
void c_dialog_choice_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, &list, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
}

/* focuses the dialog's default choice */
// @retail 0x19bc60
void c_dialog_choice_screen::v19()
{
	if (choices)
	{
		if (choices == 1)
			list.select_item(0);
		else if (choices == 2)
			list.select_item(1);
	}
	c_ui_screen::v19();
}

/* B or back chooses the second choice */
// @retail 0x19bc8e
bool c_dialog_choice_screen::v10(s_widget_event *event)
{
	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
		{
			long item = 1;

			list.handle_item((s_controller_reference **)&event, &item);
			return true;
		}
		}
	}
	return c_dialog_screen::v10(event);
}
