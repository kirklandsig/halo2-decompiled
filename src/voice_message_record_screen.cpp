// @flags /O1 /Oi /arch:SSE /Gr
/* The screen that records a voice message of up to 15 seconds to send to another player. Its five buttons
   record, stop the recording, play it, stop the playback and leave. xbox_live_message_send_record_voice opens
   the screen and gives it the buffer to record into. load connects the buttons to their handlers, which
   stand at the end of the file and call record, play and the other methods. update_tree notices when a
   recording or playback ends by itself. */

#include "base_definitions.h"
#include <string.h>
#include "screen_widgets.h"
#include "timing_counters.h"
#include "window_channels.h"
#include "voice_message_record_screen.h"
#include "window_manager.h"
#include "network_voice_mail.h"
#include "network_voice.h"
#include "globals.h"
#include "screen_ids.h"

/* The interface clock counts milliseconds. */
#define user_interface_time() ((dword)g_window_manager.time_milliseconds)

enum
{
	_voice_button_record = 0,
	_voice_button_stop,
	_voice_button_play,
	_voice_button_stop_playing,
	_voice_button_done,
	k_voice_button_count
};

enum
{
	_voice_status_text = 1,
	_voice_progress_bitmap = 5
};

enum
{
	k_longest_voice_message_milliseconds = 15000,
	_voice_record_state_none = 0,
	_voice_record_state_recording,
	_voice_record_state_recorded,
	_voice_record_state_playing
};

/* The status label's string handle in each recording or playback state. */
enum
{
	_text_voice_record_none = 0x13000603,
	_text_voice_record_recording = 0x19000604,
	_text_voice_record_recorded = 0x16000605,
	_text_voice_record_playing = 0x18000606
};

/* Returns the next controller index or NONE after the last. */
static __forceinline long controller_next(long controller)
{
	long next = NONE;

	if (controller >= 0 && controller < k_local_player_limit - 1)
	{
		next = controller + 1;
	}
	return next;
}

class __single_inheritance c_voice_message_record_screen;

/* Calls a screen method when the player presses its button. */
class c_voice_message_record_handler : public c_list_item_delegate
{
public:
	typedef void (c_voice_message_record_screen::*method_t)(s_widget_event_header **controller, long *item);

	c_voice_message_record_handler(c_voice_message_record_screen *owner, method_t method) :
		owner(owner),
		method(method)
	{
	}
	virtual void invoke(s_widget_event_header **controller, long *item)
	{
		(owner->*method)(controller, item);
	}

	c_voice_message_record_screen *owner;
	method_t method;
};

/* Focus skips hidden buttons. */
class c_voice_message_record_button : public c_menu_push_button
{
public:
	c_voice_message_record_button(short button_index, word user_flags);

	virtual void focus_next_sibling();
	virtual void focus_previous_sibling();
};

class c_voice_message_record_screen : public c_ui_screen
{
public:
	c_voice_message_record_screen(long channel, long window_slot, word user_flags);
	~c_voice_message_record_screen();

	/* Restores the controller port mode, or selects off if the record button was not attached. */
	virtual void dispose();
	/* Detects the end of recording or playback. */
	virtual void update_tree();
	/* Returns true if this screen or its base handles the event.
	   B and Back discard the message even after recording finishes. */
	virtual bool on_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void update_title();
	void update_progress();
	bool record(s_widget_event_header *controller);
	void stop_recording(long controller_index);
	bool finish_recording(s_widget_event_header *controller);
	bool play(s_widget_event_header *controller);
	bool stop_playing(s_widget_event_header *controller);
	bool reset(s_widget_event_header *controller);
	bool leave(s_widget_event_header *controller);
	void update_buttons();

	void handle_record(s_widget_event_header **controller, long *item);
	void handle_stop(s_widget_event_header **controller, long *item);
	void handle_play(s_widget_event_header **controller, long *item);
	void handle_stop_playing(s_widget_event_header **controller, long *item);
	void handle_done(s_widget_event_header **controller, long *item);

	/* The times track the most recent recording or playback in milliseconds. */
	long state;
	dword start_time;
	dword stop_time;
	// The sender fills these four fields through s_voice_record_screen_view.
	// VoiceMailDataReady writes the final byte count and duration through the two pointers.
	byte *buffer;
	dword buffer_size;
	dword *recorded_bytes;
	dword *recorded_milliseconds;
	/* The screen saves the previous voice mode for its port. */
	long previous_port_mode;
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
	/* Each flag tracks a recording to stop if the screen is destroyed. */
	bool recording[k_local_player_limit];
};

