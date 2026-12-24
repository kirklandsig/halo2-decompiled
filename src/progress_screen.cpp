// @flags /O1 /Oi /arch:SSE /Gr
/* A progress screen driven by a polling callback (vtable 0x45ac80). */

#include "base_definitions.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"

typedef long (__stdcall *progress_screen_poll)(void *context, long *description, real *fraction, long *error);
typedef void (__stdcall *progress_screen_cleanup)(void *context);

class c_progress_screen : public c_ui_screen
{
public:
	c_progress_screen(long a, long b, word user_flags);
	virtual ~c_progress_screen();
	virtual void v3();
	virtual bool v10(s_widget_event *event);
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();

	void configure(long field_210, progress_screen_poll poll, progress_screen_cleanup cleanup, void *context);

	void *context;
	real fraction;
	bool finished;
	progress_screen_poll poll;
	progress_screen_cleanup cleanup;
	long field_210;
	long description;
};

c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *parameters);
long ui_definition_get_screen_tag(long screen_id);

// @retail 0x2acaae
screen_load_proc c_progress_screen::get_load_proc()
{
	return progress_screen_load;
}

class c_campaign_options_list;
typedef bool (__stdcall *campaign_progress_poll)(c_campaign_options_list *list, long unused, real *fraction, long *error);

// Opens a progress screen for the selected users and sets its title, callbacks and context.
// @retail 0x2acab4
void __stdcall progress_screen_show(long a, long user_flags, long string_handle, campaign_progress_poll progress, long b, c_campaign_options_list *list)
{
	s_screen_parameters parameters;
	parameters.field_c = 0;
	screen_parameters_initialize((s_message *)&parameters, 0, NULL, (word)user_flags, 1, a, (long)progress_screen_load);
	c_progress_screen *screen = (c_progress_screen *)parameters.load(&parameters);
	screen->configure(string_handle, (progress_screen_poll)progress, (progress_screen_cleanup)b, list);
}

// @retail 0x2acaf3
c_progress_screen::c_progress_screen(long a, long b, word user_flags) :
	c_ui_screen(0xee, a, b, user_flags),
	fraction(-1.0f),
	finished(false),
	poll(NULL),
	cleanup(NULL),
	field_210(0),
	description(0)
{
}

// @retail 0x2acb48 deleting c_progress_screen

// @retail 0x2acb64
c_ui_screen *__stdcall progress_screen_load(s_screen_parameters *parameters)
{
	c_progress_screen *screen = new c_progress_screen(parameters->a, parameters->b, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x2acba0
void c_progress_screen::configure(long field_210, progress_screen_poll poll, progress_screen_cleanup cleanup, void *context)
{
	this->field_210 = field_210;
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

// @retail 0x2acbc7
void c_progress_screen::v3()
{
	c_ui_widget::v3();
	if (!finished && poll)
	{
		long error;
		if (poll(context, &description, &fraction, &error) == 1)
		{
			if (cleanup)
				cleanup(context);
			if (!ANIMATION_FLAG(animation, 1))
				start_animation(3);
			finished = true;
		}
	}
	c_ui_image *bitmap = (c_ui_image *)find_child(8, 0, false);
	c_label_widget_base *text = (c_label_widget_base *)find_child(6, 2, false);
	if (text)
		text->widget_text_set_from_screen(description);
	if (bitmap)
	{
		real *fraction_reference = &fraction;
		bitmap->is_visible = progress_fraction_visible(fraction_reference);
		bitmap->fill_fraction = *fraction_reference;
	}
}

// @retail 0x2acc8c
bool c_progress_screen::v10(s_widget_event *event)
{
	bool handled_event_flag = false;
	if (event->type == 5)
		handled_event_flag = true;
	return handled_event_flag;
}

// @retail 0x2acc9c
c_progress_screen::~c_progress_screen()
{
	if (!finished && cleanup)
		cleanup(context);
}

/* Shared screen-layout setup; identical overrides fold together. */
void c_progress_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout = { 0, 1, { { 0, 0, 0, 0 } } };
	build(&layout);
	c_ui_widget::v1();
}
