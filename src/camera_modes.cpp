// @flags /O2 /arch:SSE /Gr
/* Chooses the camera of each local player and runs it: first person, following a unit in its seat, watching
   a fatal fall or another player, the director's free or orbit camera, or the scripted camera.
   Each camera fills in a command, and the camera observer moves the view in response. A transition is the time
   in which the view blends to a newly chosen camera. Start at camera_modes_update, near the end.
   The game only sets player control, so the director's free and orbit cameras go unused.
   The camera counts a unit (a character or vehicle) with a parent as seated unless it detects a seat entry or exit.
   A unit without a parent has no seat phase.
   camera_compute_pose also finds a unit's view for aim assistance without switching cameras.
   camera_modes_reset sets up the cameras and their input axes. */

#include "object_kinds.h"
#include "string_handles.h"
#include "camera_modes.h"
#include "camera_command.h"
#include "player_datum.h"
#include "unit_record.h"
#include "units.h"
#include "object_tag_definitions.h"
#include "projection_storage.h"
#include "layout_checks.h"

#include "base_definitions.h"
#include "globals.h"
#include "local_players.h"
#include <string.h>
#include "unit_cameras.h"
#include "cutscene_camera_motion.h"
#include "camera_director_and_spectator.h"
#include "object_queries.h"
#include "unit_seat_entry_animation.h"
#include "unit_animation_control.h"
#include "camera_lifecycle.h"
#include "camera_scripting_view.h"
#include "game_loop.h"

byte g_camera_director_scripting_enabled;

void camera_update_player_mode(long local_index, bool reset);

// Puts a local player back into first person view and forgets the seat phase. Does so only in the mode
// _camera_control_player. _camera_control_player_without_view_reset, which runs the same updates each frame, is left alone.
// @retail 0x155710
void camera_reset_player_view(long local_index)
{
	if (g_camera_modes.mode == _camera_control_player)
	{
		g_camera_modes.entries[local_index].seat_phase = _camera_seat_phase_none;
		camera_update_player_mode(local_index, true);
	}
}

// Tells whether a local player uses the spectator camera.
// @retail 0x155d60
bool camera_is_spectator(long local_index)
{
	return g_camera_modes.entries[local_index].proc == camera_spectator_on_update;
}

// Returns the local player's e_camera_view_type. During a transition to first person the result
// is _camera_view_other until the transition timer reaches zero.
// @retail 0x155760
long camera_get_view_type(long local_index)
{
	s_camera_mode_state *entry = g_camera_modes.entries + local_index;
	long result = _camera_view_other;

	if (entry->proc == camera_apply_player_look)
	{
		if (entry->transition_time_remaining == g_math_real_zero)
		{
			result = _camera_view_first_person;
		}
	}
	else if (entry->proc == camera_follow_update)
	{
		result = _camera_view_following;
	}
	else if (entry->proc == camera_scripting_on_director_update ||
		(entry->proc == camera_director_on_update && g_camera_director_scripting_enabled))
	{
		result = _camera_view_scripted;
	}
	return result;
}

/* camera_tracks points to the default track reference (see unit_cameras.cpp).
   The same record supplies the transition times in seconds just after that reference.
   A track describes the camera's path as the player looks up or down. */
struct s_camera_defaults
{
	s_tag_reference default_track;
	real default_transition_time;
	real first_person_transition_time;
	real follow_transition_time;
};
CHECK_SIZE(s_camera_defaults, 0x14);
CHECK_OFFSET(s_camera_defaults, default_transition_time, 0x08);

/* Initial time in seconds on the spectator's target timer for a fatal fall. */
#define k_fall_spectator_seconds 2.0f

