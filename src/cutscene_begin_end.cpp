// @flags /O2 /Ob1 /arch:SSE /Gr
/* The start and the end of a cutscene, as scripts ask for them: what they switch on and off in the game. */

#include "base_definitions.h"
#include "globals.h"
#include "timed_effect.h"
#include <string.h>
#include "cutscene_begin_end.h"
#include "object_base_type.h"
#include "cutscene_state.h"
#include "camera_lifecycle.h"
#include "hs_game_evaluators.h"
#include "projectile_cleanup.h"

byte *g_bloom_settings;

// Restores player control and AI vocalizations and starts fading out the letterbox.
// Resets the screen effect, cancels the scripted field of view and restores the gameplay bloom fades.
// @retail 0x13ca80
void cutscene_end(void)
{
	s_object_globals *objects = g_object_globals;
	s_local_player_assignments *players = g_local_player_assignments;
	objects->filters_sound_curves = false;
	objects->holds_final_pose = false;
	g_current_game->includes_camera_visibility = false;
	s_cutscene_globals *cutscene = g_cutscene_globals;
	cutscene->shows_letterbox = false;
	players->control_disabled = false;
	g_ai_shared_state->vocalizations_enabled = true;
	cutscene->is_playing = false;

	if (g_timed_effect_globals)
	{
		memset(g_timed_effect_globals, 0, sizeof(*g_timed_effect_globals));
		g_timed_effect_globals->channel_scales[0] = 1.0f;
		g_timed_effect_globals->channel_scales[1] = 1.0f;
		g_timed_effect_globals->channel_scales[2] = 1.0f;
		g_timed_effect_globals->channel_scales[3] = 1.0f;
		g_timed_effect_globals->screen_gamma = 1.0f;
		g_timed_effect_globals->near_clip_distance = 0.0f;
	}
	*g_bloom_settings = false;
	memset(&g_camera_scripting_globals->field_of_view, 0, sizeof(g_camera_scripting_globals->field_of_view));
	g_cutscene_object_shadows_enabled = false;
}

// Disables player control and AI vocalizations and starts fading in the letterbox.
// Marks all projectiles for deletion unless this is a distributed client.
// Bloom uses its cutscene fades. Objects cast no shadows until a script asks for them.
// @retail 0x13bff0
void cutscene_begin(void)
{
	s_object_globals *objects = g_object_globals;
	s_ai_globals *ai_state = g_ai_shared_state;
	objects->filters_sound_curves = true;
	objects->holds_final_pose = true;
	g_local_player_assignments->control_disabled = true;
	s_cutscene_globals *cutscene = g_cutscene_globals;
	ai_state->vocalizations_enabled = false;
	cutscene->shows_letterbox = true;
	cutscene->is_playing = true;
	projectile_delete_all();
	*g_bloom_settings = true;
	g_current_game->includes_camera_visibility = true;
	// Scripts can silence ambient detail sounds. The sound code ignores this switch outside cutscenes.
	g_object_looping_sound_globals->allows_cutscene_loop_details = true;
	g_cutscene_object_shadows_enabled = false;
}
