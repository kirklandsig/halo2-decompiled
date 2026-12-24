// @flags /O1 /arch:SSE /Gr
/* SESSION_JOINING_SCREEN.CPP: the screen shown while the game of a network
   session is being joined (vtable 0x45a420, screen 0xe7): the session's state
   and progress, with the music faded out in multiplayer */

#include "base_definitions.h"
#include "globals.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "game_loop.h"

/* the music fades out while the screen shows */
long ui_definition_get_screen_tag(long screen_id);
bool widget_is_transitioning(c_widget *widget);
long sound_gain_to_decibels(real gain);
void __stdcall sound_classes_fade_by_name(char const *name, long value_bits, real time);
bool simulation_is_waiting_to_run(void);
void __stdcall session_join_get_progress(long *string_handle, real *progress);

/* the joining screen (screen 0xe7) */
class c_session_joining_screen : public c_ui_screen
{
public:
	c_session_joining_screen(long a, long b, word user_flags);
	~c_session_joining_screen();

	virtual void v3();
	/* folded with dialog_callback_accept (network_session_screens.cpp) */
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

/* opens the screen as its own (type bit 2) */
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

/* fades the music out in multiplayer */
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

/* fades the music back in */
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

/* builds the screen from its definition (its slot 18 is shared by the screens
   of 0x4549c0, 0x45a250, 0x45ac80 and 0x45bcd0) */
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

/* shows the search's state and progress, and leaves once it is over */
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