// Installs a camera update routine. With use_defaults and a loaded scenario, a nonzero
// transition time in the globals tag replaces the remaining time.
// @retail 0x155dd0
void camera_install_update_callback(long index, void *proc, bool use_defaults)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[index];

	entry->proc = proc;
	entry->unused10c = 1.0f;
	entry->unused108 = 0;
	if (use_defaults && g_scenario)
	{
		s_camera_defaults *defaults = (s_camera_defaults *)g_globals_tag->camera_tracks;
		real transition_seconds;

		if (proc == camera_follow_update)
		{
			transition_seconds = defaults->follow_transition_time;
		}
		else if (proc == camera_apply_player_look)
		{
			transition_seconds = defaults->first_person_transition_time;
		}
		else
		{
			transition_seconds = defaults->default_transition_time;
		}
		if (transition_seconds != g_math_real_zero)
		{
			entry->transition_time_remaining = transition_seconds;
		}
	}
}

// Returns first person or following for a unit and writes its seat phase to phase.
// A seat with uses_third_person_camera always gets following. A seat with uses_transition_camera gets it
// while the unit is getting in or out.
// A missing or unparented unit gets first person and no seat phase.
// @retail 0x155810
short camera_choose_unit_view(long unit_index, short *phase)
{
	short result = _camera_view_first_person;
	// The type mask limits the object lookup to units, which carry the seat index.
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);

	*phase = _camera_seat_phase_none;
	if (unit && unit->parent_index != NONE)
	{
		s_object_common_datum *parent = OBJECT_DATUM_AT(unit->parent_index);
		// The requested set can still be _animation_exit when the base animation falls back to idle.
		long requested_animation_set = unit_animation_get_name(unit_index);

		if ((1 << parent->signed_object_type) & k_object_unit_mask)
		{
			// The parent's unit tag holds the seat definitions in an untyped array.
			s_unit_definition *definition =
				(s_unit_definition *)g_tag_instances[parent->definition_index & k_tag_index_mask].bytes;
			s_unit_seat_definition *seat =
				&((s_unit_seat_definition *)definition->unit.seats.address)[unit->parent_seat_index];
			bool uses_transition_camera = seat->flags.uses_transition_camera;

			if (TEST_FIELD_BIT(seat->flags.uses_third_person_camera))
			{
				result = _camera_view_following;
			}
			if (uses_transition_camera)
			{
				bool in_seat_transition = false;

				if (unit_animation_is_seat_entry(unit_index))
				{
					*phase = _camera_seat_phase_getting_in;
					in_seat_transition = true;
				}
				else if (requested_animation_set == _animation_exit)
				{
					*phase = _camera_seat_phase_getting_out;
					in_seat_transition = true;
				}
				if (in_seat_transition)
				{
					result = _camera_view_following;
					goto done;
				}
			}
		}
		*phase = _camera_seat_phase_seated;
	}
done:
	return result;
}

// Updates the local player's camera for a change of seat phase. It switches between first person and
// following only if one of those cameras is already in use. It records the new phase even if another
// camera stays in control. With force, it always sets up the camera that suits the unit and leaves
// any remaining transition time unchanged.
// @retail 0x155920
void camera_update_seat_view(long local_index, bool force)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	long unit_index;
	short phase;
	short view_type;

	if (local_player_exists(local_index))
	{
		// The local slot holds a player handle. Its low word indexes the pool of player records.
		unit_index = ((s_player_datum *)g_player_records->data)
			[g_local_player_assignments->players_by_user[local_index] & k_player_slot_mask].unit_index;
	}
	else
	{
		unit_index = NONE;
	}
	view_type = camera_choose_unit_view(unit_index, &phase);

	// A forced switch also resets the state of a camera already in use.
	if (force || entry->seat_phase != (word)phase)
	{
		if (view_type == _camera_view_following)
		{
			if (force || entry->proc == camera_apply_player_look)
			{
				s_camera_follow_mode_state *state = &entry->state.follow;

				state->initialized = 0;
				state->unused01 = 0;
				state->crouch_or_jump_held = 0;
				state->unused03 = 0;
				state->unused06 = 0;
				state->unit_index = NONE;
				state->seat_index = NONE;
				state->pitch = 0.0f;
				state->yaw = 0.0f;
				state->camera_offset_scale = 1.0f;
				state->alternate = 0;
				camera_install_update_callback(local_index, camera_follow_update, !force);
			}
		}
		else if (force || entry->proc == camera_follow_update)
		{
			entry->state.first_person.previous_field_of_view = 0.0f;
			entry->state.first_person.unused04 = 0.0f;
			camera_install_update_callback(local_index, camera_apply_player_look, !force);
		}
		entry->seat_phase = phase;
	}
}

