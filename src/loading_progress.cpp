// @flags /O2 /arch:SSE /Gr
/* Tells the callbacks that are set which stage of a long loading begins and which one ends.
   No function in src/ sets a callback, so nothing shows these stages.
   The percentage on the loading screen is a separate subject, in loading_progress_text.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include <string.h>
#include "slot_handler.h"
#include "loading_progress.h"
#include "render_queue.h"

enum { k_loading_text_capacity = 0x100 };

typedef void (__stdcall *text_callback)(const char *text, long context);

struct s_text_callback_state
{
	text_callback begin;
	text_callback unused_callback;
	text_callback end;
	long context;
	text_callback override_begin;
	text_callback unused_override_callback;
	text_callback override_end;
	long override_context;
	bool disabled;
	bool pending;
	char text[k_loading_text_capacity];
	// Each stage resets these two fields. Neither reaches the callbacks.
	long unused_index;
	long unused_value;
};

s_text_callback_state g_loading_progress_state;

// Ends the pending loading stage and calls its end callback if enabled and set.
// The override callback takes precedence. The stage ends even when callbacks are disabled.
// @retail 0x1e9650
void loading_progress_end()
{
	if (g_loading_progress_state.pending)
	{
		if (!g_loading_progress_state.disabled)
		{
			if (g_loading_progress_state.override_end)
				g_loading_progress_state.override_end(g_loading_progress_state.text, g_loading_progress_state.override_context);
			else if (g_loading_progress_state.end)
				g_loading_progress_state.end(g_loading_progress_state.text, g_loading_progress_state.context);
		}
		g_loading_progress_state.pending = false;
	}
}

// Starts a loading stage and passes its status text to the begin callback if enabled and set.
// The previous stage ends before its text changes. The new stage keeps up to 255 characters
// of text. The override callback takes precedence.
// @retail 0x1e95d0
void __stdcall loading_progress_begin(const char *text)
{
	// The original reads the text argument through its address after ending the previous stage.
	const char *const *text_reference = &text;
	loading_progress_end();
	g_loading_progress_state.pending = true;
	strncpy(g_loading_progress_state.text, *text_reference, sizeof(g_loading_progress_state.text));
	g_loading_progress_state.text[(long)sizeof(g_loading_progress_state.text) - 1] = 0;
	g_loading_progress_state.unused_index = NONE;
	g_loading_progress_state.unused_value = 0;
	if (!g_loading_progress_state.disabled)
	{
		if (g_loading_progress_state.override_begin)
			g_loading_progress_state.override_begin(g_loading_progress_state.text, g_loading_progress_state.override_context);
		else if (g_loading_progress_state.begin)
			g_loading_progress_state.begin(g_loading_progress_state.text, g_loading_progress_state.context);
	}
}
