// @flags /O1 /Oi /arch:SSE /Gr
/* The screen that shows the progress of a task, such as saving a game. It asks a callback in every
   update how far the task is, shows a text and a bar, and closes itself when the task is done. */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "progress_screen.h"
#include "window_manager.h"
#include "record_pool.h"

/* Reports on the task: returns 1 when it is done, and may set the text to show and the fraction done. */
typedef long (__stdcall *progress_screen_poll)(void *context, long *description, real *fraction, long *error);
typedef void (__stdcall *progress_screen_cleanup)(void *context);

class c_progress_screen : public c_ui_screen
{
public:
	c_progress_screen(long channel, long window_slot, word user_flags);
	virtual ~c_progress_screen();
	virtual void update_tree();
	virtual bool handle_event(s_widget_event *event);
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();

	void configure(long string_handle, progress_screen_poll poll, progress_screen_cleanup cleanup, void *context);

	void *context;
	real fraction;
	bool finished;
	progress_screen_poll poll;
	progress_screen_cleanup cleanup;
	long string_handle;
	long description;
};

// @retail 0x2acaae
screen_load_proc c_progress_screen::get_load_proc()
{
	return progress_screen_load;
}

class c_campaign_options_list;
typedef bool (__stdcall *campaign_progress_poll)(c_campaign_options_list *context, long description_address, real *fraction, long *error);

// The progress screen passes the same context to the poll and optional cleanup callbacks.
// @retail 0x2acab4
void __stdcall progress_screen_show(long window_slot, long user_flags, long string_handle, campaign_progress_poll progress, long cleanup, c_campaign_options_list *context)
{
	s_screen_parameters parameters;
	parameters.field_c = 0;
	screen_parameters_initialize((s_screen_parameters *)&parameters, 0, NULL, (word)user_flags, _window_channel_dialog, window_slot, (long)progress_screen_load);
	c_progress_screen *screen = (c_progress_screen *)parameters.load(&parameters);
	screen->configure(string_handle, (progress_screen_poll)progress, (progress_screen_cleanup)cleanup, context);
}

// The initial fraction of -1 hides the bar until the task reports a nonnegative fraction.
// @retail 0x2acaf3
c_progress_screen::c_progress_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(0xee, channel, window_slot, user_flags),
	fraction(-1.0f),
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
	c_progress_screen *screen = new c_progress_screen(parameters->channel, parameters->window_slot, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2acba0
void c_progress_screen::configure(long string_handle, progress_screen_poll poll, progress_screen_cleanup cleanup, void *context)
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

// Polls until the task finishes, then calls cleanup once if supplied and starts the closing animation
// (type 3) unless animation flag 1 is set. The text and bar follow what the task reported last.
// @retail 0x2acbc7
void c_progress_screen::update_tree()
{
	c_ui_widget::update_tree();
	if (!finished && poll)
	{
		long error;
		if (poll(context, &description, &fraction, &error) == 1)
		{
			if (cleanup)
				cleanup(context);
			if (!ANIMATION_FLAG(animation, _animation_closing_bit))
				start_animation(_widget_animation_close);
			finished = true;
		}
	}
	c_ui_image *bitmap = (c_ui_image *)find_child(_ui_widget_image, 0, false);
	c_label_widget_base *text = (c_label_widget_base *)find_child(_ui_widget_label, 2, false);
	if (text)
		text->widget_text_set_from_screen(description);
	if (bitmap)
	{
		real *fraction_reference = &fraction;
		bitmap->is_visible = progress_fraction_visible(fraction_reference);
		bitmap->fill_fraction = *fraction_reference;
	}
}

// Swallows every button press (event type 5), so that the player cannot leave the screen.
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

/* Builds the screen from its definition, with one pane that has neither buttons nor a list. The unused
   volatile local is there to match the original's code. */
void c_progress_screen::load(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout = { 0, 1, { { 0, 0, 0, 0 } } };
	build(&layout);
	c_ui_widget::initialize();
}