// Gives all local cameras to the script or, with is_enabled false, back to the view of each player's unit.
// The scripted camera takes either change as a new command.
// @retail 0x155a30
void __stdcall camera_scripting_set_enabled(byte is_enabled)
{
	/* The original keeps this parameter on the stack; reading it through a pointer does that here. */
	byte const *value_reference = &is_enabled;
	*g_camera_scripting_enabled = *value_reference;
	for (long index = 0; index < k_local_player_limit; index++)
	{
		s_camera_mode_state *entry = &g_camera_modes.entries[index];
		if (*value_reference)
		{
			entry->proc = camera_scripting_on_director_update;
			entry->unused10c = 1.0f;
			entry->unused108 = 0;
		}
		else
		{
			camera_update_seat_view(index, true);
		}
		/* A store to the bool fields themselves would first turn the byte into 0 or 1. */
		((byte *)g_camera_scripting_globals)[offsetof(s_camera_scripting_storage, is_enabled)] = *value_reference;
		((byte *)g_camera_scripting_globals)[offsetof(s_camera_scripting_storage, has_new_command)] = 1;
	}
}

// Gives the director control of a local camera for free flight, orbit or scripting.
// Initializes the director if it was not in use or if force is true.
// @retail 0x155d80
void camera_activate_director(long local_index, bool force)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	if (force || entry->proc != camera_director_on_update)
	{
		camera_director_initialize(&entry->state.director, local_index);
		camera_install_update_callback(local_index, camera_director_on_update, false);
	}
}

// Chooses between the unit's view and the spectator camera for a local player. A reset selects first person.
// Otherwise changes require scripting off and positive game speed. A player without a unit
// gets the spectator camera. The exception is a player outside multiplayer who still waits for the first spawn.
// @retail 0x155c60
void camera_update_player_mode(long local_index, bool reset)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	if (reset)
	{
		entry->state.first_person.previous_field_of_view = 0.0f;
		entry->state.first_person.unused04 = 0.0f;
		camera_install_update_callback(local_index, camera_apply_player_look, false);
	}
	else
	{
		long player_index = NONE;
		if (local_index != NONE)
		{
			player_index = g_local_player_assignments->players_by_user[local_index];
		}
		// The pool stores the player records as bytes.
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_player_slot_mask];
		bool use_spectator_camera = player->unit_index == NONE;
		if (g_current_game->game_mode != _game_mode_multiplayer)
		{
			use_spectator_camera = use_spectator_camera && !(player->flags & k_player_initial_spawn_flag);
		}
		if (!*g_camera_scripting_enabled && g_game_time_globals->scale > 0.0f)
		{
			camera_update_seat_view(local_index, false);
			if (use_spectator_camera)
			{
				if (entry->proc != camera_spectator_on_update)
				{
					camera_spectator_initialize(&entry->state.spectator, local_index, NONE);
					camera_install_update_callback(local_index, camera_spectator_on_update, true);
				}
			}
			else if (entry->proc == camera_spectator_on_update)
			{
				camera_update_seat_view(local_index, true);
			}
		}
	}
}