// Makes the button for one entry of the first pane in the screen's definition.
// @retail 0x2c8f36
c_voice_message_record_button::c_voice_message_record_button(short button_index, word user_flags) :
	c_menu_push_button(button_index, user_flags)
{
}

// Moves the focus to the next button that is shown, wrapping round.
// @retail 0x2c8f56
void c_voice_message_record_button::focus_next_sibling()
{
	c_ui_widget *widget = next_wrapped();
	while (widget)
	{
		if (widget->type_can_take_focus() && widget->is_visible)
		{
			set_focus(false);
			widget->set_focus(true);
			return;
		}
		widget = widget->next_wrapped();
	}
}

// Moves the focus to the previous button that is shown, wrapping round.
// @retail 0x2c8fb4
void c_voice_message_record_button::focus_previous_sibling()
{
	c_ui_widget *widget = previous_wrapped();
	while (widget)
	{
		if (widget->type_can_take_focus() && widget->is_visible)
		{
			set_focus(false);
			widget->set_focus(true);
			return;
		}
		widget = widget->previous_wrapped();
	}
}

// Returns the load procedure that makes this screen again.
// @retail 0x2c8f50
screen_load_proc c_voice_message_record_screen::get_load_proc()
{
	return voice_message_record_screen_load;
}

// Makes the screen, queues it in the window of the parameters and returns it.
// @retail 0x2c9012
c_ui_screen *__stdcall voice_message_record_screen_load(s_screen_parameters *parameters)
{
	c_voice_message_record_screen *screen = new c_voice_message_record_screen(
		parameters->channel, parameters->window_slot, parameters->user_flags);

	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Makes the screen with no message and no buffer. Each handler remembers its screen method here.
// load registers the handlers with the buttons.
// @retail 0x2c9054
c_voice_message_record_screen::c_voice_message_record_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_leave_voice_message, channel, window_slot, user_flags),
	state(_voice_record_state_none),
	start_time(0),
	stop_time(0),
	buffer(0),
	buffer_size(0),
	recorded_bytes(0),
	recorded_milliseconds(0),
	previous_port_mode(_voice_port_off),
	record_button(_voice_button_record, user_flags),
	stop_button(_voice_button_stop, user_flags),
	play_button(_voice_button_play, user_flags),
	stop_playing_button(_voice_button_stop_playing, user_flags),
	done_button(_voice_button_done, user_flags),
	record_handler(this, &c_voice_message_record_screen::handle_record),
	stop_handler(this, &c_voice_message_record_screen::handle_stop),
	play_handler(this, &c_voice_message_record_screen::handle_play),
	stop_playing_handler(this, &c_voice_message_record_screen::handle_stop_playing),
	done_handler(this, &c_voice_message_record_screen::handle_done)
{
	memset(recording, 0, sizeof(recording));
}

// @retail 0x2c918f deleting

/* Tries to stop any recording still in progress. The port mode may already prevent a stop request,
   but the stop helper still clears the busy flag when voice is available. */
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
// mail mode. If the record button is missing, the window's opening animation replaces the requested close.
// @retail 0x2c9285
void c_voice_message_record_screen::load(void *parameters)
{
	// The screen tag index is looked up and stored on the stack to match the original's code.
	// build looks up the screen's definition separately.
	// The layout supplies one pane with five buttons, no list and no container.
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	c_ui_widget *buttons[k_voice_button_count] =
	{
		&record_button, &stop_button, &play_button, &stop_playing_button, &done_button
	};
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ k_voice_button_count, buttons, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::initialize();
	if (record_button.parent == this)
	{
		focus_first_child(&record_button);
		previous_port_mode = voice_get_port_mode(get_controller_index());
		voice_set_port_mode(get_controller_index(), _voice_port_voice_mail);
		delegate_register(&record_button.handlers, &record_handler);
		delegate_register(&stop_button.handlers, &stop_handler);
		delegate_register(&play_button.handlers, &play_handler);
		delegate_register(&stop_playing_button.handlers, &stop_playing_handler);
		delegate_register(&done_button.handlers, &done_handler);
		update_buttons();
	}
	else
	{
		start_animation(_widget_animation_close);
	}
}

