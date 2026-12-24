// @flags /O1 /Oi /arch:SSE /Gr
/* The screen that records a voice message of up to 15 seconds to send to another player. Its five buttons
   record, stop the recording, play it, stop the playback and leave. xbox_live_message_send_record_voice opens
   the screen and gives it the buffer to record into. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "timing_counters_and_fixups.h"
#include "window_channels.h"

/* the time of the user interface in milliseconds */
#define user_interface_time() ((dword)g_window_manager.m20)

long ui_definition_get_screen_tag(long screen_id);

/* The voice mail of a controller port. voice_record_voice_mail takes the longest time in milliseconds, the
   size of the buffer, the buffer, and where to report the size and the time that were recorded. */
void voice_set_port_mode(long port, long mode);
long voice_get_port_mode(long port);
bool __stdcall voice_mail_is_active(long port);
void voice_record_voice_mail(long port, dword maximum_time, dword buffer_size, byte *buffer, dword *size, dword *duration);
void voice_do_work(void);
void voice_mail_stop_if_present(long port);
void voice_play_voice_mail(long port, const long *data, long size);
void voice_mail_stop(long port);

timing_counter *timing_counter_start(timing_counter *c);
__int64 timing_counter_resume(timing_counter *c);
__int64 timing_counter_stop(timing_counter *c);

#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))

enum
{
	_voice_record_state_none = 0,
	_voice_record_state_recording,
	_voice_record_state_recorded,
	_voice_record_state_playing
};

/* the controller after this one, or NONE after the last */
static __forceinline long controller_next(long controller)
{
	long next = NONE;

	if (controller >= 0 && controller < 3)
	{
		next = controller + 1;
	}
	return next;
}

class __single_inheritance c_voice_message_record_screen;

/* calls a method of the screen when its button is pressed */
class c_voice_message_record_handler : public c_list_item_delegate
{
public:
	typedef void (c_voice_message_record_screen::*method_t)(s_controller_reference **controller, long *item);

	c_voice_message_record_handler(c_voice_message_record_screen *owner, method_t method) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(s_controller_reference **controller, long *item)
	{
		(owner->*method)(controller, item);
	}

	c_voice_message_record_screen *owner;
	method_t method;
};

/* a button of the screen; the focus moves over the hidden ones */
class c_voice_message_record_button : public c_menu_push_button
{
public:
	c_voice_message_record_button(short valuef8, word user_flags);

	/* move the focus to the next (or previous) shown button, wrapping round */
	virtual void v8();
	virtual void v9();
};

class c_voice_message_record_screen : public c_ui_screen
{
public:
	c_voice_message_record_screen(long a, long b, word user_flags);
	~c_voice_message_record_screen();

	/* closes the screen and gives the controller port its voice mode back */
	virtual void v2();
	/* notices a recording or a playback that has ended */
	virtual void v3();
	/* leaves when the player goes back, which stops what is under way */
	virtual bool v10(s_widget_event *event);
	/* builds the screen around its buttons */
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	void update_title();
	void update_progress();
	bool record(s_controller_reference *controller);
	void stop_recording(long controller_index);
	bool finish_recording(s_controller_reference *controller);
	bool play(s_controller_reference *controller);
	bool stop_playing(s_controller_reference *controller);
	bool reset(s_controller_reference *controller);
	bool leave(s_controller_reference *controller);
	void update_buttons();

	void handle_record(s_controller_reference **controller, long *item);
	void handle_stop(s_controller_reference **controller, long *item);
	void handle_play(s_controller_reference **controller, long *item);
	void handle_stop_playing(s_controller_reference **controller, long *item);
	void handle_done(s_controller_reference **controller, long *item);

	/* a _voice_record_state; the two times are when the recording or playback started and ended */
	long state;
	dword start_time;
	dword stop_time;
	/* where the message goes: the buffer, its size, and the size and time that were recorded */
	byte *buffer;
	dword buffer_size;
	dword *size;
	dword *duration;
	/* the voice mode of the port before the screen opened */
	long port_mode;
	c_voice_message_record_button record_button;
	c_voice_message_record_button stop_button;
	c_voice_message_record_button play_button;
	c_voice_message_record_button stop_playing_button;
	c_voice_message_record_button done_button;
	c_voice_message_record_handler record_handler;
	c_voice_message_record_handler stop_handler;
	c_voice_message_record_handler play_handler;
	c_voice_message_record_handler stop_playing_handler;
	c_voice_message_record_handler done_handler;
	/* for each controller, whether it is recording */
	bool recording[4];
};