// Gives the player who controls the unit the spectator camera, to watch the unit fall to its death.
// Does nothing if no player controls the unit or that player is remote. Sets the spectator's target timer to
// two seconds, even in multiplayer. The target can change sooner. Pausing stops the automatic
// switch when the timer runs out. The spectator needs a loaded level section.
// @retail 0x155b60
void camera_start_fall_spectator(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	long controlling_player = unit ? unit->controlling_player : NONE;
	if (controlling_player != NONE)
	{
		// The original looks up the unit again to get the player slot.
		unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
		long player_index = NONE;
		if (unit)
		{
			player_index = unit->controlling_player;
		}
		// The player record maps the handle to a local slot, or NONE for a remote player.
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & k_player_slot_mask];
		long local_index = player->user_index;
		if (local_index != NONE)
		{
			s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
			s_camera_spectator_state *spectator = &entry->state.spectator;
			camera_spectator_initialize(spectator, local_index, NONE);
			spectator->target_seconds = k_fall_spectator_seconds;

			/* The spectator uses the default transition. The callback setup is written out to match the original's
			   code. */
			g_camera_modes.entries[local_index].proc = camera_spectator_on_update;
			g_camera_modes.entries[local_index].unused10c = 1.0f;
			g_camera_modes.entries[local_index].unused108 = 0;
			if (g_scenario)
			{
				// The track reference and transition times share the same record, as in camera_install_update_callback.
				s_camera_defaults *defaults = (s_camera_defaults *)g_globals_tag->camera_tracks;
				real transition_seconds;
				if ((void *)camera_spectator_on_update == (void *)camera_follow_update)
				{
					transition_seconds = defaults->follow_transition_time;
				}
				else if ((void *)camera_spectator_on_update == (void *)camera_apply_player_look)
				{
					transition_seconds = defaults->first_person_transition_time;
				}
				else
				{
					transition_seconds = defaults->default_transition_time;
				}
				if (transition_seconds != g_math_real_zero)
				{
					g_camera_modes.entries[local_index].transition_time_remaining = transition_seconds;
				}
			}
		}
	}
}

enum { k_camera_inputs_per_axis = 3 };
#define k_camera_first_axis_scale 0.15f

/* How an input axis of the camera is set up: the indices of up to three inputs (-1 for none), their scale,
   the value to start with and its limits. Only initial_value is ever read, by camera_modes_reset, and it is zero
   for every axis. So nothing tells which inputs the indices below stand for. */
struct s_camera_axis_defaults
{
	long indices[k_camera_inputs_per_axis];
	real scale;
	real initial_value;
	real minimum;
	real maximum;
	bool enabled;
};
CHECK_SIZE(s_camera_axis_defaults, 0x20);

extern real const g_camera_secondary_axis_scale, g_real_math_lowest_float, g_real_math_highest_float;
s_camera_axis_defaults g_camera_axis_defaults_table[k_camera_axis_count] = { { { 5, 4, NONE }, k_camera_first_axis_scale } };

/* Fills in the camera input defaults before the game starts. The table supplies the first
   axis's indices and scale. Axis 2 keeps zero as its second input index. */
struct c_camera_axis_defaults_initializer
{
	c_camera_axis_defaults_initializer()
	{
		g_camera_axis_defaults_table[1].indices[0] = 6;
		g_camera_axis_defaults_table[1].indices[1] = 7;
		g_camera_axis_defaults_table[2].indices[0] = 1;
		g_camera_axis_defaults_table[3].indices[0] = 3;
		g_camera_axis_defaults_table[3].indices[1] = 2;
		for (long i = 1; i < k_camera_axis_count; i++)
		{
			g_camera_axis_defaults_table[i].indices[2] = NONE;
			g_camera_axis_defaults_table[i].scale = g_camera_secondary_axis_scale;
		}
		for (long i = 0; i < k_camera_axis_count; i++)
		{
			g_camera_axis_defaults_table[i].minimum = g_real_math_lowest_float;
			g_camera_axis_defaults_table[i].maximum = g_real_math_highest_float;
			g_camera_axis_defaults_table[i].enabled = i != 1;
		}
	}
};
static c_camera_axis_defaults_initializer initialize_camera_axis_defaults;

/* Distances back from the target pointer, in units of one real. */
enum
{
	k_camera_axis_initial_value_back = (offsetof(s_camera_axis_state, target) -
		offsetof(s_camera_axis_state, initial_value)) / sizeof(real),
	k_camera_axis_current_back = (offsetof(s_camera_axis_state, target) -
		offsetof(s_camera_axis_state, current)) / sizeof(real)
};