// Gives the controller's port its former voice mode back and disposes of the widgets.
// @retail 0x2c93a7
void c_voice_message_record_screen::dispose()
{
	voice_set_port_mode(get_controller_index(), previous_port_mode);
	c_ui_widget::dispose();
}

// Detects the end of recording or playback and updates the buttons, status text and progress bar.
// Both paths return to the recorded state and freeze the bar.
// The jump into the second block is written this way to match the original's code.
// @retail 0x2c93ca
void c_voice_message_record_screen::update_tree()
{
	long state_at_start = state;

	if (state_at_start == _voice_record_state_playing && !voice_mail_is_active(get_controller_index()))
	{
		goto stopped;
	}
	if (state_at_start == _voice_record_state_recording && !voice_mail_is_active(get_controller_index()))
	{
		for (long controller = 0; controller < k_local_player_limit; controller++)
			recording[controller] = false;
	stopped:
		state = _voice_record_state_recorded;
		stop_time = user_interface_time();
		update_buttons();
	}
	update_title();
	update_progress();
	c_ui_widget::update_tree();
}

/* Selects the status text for the current recording or playback state. */
// @retail 0x2c9438
void c_voice_message_record_screen::update_title()
{
	c_label_widget_base *text = (c_label_widget_base *)find_text(_voice_status_text);

	if (text)
	{
		long string_handle;

		switch (state)
		{
		case _voice_record_state_none:
			string_handle = _text_voice_record_none;
			break;
		case _voice_record_state_recording:
			string_handle = _text_voice_record_recording;
			break;
		case _voice_record_state_recorded:
			string_handle = _text_voice_record_recorded;
			break;
		case _voice_record_state_playing:
			string_handle = _text_voice_record_playing;
			break;
		default:
			return;
		}
		text->widget_text_set_from_screen(string_handle);
	}
}

/* Fills the progress bar with the elapsed recording or playback time against the 15-second limit. When
   either stops, the bar keeps its last elapsed time, even if playback stopped early. */
// @retail 0x2c9482
void c_voice_message_record_screen::update_progress()
{
	c_ui_image *bar = (c_ui_image *)find_bitmap(_voice_progress_bitmap);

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
		fraction = (real)elapsed / (real)k_longest_voice_message_milliseconds;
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

// Returns true if this screen or the base screen handles the event.
// B and Back discard the message even after recording finishes and close the screen.
// Other events go to the base screen.
// @retail 0x2c9501
bool c_voice_message_record_screen::on_event(s_widget_event *event)
{
	bool result = false;

	if (event->type == _widget_event_button)
	{
		switch (event->param)
		{
		case _gamepad_button_b:
		case _gamepad_button_back:
			// Both records begin with the event's type and its controller.
			result = leave((s_widget_event_header *)event);
			break;
		}
	}
	if (!result)
	{
		result = c_ui_screen::on_event(event);
	}
	return result;
}

/* Requests a recording when there is no message and always returns true.
   The result does not say whether recording starts. A finished message needs a reset first.
   The voice code needs both output pointers to record. */
// @retail 0x2c9532
bool c_voice_message_record_screen::record(s_widget_event_header *controller)
{
	if (state == _voice_record_state_none)
	{
		if (recorded_bytes)
		{
			*recorded_bytes = 0;
		}
		if (recorded_milliseconds)
		{
			*recorded_milliseconds = 0;
		}
		voice_record_voice_mail(controller->controller_index, k_longest_voice_message_milliseconds,
			buffer_size, buffer, recorded_bytes, recorded_milliseconds);
		// The request returns no success flag. update_tree checks whether the port is active.
		state = _voice_record_state_recording;
		start_time = user_interface_time();
		stop_time = 0;
		recording[controller->controller_index] = true;
	}
	update_buttons();
	return true;
}

/* Ends a recording in progress and moves to the recorded state.
   When voice is available, the stop helper asks the engine to stop only if the port is in voice mail
   mode and has a headset. It clears the busy flag either way before the loop that waits for it.
   Nothing reads the time that the counter measures. */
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

// Stops any recording in progress, updates the buttons and always returns true.
// @retail 0x2c9609
bool c_voice_message_record_screen::finish_recording(s_widget_event_header *controller)
{
	stop_recording(controller->controller_index);
	update_buttons();
	return true;
}

// Requests playback of a finished message and always returns true.
// It uses the recorded byte count or the whole buffer if the caller supplies no count.
// The controller is read through a pointer to match the original's code.
// @retail 0x2c961d
bool c_voice_message_record_screen::play(s_widget_event_header *controller)
{
	s_widget_event_header *const *controller_reference = &controller;

	if (state == _voice_record_state_recorded)
	{
		voice_play_voice_mail((*controller_reference)->controller_index, (const long *)buffer,
			recorded_bytes ? *recorded_bytes : buffer_size);
		state = _voice_record_state_playing;
		start_time = user_interface_time();
		stop_time = 0;
	}
	update_buttons();
	return true;
}

// Stops any playback in progress and always returns true.
// When playback stops, the screen returns to the recorded state.
// @retail 0x2c9677
bool c_voice_message_record_screen::stop_playing(s_widget_event_header *controller)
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

/* Discards the message and always returns true.
   It stops recording or playback and clears the entire message buffer, byte count and duration. */
// @retail 0x2c96ab
bool c_voice_message_record_screen::reset(s_widget_event_header *controller)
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
	if (recorded_bytes)
	{
		*recorded_bytes = 0;
	}
	if (recorded_milliseconds)
	{
		*recorded_milliseconds = 0;
	}
	if (buffer && buffer_size > 0)
	{
		memset(buffer, 0, buffer_size);
	}
	update_buttons();
	return true;
}