c_ui_screen *__stdcall voice_message_record_screen_load(s_screen_parameters *parameters);

// @retail 0x2c8f36
c_voice_message_record_button::c_voice_message_record_button(short valuef8, word user_flags) :
	c_menu_push_button(valuef8, user_flags)
{
}

// Moves the focus to the next button that is shown, wrapping round.
// @retail 0x2c8f56
void c_voice_message_record_button::v8()
{
	c_ui_widget *widget = next_wrapped();
	while (widget)
	{
		if (widget->has_valid_type() && widget->is_visible)
		{
			function_22ecb4_2(false);
			widget->function_22ecb4_2(true);
			return;
		}
		widget = widget->next_wrapped();
	}
}

// Moves the focus to the previous button that is shown, wrapping round.
// @retail 0x2c8fb4
void c_voice_message_record_button::v9()
{
	c_ui_widget *widget = previous_wrapped();
	while (widget)
	{
		if (widget->has_valid_type() && widget->is_visible)
		{
			function_22ecb4_2(false);
			widget->function_22ecb4_2(true);
			return;
		}
		widget = widget->previous_wrapped();
	}
}

// @retail 0x2c8f50
screen_load_proc c_voice_message_record_screen::get_load_proc()
{
	return voice_message_record_screen_load;
}