// Sets up each local player's camera and input axes and clears the scripted camera's mode and object. Each
// camera starts in first person: the players control the cameras here, and the other cases never run.
// The casts and the pointers into records are there to match the original's code.
// @retail 0x155380
void camera_modes_reset(void)
{
	memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
	g_camera_modes.mode = _camera_control_player;
	g_camera_modes.reset_pending = 0;
	for (long index = 0; index < k_local_player_limit; index++)
	{
		s_camera_mode_state *entry = &g_camera_modes.entries[index];
		if (!entry->initialized[0])
		{
			/* The byte after unused50 is unused54. Both are cleared, and nothing reads either. */
			long *field = (long *)((byte *)entry + offsetof(s_camera_mode_state, unused50));
			((byte *)field)[(long)sizeof(*field)] = 0;
			*field = 0;
			entry->transition_time_remaining = 0.0f;
			switch (g_camera_modes.mode)
			{
			case _camera_control_player:
			case _camera_control_player_without_view_reset:
				{
					real *unused_field = &entry->state.first_person.unused04;
					*unused_field = 0.0f;
					entry->state.first_person.previous_field_of_view = 0.0f;
					camera_install_update_callback(index, camera_apply_player_look, false);
					break;
				}
			case _camera_control_director:
				camera_director_initialize(&entry->state.director, index);
				camera_install_update_callback(index, camera_director_on_update, false);
				break;
			case _camera_control_first_person:
				{
					real *unused_field = &entry->state.first_person.unused04;
					*unused_field = 0.0f;
					entry->state.first_person.previous_field_of_view = 0.0f;
					camera_install_update_callback(index, camera_apply_player_look, false);
					break;
				}
			case _camera_control_unchanged:
				break;
			}

			/* Each axis starts at zero. The two pointers step from one default to the next and
			   from one target to the next. Relative to target, current is one real back and the
			   bits of initial_value are two back. */
			dword const *value = ((dword const (*)[sizeof(s_camera_axis_defaults) / sizeof(dword)])
				&g_camera_axis_defaults_table[0].initial_value)[0];
			real *target =
				(real *)((byte *)entry + offsetof(s_camera_mode_state, axes) + offsetof(s_camera_axis_state, target));
			long remaining = k_camera_axis_count;
			do
			{
				*(dword *)(target - (long)k_camera_axis_initial_value_back) = *value;
				*target = 0.0f;
				target[-(long)k_camera_axis_current_back] = 0.0f;
				value += sizeof(s_camera_axis_defaults) / sizeof(dword);
				target += sizeof(s_camera_axis_state) / sizeof(real);
			}
			while (--remaining);
			entry->initialized[0] = 1;
		}
	}

	// The original takes both field addresses before clearing the scripted view.
	short *mode = (short *)((byte *)g_camera_scripting_globals + offsetof(s_camera_scripting_storage, mode));
	long *object =
		(long *)((byte *)g_camera_scripting_globals + offsetof(s_camera_scripting_storage, object_index));
	*mode = _camera_scripting_mode_none;
	*object = NONE;
}

/* Below this many seconds left in a transition to first person, position and distance take their final values at
   once. */
#define k_first_person_cut_seconds 0.2f

// Validates the command and saves its address for the observer. The original calls this out of line.
__declspec(noinline) void camera_observer_submit_command(long user_index, s_observer_command *command);
// Gives the director control of a local player's camera.
// camera_modes_update calls camera_activate_director in the original, so it must not be expanded there.
__declspec(noinline) void camera_activate_director(long local_index, bool force);