// Discards the message, starts closing the screen and always returns true.
// @retail 0x2c9731
bool c_voice_message_record_screen::leave(s_widget_event_header *controller)
{
	reset(controller);
	start_animation(_widget_animation_close);
	return true;
}

// Shows the start or the stop button of each pair, as the state asks, and moves the focus from a button
// that gets hidden to its partner. Only during playback can it stay on the hidden stop button.
// @retail 0x2c974c
void c_voice_message_record_screen::update_buttons()
{
	switch (state)
	{
	case _voice_record_state_none:
	case _voice_record_state_recorded:
		record_button.is_visible = true;
		stop_button.is_visible = false;
		if (stop_button.has_focus_in_subtree())
		{
			record_button.set_focus(true);
		}
		play_button.is_visible = true;
		stop_playing_button.is_visible = false;
		if (stop_playing_button.has_focus_in_subtree())
		{
			play_button.set_focus(true);
		}
		break;
	case _voice_record_state_recording:
		record_button.is_visible = false;
		if (record_button.has_focus_in_subtree())
		{
			stop_button.set_focus(true);
		}
		stop_button.is_visible = true;
		play_button.is_visible = true;
		stop_playing_button.is_visible = false;
		if (stop_playing_button.has_focus_in_subtree())
		{
			play_button.set_focus(true);
		}
		break;
	case _voice_record_state_playing:
		record_button.is_visible = true;
		stop_button.is_visible = false;
		if (stop_button.has_focus_in_subtree())
		{
			// Playback repeats the visibility store here and leaves focus on the hidden stop button.
			record_button.is_visible = true;
		}
		play_button.is_visible = false;
		if (play_button.has_focus_in_subtree())
		{
			stop_playing_button.set_focus(true);
		}
		stop_playing_button.is_visible = true;
		break;
	}
}

/* Handles the record button. It starts a message, replaces an existing one, stops a recording in progress
   and does nothing during playback. */
// @retail 0x2c983f
void c_voice_message_record_screen::handle_record(s_widget_event_header **controller, long *item)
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

// Handles the stop button by ending the recording or the playback, whichever is active.
// @retail 0x2c988f
void c_voice_message_record_screen::handle_stop(s_widget_event_header **controller, long *item)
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

// Handles the button that stops the playback. It does the same as handle_stop.
// The buttons bind separate handlers with identical bodies to match the original's code.
void c_voice_message_record_screen::handle_stop_playing(s_widget_event_header **controller, long *item)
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

// Handles the play button. It plays a finished message or stops the playback.
// @retail 0x2c98b7
void c_voice_message_record_screen::handle_play(s_widget_event_header **controller, long *item)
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

/* Handles the done button. During a recording or playback it only stops that. Otherwise it closes the
   screen and keeps a finished message. */
// @retail 0x2c98e1
void c_voice_message_record_screen::handle_done(s_widget_event_header **controller, long *item)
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
		start_animation(_widget_animation_close);
		break;
	case _voice_record_state_playing:
		stop_playing(*controller);
		break;
	}
}