// Creates the screen and puts it into its window.
// @retail 0x2c9012
c_ui_screen *__stdcall voice_message_record_screen_load(s_screen_parameters *parameters)
{
	c_voice_message_record_screen *screen = new c_voice_message_record_screen(parameters->a, parameters->b, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2c9054
c_voice_message_record_screen::c_voice_message_record_screen(long a, long b, word user_flags) :
	c_ui_screen(0x24, a, b, user_flags),
	state(_voice_record_state_none),
	start_time(0),
	stop_time(0),
	buffer(0),
	buffer_size(0),
	size(0),
	duration(0),
	port_mode(0),
	record_button(0, user_flags),
	stop_button(1, user_flags),
	play_button(2, user_flags),
	stop_playing_button(3, user_flags),
	done_button(4, user_flags),
	record_handler(this, &c_voice_message_record_screen::handle_record),
	stop_handler(this, &c_voice_message_record_screen::handle_stop),
	play_handler(this, &c_voice_message_record_screen::handle_play),
	stop_playing_handler(this, &c_voice_message_record_screen::handle_stop_playing),
	done_handler(this, &c_voice_message_record_screen::handle_done)
{
	memset(recording, 0, sizeof(recording));
}

// @retail 0x2c918f deleting

/* stops the recordings that are still under way */
// @retail 0x2c91ad
c_voice_message_record_screen::~c_voice_message_record_screen()
{
	for (long controller = 0; controller != NONE; controller = controller_next(controller))
	{
		if (recording[controller])
		{
			stop_recording(controller);
		}
	}
}

// Builds the screen around its five buttons, focuses the first one and puts the controller port into voice
// mail mode (3). If the screen could not be built it closes again.
// @retail 0x2c9285
void c_voice_message_record_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	c_ui_widget *buttons[5] = { &record_button, &stop_button, &play_button, &stop_playing_button, &done_button };
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 5, buttons, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
	if (record_button.parent == this)
	{
		v7(&record_button);
		port_mode = voice_get_port_mode(get_controller_index());
		voice_set_port_mode(get_controller_index(), 3);
		delegate_register(&record_button.handlers, &record_handler);
		delegate_register(&stop_button.handlers, &stop_handler);
		delegate_register(&play_button.handlers, &play_handler);
		delegate_register(&stop_playing_button.handlers, &stop_playing_handler);
		delegate_register(&done_button.handlers, &done_handler);
		update_buttons();
	}
	else
	{
		start_animation(3);
	}
}

// @retail 0x2c93a7
void c_voice_message_record_screen::v2()
{
	voice_set_port_mode(get_controller_index(), port_mode);
	c_ui_widget::v2();
}

// Notices that a recording or a playback has ended by itself, and updates the text and the bar. The jump into
// the second block is written this way to match the original's code.
// @retail 0x2c93ca
void c_voice_message_record_screen::v3()
{
	long current = state;

	if (current == _voice_record_state_playing && !voice_mail_is_active(get_controller_index()))
	{
		goto stopped;
	}
	if (current == _voice_record_state_recording && !voice_mail_is_active(get_controller_index()))
	{
		for (long controller = 0; controller < 4; controller++)
			recording[controller] = false;
	stopped:
		state = _voice_record_state_recorded;
		stop_time = user_interface_time();
		update_buttons();
	}
	update_title();
	update_progress();
	c_ui_widget::v3();
}

/* sets the text that says what the screen is doing */
// @retail 0x2c9438
void c_voice_message_record_screen::update_title()
{
	c_label_widget_base *text = (c_label_widget_base *)find_text(1);

	if (text)
	{
		long string_handle;

		switch (state)
		{
		case _voice_record_state_none:
			string_handle = 0x13000603;
			break;
		case _voice_record_state_recording:
			string_handle = 0x19000604;
			break;
		case _voice_record_state_recorded:
			string_handle = 0x16000605;
			break;
		case _voice_record_state_playing:
			string_handle = 0x18000606;
			break;
		default:
			return;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* sets the bar that shows how much of the 15 seconds the message takes */
// @retail 0x2c9482
void c_voice_message_record_screen::update_progress()
{
	c_ui_image *bar = (c_ui_image *)find_bitmap(5);

	if (bar)
	{
		dword elapsed = 0;
		real fraction;

		switch (state)
		{
		case _voice_record_state_recording:
		case _voice_record_state_playing:
			elapsed = user_interface_time() - start_time;
			break;
		case _voice_record_state_recorded:
			elapsed = stop_time - start_time;
			break;
		}
		fraction = (real)elapsed / 15000.0f;
		if (fraction < 0.0f)
		{
			fraction = 0.0f;
		}
		else if (fraction > 1.0f)
		{
			fraction = 1.0f;
		}
		bar->fill_fraction = fraction;
	}
}

// An event of type 5 is a button press; button 1 is B and 13 is Back.
// @retail 0x2c9501
bool c_voice_message_record_screen::v10(s_widget_event *event)
{
	bool result = false;

	if (event->type == 5)
	{
		switch (event->param)
		{
		case 1:
		case 13:
			result = leave((s_controller_reference *)event);
			break;
		}
	}
	if (!result)
	{
		result = c_ui_screen::v10(event);
	}
	return result;
}

/* starts a recording into the message's buffer, unless there is one already */
// @retail 0x2c9532
bool c_voice_message_record_screen::record(s_controller_reference *controller)
{
	if (state == _voice_record_state_none)
	{
		if (size)
		{
			*size = 0;
		}
		if (duration)
		{
			*duration = 0;
		}
		voice_record_voice_mail(controller->controller_index, 15000, buffer_size, buffer, size, duration);
		state = _voice_record_state_recording;
		start_time = user_interface_time();
		stop_time = 0;
		recording[controller->controller_index] = true;
	}
	update_buttons();
	return true;
}

/* stops a controller's recording and waits until the voice engine has finished it */
// @retail 0x2c95ac
void c_voice_message_record_screen::stop_recording(long controller_index)
{
	if (state == _voice_record_state_recording)
	{
		timing_counter counter;

		voice_mail_stop_if_present(controller_index);
		timing_counter_start(&counter);
		timing_counter_resume(&counter);
		while (voice_mail_is_active(controller_index))
		{
			voice_do_work();
		}
		timing_counter_stop(&counter);
		state = _voice_record_state_recorded;
		stop_time = user_interface_time();
		recording[controller_index] = false;
	}
}

// @retail 0x2c9609
bool c_voice_message_record_screen::finish_recording(s_controller_reference *controller)
{
	stop_recording(controller->controller_index);
	update_buttons();
	return true;
}

// Plays the recording. The controller is read through a reference to match the original's code.
// @retail 0x2c961d
bool c_voice_message_record_screen::play(s_controller_reference *controller)
{
	s_controller_reference *const *controller_reference = &controller;

	if (state == _voice_record_state_recorded)
	{
		voice_play_voice_mail((*controller_reference)->controller_index, (const long *)buffer, size ? *size : buffer_size);
		state = _voice_record_state_playing;
		start_time = user_interface_time();
		stop_time = 0;
	}
	update_buttons();
	return true;
}

// @retail 0x2c9677
bool c_voice_message_record_screen::stop_playing(s_controller_reference *controller)
{
	if (state == _voice_record_state_playing)
	{
		voice_mail_stop(controller->controller_index);
		state = _voice_record_state_recorded;
		stop_time = user_interface_time();
	}
	update_buttons();
	return true;
}

/* stops what is under way and clears the recording */
// @retail 0x2c96ab
bool c_voice_message_record_screen::reset(s_controller_reference *controller)
{
	if (state == _voice_record_state_playing)
	{
		stop_playing(controller);
	}
	else if (state == _voice_record_state_recording)
	{
		finish_recording(controller);
	}
	state = _voice_record_state_none;
	start_time = 0;
	stop_time = 0;
	if (size)
	{
		*size = 0;
	}
	if (duration)
	{
		*duration = 0;
	}
	if (buffer && buffer_size > 0)
	{
		memset(buffer, 0, buffer_size);
	}
	update_buttons();
	return true;
}

// @retail 0x2c9731
bool c_voice_message_record_screen::leave(s_controller_reference *controller)
{
	reset(controller);
	start_animation(3);
	return true;
}

/* Shows the buttons that the state allows and moves the focus off those that it hides. During a playback the
   focus is not moved off the hidden stop button; the original shows the record button a second time there. */
// @retail 0x2c974c
void c_voice_message_record_screen::update_buttons()
{
	switch (state)
	{
	case _voice_record_state_none:
	case _voice_record_state_recorded:
		record_button.is_visible = true;
		stop_button.is_visible = false;
		if (stop_button.is_in_window())
		{
			record_button.function_22ecb4_2(true);
		}
		play_button.is_visible = true;
		stop_playing_button.is_visible = false;
		if (stop_playing_button.is_in_window())
		{
			play_button.function_22ecb4_2(true);
		}
		break;
	case _voice_record_state_recording:
		record_button.is_visible = false;
		if (record_button.is_in_window())
		{
			stop_button.function_22ecb4_2(true);
		}
		stop_button.is_visible = true;
		play_button.is_visible = true;
		stop_playing_button.is_visible = false;
		if (stop_playing_button.is_in_window())
		{
			play_button.function_22ecb4_2(true);
		}
		break;
	case _voice_record_state_playing:
		record_button.is_visible = true;
		stop_button.is_visible = false;
		if (stop_button.is_in_window())
		{
			record_button.is_visible = true;
		}
		play_button.is_visible = false;
		if (play_button.is_in_window())
		{
			stop_playing_button.function_22ecb4_2(true);
		}
		stop_playing_button.is_visible = true;
		break;
	}
}

/* the record button: starts, stops, or replaces the recording */
// @retail 0x2c983f
void c_voice_message_record_screen::handle_record(s_controller_reference **controller, long *item)
{
	switch (state)
	{
	case _voice_record_state_none:
		record(*controller);
		break;
	case _voice_record_state_recording:
		finish_recording(*controller);
		break;
	case _voice_record_state_recorded:
		reset(*controller);
		record(*controller);
		break;
	}
}

// @retail 0x2c988f
void c_voice_message_record_screen::handle_stop(s_controller_reference **controller, long *item)
{
	switch (state)
	{
	case _voice_record_state_recording:
		finish_recording(*controller);
		break;
	case _voice_record_state_playing:
		stop_playing(*controller);
		break;
	}
}

/* does the same as handle_stop, with which it shares its code in the original */
void c_voice_message_record_screen::handle_stop_playing(s_controller_reference **controller, long *item)
{
	switch (state)
	{
	case _voice_record_state_recording:
		finish_recording(*controller);
		break;
	case _voice_record_state_playing:
		stop_playing(*controller);
		break;
	}
}

// @retail 0x2c98b7
void c_voice_message_record_screen::handle_play(s_controller_reference **controller, long *item)
{
	switch (state)
	{
	case _voice_record_state_recorded:
		play(*controller);
		break;
	case _voice_record_state_playing:
		stop_playing(*controller);
		break;
	}
}

/* the last button: leaves and keeps a finished recording, or stops what is under way and stays */
// @retail 0x2c98e1
void c_voice_message_record_screen::handle_done(s_controller_reference **controller, long *item)
{
	switch (state)
	{
	case _voice_record_state_none:
		leave(*controller);
		break;
	case _voice_record_state_recording:
		finish_recording(*controller);
		break;
	case _voice_record_state_recorded:
		start_animation(3);
		break;
	case _voice_record_state_playing:
		stop_playing(*controller);
		break;
	}
}
