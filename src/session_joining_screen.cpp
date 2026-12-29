// @flags /O1 /arch:SSE /Gr
/* The joining screen shows the connection stage while the network simulation waits to start.
   In multiplayer, all named sound classes fade out as the screen opens and back in
   when it closes. Each fade takes one second. */

#include "base_definitions.h"
#include "globals.h"
#include "screen_widgets.h"
#include "ui_widget_base.h"
#include "session_joining_screen.h"
#include "window_manager.h"
#include "ui_widgets.h"
#include "sound_gain_curves.h"
#include "sound_driver_voices_and_fades.h"
#include "simulation_world_and_updates.h"
#include "session_lobby.h"
#include "screen_ids.h"

#define k_joining_fade_seconds 1.0f

/* Positions among the screen's labels and among its images. The labels begin with the title, if the screen shows one,
   and the subtitle. */
enum
{
	k_joining_stage_label = 1,
	k_joining_progress_image = 0
};

/* Where a fade of the sound classes ends and how long it takes. */
struct s_joining_screen_fade
{
	long decibel_bits; /* The level in decibels, a real passed as its bits. */
	real duration; /* Seconds. */
};

class c_session_joining_screen : public c_ui_screen
{
public:
	c_session_joining_screen(long channel, long window_slot, word user_flags);
	~c_session_joining_screen();

	virtual void update_tree();
	/* Returns true for every event to mark it as handled. This keeps the player from backing
	   out while the simulation waits. */
	virtual bool handle_event(s_widget_event *event)
	{
		return true;
	}
	virtual void load(void *parameters);
	virtual screen_load_proc get_load_proc();
};

// Returns the procedure that opens this screen.
// @retail 0x2521f2
screen_load_proc c_session_joining_screen::get_load_proc()
{
	return session_joining_screen_load;
}

// Queues the joining screen and clears the window's history so Back cannot reopen the previous menu.
// @retail 0x2521f8
c_ui_screen *__stdcall session_joining_screen_load(s_screen_parameters *parameters)
{
	c_session_joining_screen *screen;

	parameters->clears_history = true;
	screen = new c_session_joining_screen(parameters->channel, parameters->window_slot, parameters->user_flags);
	screen->is_heap_allocated = true;
	screen->screen_queue_in_window(parameters);
	return screen;
}

// Creates the joining screen and, in multiplayer, starts to fade out all named sound classes.
// @retail 0x252237
c_session_joining_screen::c_session_joining_screen(long channel, long window_slot, word user_flags) :
	c_ui_screen(_screen_joining, channel, window_slot, user_flags)
{
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		s_joining_screen_fade fade;
		fade.decibel_bits = sound_gain_to_decibels(0.0f);
		fade.duration = k_joining_fade_seconds;
		sound_classes_fade_by_name("", fade.decibel_bits, fade.duration);
	}
}

// Closes the joining screen and, in multiplayer, starts to fade the sound classes back in.
// @retail 0x25229e
c_session_joining_screen::~c_session_joining_screen()
{
	if (g_current_game->game_mode == _game_mode_multiplayer)
	{
		s_joining_screen_fade fade;
		fade.decibel_bits = sound_gain_to_decibels(1.0f);
		fade.duration = k_joining_fade_seconds;
		sound_classes_fade_by_name("", fade.decibel_bits, fade.duration);
	}
}

// @retail 0x252280 deleting c_session_joining_screen

/* Builds the joining screen from a layout of one pane with neither buttons nor a list, as the progress, join status,
   online task and online menu prompt screens do. The lookup records a missing screen definition
   even though the screen ignores the returned index. */
// @retail 0x2522d7
void c_session_joining_screen::load(void *parameters)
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
	c_ui_widget::initialize();
}

/* Updates the connection stage label and progress bar while the simulation waits to start.
   It starts closing the screen when the wait ends. The bar stays empty because
   session_join_get_progress reports zero at every stage. */
// @retail 0x252325
void c_session_joining_screen::update_tree()
{
	if (!widget_is_transitioning((c_widget *)this))
	{
		if (simulation_is_waiting_to_run())
		{
			c_label_widget_base *stage_label = (c_label_widget_base *)find_child(_ui_widget_label, k_joining_stage_label, false);
			c_ui_image *join_progress = (c_ui_image *)find_child(_ui_widget_image, k_joining_progress_image, false);
			long stage_string = 0;
			real progress = 0.0f;

			session_join_get_progress(&stage_string, &progress);
			if (stage_label && stage_string)
			{
				stage_label->widget_text_set_from_screen(stage_string);
			}
			if (join_progress)
			{
				join_progress->fill_fraction = progress;
			}
		}
		else
		{
			start_animation(_widget_animation_close);
		}
	}
	c_ui_widget::update_tree();
}
