// @flags /O1 /Oi /arch:SSE /Gr
// The progress screen polls a task until it finishes. A save supplies a message, a campaign read
// supplies a fraction, and the bar stays hidden while the fraction is negative.

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "progress_screen.h"
#include "window_manager.h"
#include "screen_ids.h"

#define k_progress_bar_hidden -1.0f

enum
{
	k_progress_bar_image = 0,
	k_progress_description_label = 2,
	k_progress_task_finished = 1
};

// @retail 0x2acaae
screen_load_proc c_progress_screen::get_load_proc()
{
	return progress_screen_load;
}

// Queues a progress screen for a task and gives the poll and optional cleanup callbacks the same context.
// The screen ignores the poll's error and never displays string_handle.
// @retail 0x2acab4
void __stdcall progress_screen_show(long window_slot, long user_flags, long string_handle,
	progress_screen_poll progress, progress_screen_cleanup cleanup, void *context)
{
	s_screen_parameters parameters;
	parameters.unused0c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, NULL, (word)user_flags,
		_window_channel_dialog, window_slot, (long)progress_screen_load);
	c_progress_screen *screen = (c_progress_screen *)parameters.load(&parameters);
	screen->configure(string_handle, progress, cleanup, context);
}

// Initializes the progress screen with the bar hidden until the first nonnegative progress report.
// @retail 0x2acaf3
c_progress_screen::c_progress_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_progress, channel, window_slot, user_flags),
	fraction(k_progress_bar_hidden),
	finished(false),
	poll(NULL),
	cleanup(NULL),
	string_handle(0),
	description(0)
{
}

// @retail 0x2acb48 deleting c_progress_screen

// @retail 0x2acb64
c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *parameters)
{
	c_progress_screen *screen = new c_progress_screen(parameters->channel, parameters->window_slot,
		parameters->user_flags);
	// As in the original, allocation failure leaves a null screen for this write.
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2acba0
void c_progress_screen::configure(long string_handle, progress_screen_poll poll, progress_screen_cleanup cleanup,
	void *context)
{
	this->string_handle = string_handle;
	this->poll = poll;
	this->cleanup = cleanup;
	this->context = context;
}

inline bool progress_fraction_visible(real const *fraction)
{
	if (*fraction >= 0.0f)
		return true;
	return false;
}

// Polls the task and updates the text and progress bar. When the task finishes, runs cleanup once
// if supplied and starts closing the screen. The last report stays visible while the screen closes.
// @retail 0x2acbc7
void c_progress_screen::update_tree()
{
	c_ui_widget::update_tree();
	if (!finished && poll)
	{
		long ignored_error;
		if (poll(context, &description, &fraction, &ignored_error) == k_progress_task_finished)
		{
			if (cleanup)
				cleanup(context);
			if (!ANIMATION_FLAG(animation, _animation_closing_bit))
				start_animation(_widget_animation_close);
			finished = true;
		}
	}

	c_ui_image *bar = (c_ui_image *)find_child(_ui_widget_image, k_progress_bar_image, false);
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, k_progress_description_label, false);
	if (text)
		text->widget_text_set_from_screen(description);
	if (bar)
	{
		real *fraction_reference = &fraction;
		bar->is_visible = progress_fraction_visible(fraction_reference);
		bar->fill_fraction = *fraction_reference;
	}
}

// Swallows every button press, so that the player cannot leave the screen.
// @retail 0x2acc8c
bool c_progress_screen::handle_event(s_widget_event *event)
{
	bool handled_event_flag = false;
	if (event->type == _widget_event_button)
		handled_event_flag = true;
	return handled_event_flag;
}

// Runs the cleanup callback if the screen goes away before the task is done.
// @retail 0x2acc9c
c_progress_screen::~c_progress_screen()
{
	if (!finished && cleanup)
		cleanup(context);
}

/* Builds one pane with neither buttons nor a list. The definition index is stored in an unused volatile local
   to match the original's code. */
void c_progress_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout = { 0, 1, { { 0, 0, 0, 0 } } };
	build(&layout);
	c_ui_widget::initialize();
}