// Runs each assigned local player's camera and sends its command to the observer. The update
// routine gets the camera state, input and a command to fill in. Only the local player index
// and elapsed seconds are set in the input. Only the first assigned slot would see a pending reset,
// but nothing in the game requests one.
// If a routine supplies no new view, its previous command goes out again with sets_view cleared.
// The transition timer then stays where it was.
// @retail 0x1554b0
void camera_modes_update(real elapsed)
{
	g_camera_modes.elapsed_seconds = elapsed;
	for (long index = 0; index < k_local_player_limit; index++)
	{
		s_camera_mode_state *entry = &g_camera_modes.entries[index];
		bool valid = false;
		if (index != NONE)
		{
			valid = g_local_player_assignments->players_by_user[index] != NONE;
		}
		if (valid)
		{
			/* The control mode chooses the routine that will fill in this player's command. */
			s_camera_update_input input;
			entry->blocks_look = false;
			entry->blocks_input = false;
			memset(&input, 0, sizeof(input));
			input.local_player_index = index;
			input.elapsed_seconds = g_camera_modes.elapsed_seconds;
			switch (g_camera_modes.mode)
			{
			case _camera_control_player:
			case _camera_control_player_without_view_reset:
				camera_update_player_mode(index, g_camera_modes.reset_pending);
				break;
			case _camera_control_director:
				camera_activate_director(index, g_camera_modes.reset_pending);
				break;
			case _camera_control_unchanged:
				break;
			case _camera_control_first_person:
				if (g_camera_modes.reset_pending)
				{
					entry->state.first_person.previous_field_of_view = 0.0f;
					entry->state.first_person.unused04 = 0.0f;
					entry->proc = camera_apply_player_look;
					entry->unused10c = 1.0f;
					entry->unused108 = 0;
				}
				break;
			}

			/* Only the first assigned slot runs the script. The other scripted slots resend their last command
			   with sets_view cleared. */
			s_observer_command command;
			g_camera_modes.reset_pending = 0;
			memset(&command, 0, sizeof(command));
			if (entry->proc)
			{
				if (entry->proc == camera_scripting_on_director_update)
				{
					// The original searches the local slots again here, even after finding an assigned player above.
					long first = NONE;
					for (long user = 0; user < k_local_player_limit; user++)
					{
						if (g_local_player_assignments->players_by_user[user] != NONE)
						{
							first = user;
							break;
						}
					}
					if (index != first)
					{
						goto command_ready;
					}
				}
				// All routines share this calling convention. The script ignores state and input.
				((void (__stdcall *)(void *, void *, s_observer_command *))entry->proc)(
					&entry->state, &input, &command);
			}
		command_ready:

			/* Extend a shorter common blend to the time left, or set position and distance at once near the end of a
			   transition to first person. */
			if (command.flags & k_camera_command_sets_view_flag)
			{
				if (entry->transition_time_remaining != 0.0f)
				{
					if (entry->transition_time_remaining < k_first_person_cut_seconds &&
						entry->proc == camera_apply_player_look)
					{
						entry->transition_time_remaining = 0.0f;
						command.channel_timers[_camera_channel_position] = 0.0f;
						command.channel_flags[_camera_channel_position] =
							k_camera_channel_has_own_timer_flag | k_camera_channel_resets_blend_flag;
						command.channel_timers[_camera_channel_distance] = 0.0f;
						command.channel_flags[_camera_channel_distance] =
							k_camera_channel_has_own_timer_flag | k_camera_channel_resets_blend_flag;
					}
					else if (!(command.timer > entry->transition_time_remaining))
					{
						command.timer = entry->transition_time_remaining;
					}
					real remaining = entry->transition_time_remaining - elapsed;
					if (remaining < 0.0f)
					{
						remaining = 0.0f;
					}
					entry->transition_time_remaining = remaining;
				}
				entry->command = command;
			}
			else
			{
				entry->command.flags &= ~k_camera_command_sets_view_flag;
			}
			camera_observer_submit_command(index, &entry->command);
		}
	}
}

// Writes the unit's camera pose for aim assistance and returns first person or following.
// @retail 0x1557c0
short camera_compute_pose(long unit_index, point3f *position, vector3f *forward)
{
	short phase;
	short result = camera_choose_unit_view(unit_index, &phase);
	if (result == _camera_view_first_person)
	{
		camera_get_first_person_view(unit_index, position, forward);
	}
	else
	{
		camera_get_follow_view(unit_index, position, forward);
	}
	return result;
}
