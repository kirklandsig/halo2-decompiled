// @flags /O1 /arch:SSE /Gr
/* Screen 0xe7 shows the connection stage while the network simulation waits to start.
   In multiplayer, all named sound classes fade out as the screen opens and back in
   when it closes. Each fade takes one second. */

#include "base_definitions.h"
#include "globals.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "game_loop.h"

long ui_definition_get_screen_tag(long screen_id);
bool widget_is_transitioning(c_widget *widget);
long sound_gain_to_decibels(real gain);
void __stdcall sound_classes_fade_by_name(char const *name, long value_bits, real time);
bool simulation_is_waiting_to_run(void);
void __stdcall session_join_get_progress(long *string_handle, real *progress);

class c_session_joining_screen : public c_ui_screen
{
public:
	c_session_joining_screen(long a, long b, word user_flags);
	~c_session_joining_screen();

	virtual void v3();
	/* The screen consumes input so the player cannot back out while the simulation waits. */
	virtual bool v10(s_widget_event *event) { return true; }
	virtual void v18(void *parameters);
	virtual screen_load_proc get_load_proc();
};

c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters);

// @retail 0x2521f2
screen_load_proc c_session_joining_screen::get_load_proc()
{
	return session_joining_screen_load;
}

/* Bit 2 clears the window's screen history so Back cannot return to the previous menu. */
// @retail 0x2521f8
c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters)
{
	c_session_joining_screen *screen;

	parameters->type_bit2 = true;
	screen = new c_session_joining_screen(parameters->a, parameters->b, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// @retail 0x252237
c_session_joining_screen::c_session_joining_screen(long a, long b, word user_flags) :
	c_ui_screen(0xe7, a, b, user_flags)
{
	if (g_current_game_options->state == _game_state_multiplayer)
	{
		struct { long gain_bits; real duration; } fade;
		fade.gain_bits = sound_gain_to_decibels(0.0f);
		fade.duration = 1.0f;
		sound_classes_fade_by_name("", fade.gain_bits, fade.duration);
	}
}

// @retail 0x25229e
c_session_joining_screen::~c_session_joining_screen()
{
	if (g_current_game_options->state == _game_state_multiplayer)
	{
		struct { long gain_bits; real duration; } fade;
		fade.gain_bits = sound_gain_to_decibels(1.0f);
		fade.duration = 1.0f;
		sound_classes_fade_by_name("", fade.gain_bits, fade.duration);
	}
}

// @retail 0x252280 deleting c_session_joining_screen

/* The progress, join status, online task and online menu prompt screens use this same layout.
   The unused definition lookup matches the original's code. */
// @retail 0x2522d7
void c_session_joining_screen::v18(void *parameters)
{
	volatile long definition_index = ui_definition_get_screen_tag(screen_id);
	s_screen_layout layout =
	{
		0,
		1,
		{
			{ 0, 0, 0, 0 }
		}
	};

	build(&layout);
	c_ui_widget::v1();
}

/* The label follows the connection stage. The progress bar stays empty because
   session_join_get_progress reports zero at every stage. */
// @retail 0x252325
void c_session_joining_screen::v3()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		if (simulation_is_waiting_to_run())
		{
			c_label_widget_base *text = (c_label_widget_base *)find_child(6, 1, false);
			c_ui_image *join_progress = (c_ui_image *)find_child(8, 0, false);
			long string_handle = 0;
			real progress = 0.0f;

			session_join_get_progress(&string_handle, &progress);
			if (text && string_handle)
			{
				text->widget_text_set_from_screen(string_handle);
			}
			if (join_progress)
			{
				join_progress->fill_fraction = progress;
			}
		}
		else
		{
			start_animation(3);
		}
	}
	c_ui_widget::v3();
}
