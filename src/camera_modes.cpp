// @flags /O2 /arch:SSE /Gr
/* Chooses the camera of each local player and runs it: first person, following a unit in its seat, observing
   without a unit of its own, the camera director's free camera, or the scripted camera. The command that the
   camera gives goes on to the camera observer, which moves the view. */
#include "object_kinds.h"
#include "string_handles.h"
#include "camera_modes.h"
#include "camera_command.h"
#include "player_datum.h"
#include "unit_record.h"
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

CHECK_LAYOUT(sizeof(((s_camera_mode_state *)0)->command) == sizeof(s_observer_command));

byte g_camera_director_scripting_enabled;

void camera_update_player_mode(long local_index, bool reset);

// Puts a local player back into first person view and forgets the seat phase. Does nothing unless the players move
// their cameras.
// @retail 0x155710
void camera_reset_player_view(long local_index)
{
	if (g_camera_modes.mode == _camera_control_player)
	{
		g_camera_modes.entries[local_index].seat_phase = _camera_seat_phase_none;
		camera_update_player_mode(local_index, true);
	}
}

// Tells whether a local player watches others, without a unit of its own.
// @retail 0x155d60
bool camera_is_observer(long local_index)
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

/* how long the transition to each kind of camera takes, in seconds, from the globals tag */
struct s_camera_defaults
{
	byte unknown00[8];
	real default_transition_time;
	real first_person_transition_time;
	real follow_transition_time;
};

/* How long the camera stays with a unit that falls to its death before the spectator goes on. */
#define k_fall_observer_seconds 2.0f

struct s_camera_globals_view
{
	byte unknown00[0xec];
	s_camera_defaults *defaults;
};

// Gives a local player's camera a new update routine. With use_defaults the transition lasts as long as the
// globals tag says for that kind of camera; a time of zero there leaves the running transition as it is.
// @retail 0x155dd0
void camera_install_update_callback(long index, void *proc, bool use_defaults)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[index];

	entry->proc = proc;
	entry->unused10c = 1.0f;
	entry->unused108 = 0;
	if (use_defaults && g_scenario)
	{
		s_camera_defaults *defaults = ((s_camera_globals_view *)g_globals_tag)->defaults;
		real value;

		if (proc == camera_follow_update)
		{
			value = defaults->follow_transition_time;
		}
		else if (proc == camera_apply_player_look)
		{
			value = defaults->first_person_transition_time;
		}
		else
		{
			value = defaults->default_transition_time;
		}
		if (value != g_math_real_zero)
		{
			entry->transition_time_remaining = value;
		}
	}
}

/* a seat of a unit's or vehicle's tag */
struct s_camera_seat
{
	dword : 4;
	dword uses_third_person_camera : 1;
	dword : 1;
	dword uses_transition_camera : 1;	/* the camera follows while the unit gets in and out */
	dword : 25;
	byte unknown04[0xb0 - 4];
};

/* the part of the tag of a unit or vehicle that has them */
struct s_camera_unit_definition
{
	byte unknown00[0x1cc];
	s_camera_seat *seats;
};

// A third-person seat always uses the following view. Only seats with a transition camera report
// getting in or out in phase and switch to the following view for those animations.
// @retail 0x155810
short camera_choose_unit_view(long unit_index, short *phase)
{
	short result = _camera_view_first_person;
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);

	*phase = _camera_seat_phase_none;
	if (unit && unit->parent_index != NONE)
	{
		s_object_common_datum *parent = OBJECT_DATUM_AT(unit->parent_index);
		long label = unit_animation_get_name(unit_index);

		if ((1 << parent->type) & k_object_unit_mask)
		{
			s_camera_unit_definition *definition =
				(s_camera_unit_definition *)g_tag_instances[parent->definition_index & 0xffff].bytes;
			s_camera_seat *seat = &definition->seats[unit->parent_seat_index];
			bool uses_transition_camera = seat->uses_transition_camera;

			if (TEST_FIELD_BIT(seat->uses_third_person_camera))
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
				else if (label == _animation_exit)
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

/* the state of camera_follow_update (s_camera_follow_mode_state in unit_cameras.cpp), which starts at mode_state_data
   of the camera mode entry */
struct s_camera_follow_state
{
	byte initialized;
	byte unknown01;
	byte constrained;
	byte unknown03;
	byte alternate;
	byte unknown05;
	short unknown06;
	long unit_index;
	short seat_index;
	byte unknown0e[2];
	real yaw;
	real pitch;
	real scale;
};

void camera_install_update_callback(long index, void *proc, bool use_defaults);

// Switches a local player between the first person and the following camera when the seat phase changes. With
// force, it always sets up the camera and leaves any remaining transition time unchanged.
// @retail 0x155920
void camera_update_seat_view(long local_index, bool force)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	long unit_index;
	short phase;
	short view_type;

	if (local_player_exists(local_index))
	{
		unit_index = ((s_player_datum *)g_player_records->data)
			[g_local_player_assignments->entries[local_index] & 0xffff].unit_index;
	}
	else
	{
		unit_index = NONE;
	}
	view_type = camera_choose_unit_view(unit_index, &phase);
	if (force || entry->seat_phase != (word)phase)
	{
		if (view_type == _camera_view_following)
		{
			if (force || entry->proc == camera_apply_player_look)
			{
				s_camera_follow_state *state = (s_camera_follow_state *)&entry->mode_state_data;

				state->initialized = 0;
				state->unknown01 = 0;
				state->constrained = 0;
				state->unknown03 = 0;
				state->unknown06 = 0;
				state->unit_index = NONE;
				state->seat_index = NONE;
				state->pitch = 0.0f;
				state->yaw = 0.0f;
				state->scale = 1.0f;
				state->alternate = 0;
				camera_install_update_callback(local_index, camera_follow_update, !force);
			}
		}
		else if (force || entry->proc == camera_follow_update)
		{
			entry->mode_state_data = 0.0f;
			entry->second_state_word = 0.0f;
			camera_install_update_callback(local_index, camera_apply_player_look, !force);
		}
		entry->seat_phase = phase;
	}
}

// Gives all local cameras to the scripted camera, or gives each player the view that suits its unit again.
// The scripted camera takes it as a new command.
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
		((byte *)g_camera_scripting_globals)[offsetof(s_camera_scripting_object_view, is_enabled)] = *value_reference;
		((byte *)g_camera_scripting_globals)[offsetof(s_camera_scripting_object_view, has_new_command)] = 1;
	}
}

// Gives a local player the camera of the camera director. Sets it up if it was not in use, or with force.
// @retail 0x155d80
void camera_activate_free_view(long local_index, bool force)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	if (force || entry->proc != camera_director_on_update)
	{
		camera_director_initialize((s_camera_director_state *)&entry->mode_state_data, local_index);
		camera_install_update_callback(local_index, camera_director_on_update, false);
	}
}

// Reset always selects first person. Otherwise, only a positive game speed with scripting off allows
// a switch between the unit's view and the spectator camera. A player without a unit observes unless
// outside multiplayer and still waiting for the first spawn.
// @retail 0x155c60
void camera_update_player_mode(long local_index, bool reset)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	if (reset)
	{
		entry->mode_state_data = 0.0f;
		entry->second_state_word = 0.0f;
		camera_install_update_callback(local_index, camera_apply_player_look, false);
	}
	else
	{
		long player_index = NONE;
		if (local_index != NONE)
		{
			player_index = g_local_player_assignments->entries[local_index];
		}
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & 0xffff];
		bool observer = player->unit_index == NONE;
		if (g_current_game->game_type != _game_state_multiplayer)
		{
			observer = observer && !(player->flags & k_player_initial_spawn_flag);
		}
		if (!*g_camera_scripting_enabled && g_game_time_globals->scale > 0.0f)
		{
			camera_update_seat_view(local_index, false);
			if (observer)
			{
				if (entry->proc != camera_spectator_on_update)
				{
					camera_spectator_initialize((s_camera_spectator_state *)&entry->mode_state_data, local_index, NONE);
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

// Lets the local player watch the unit fall to its death. The spectator tries to switch targets
// after two seconds, even in multiplayer.
// @retail 0x155b60
void camera_start_fall_observer(long unit_index)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
	long owner = unit ? unit->controlling_player : NONE;
	if (owner != NONE)
	{
		unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
		long player_index = NONE;
		if (unit)
		{
			player_index = unit->controlling_player;
		}
		s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & 0xffff];
		long local_index = player->user_index;
		if (local_index != NONE)
		{
			s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
			s_camera_spectator_state *spectator = (s_camera_spectator_state *)&entry->mode_state_data;
			camera_spectator_initialize(spectator, local_index, NONE);
			spectator->target_seconds = k_fall_observer_seconds;
			/* The steps of camera_install_update_callback, written out to match the original's code. The spectator
			   matches neither special case below, so it uses the default transition time. */
			g_camera_modes.entries[local_index].proc = camera_spectator_on_update;
			g_camera_modes.entries[local_index].unused10c = 1.0f;
			g_camera_modes.entries[local_index].unused108 = 0;
			if (g_scenario)
			{
				s_camera_defaults *defaults = ((s_camera_globals_view *)g_globals_tag)->defaults;
				real value;
				if ((void *)camera_spectator_on_update == (void *)camera_follow_update)
				{
					value = defaults->follow_transition_time;
				}
				else if ((void *)camera_spectator_on_update == (void *)camera_apply_player_look)
				{
					value = defaults->first_person_transition_time;
				}
				else
				{
					value = defaults->default_transition_time;
				}
				if (value != g_math_real_zero)
				{
					g_camera_modes.entries[local_index].transition_time_remaining = value;
				}
			}
		}
	}
}

/* How an input axis of the camera is set up: the indices of up to three inputs (-1 for none), their scale,
   the value to start with and its limits. */
struct s_camera_axis_defaults
{
	long indices[3];
	real scale;
	real initial_value;
	real minimum;
	real maximum;
	bool enabled;
};
CHECK_SIZE(s_camera_axis_defaults, 0x20);

extern real const g_camera_secondary_axis_scale, g_real_math_lowest_float, g_real_math_highest_float;
s_camera_axis_defaults g_camera_axis_defaults_table[k_camera_axis_count] = { { { 5, 4, NONE }, 0.15f } };

/* The table itself holds only the indices and the scale of the first axis. This fills in the rest before the
   game starts. */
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

// Sets up each local player's camera and input axes and clears the scripted camera's mode and object. Each
// camera starts in first person: the players control the cameras here, and the other cases never run.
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
			long *field = (long *)((byte *)entry + offsetof(s_camera_mode_state, unknown50));
			((byte *)field)[4] = 0;
			*field = 0;
			entry->transition_time_remaining = 0.0f;
			switch (g_camera_modes.mode)
			{
			case _camera_control_player:
			case _camera_control_player_1:
				{
					real *second_state_word = &entry->second_state_word;
					*second_state_word = 0.0f;
					entry->mode_state_data = 0.0f;
					camera_install_update_callback(index, camera_apply_player_look, false);
					break;
				}
			case _camera_control_director:
				camera_director_initialize((s_camera_director_state *)&entry->mode_state_data, index);
				camera_install_update_callback(index, camera_director_on_update, false);
				break;
			case _camera_control_first_person:
				{
					real *second_state_word = &entry->second_state_word;
					*second_state_word = 0.0f;
					entry->mode_state_data = 0.0f;
					camera_install_update_callback(index, camera_apply_player_look, false);
					break;
				}
			case _camera_control_unchanged:
				break;
			}
			/* Walk the two arrays one axis at a time. Each target follows its initial and current values. */
			dword const *value = ((dword const (*)[sizeof(s_camera_axis_defaults) / sizeof(dword)])
				&g_camera_axis_defaults_table[0].initial_value)[0];
			real *target =
				(real *)((byte *)entry + offsetof(s_camera_mode_state, axes) + offsetof(s_camera_axis_state, target));
			long remaining = k_camera_axis_count;
			do
			{
				*(dword *)(target - 2) = *value; /* s_camera_axis_state::initial_value */
				*target = 0.0f;
				target[-1] = 0.0f; /* s_camera_axis_state::current */
				value += sizeof(s_camera_axis_defaults) / sizeof(dword);
				target += sizeof(s_camera_axis_state) / sizeof(real);
			}
			while (--remaining);
			entry->initialized[0] = 1;
		}
	}
	short *mode = (short *)((byte *)g_camera_scripting_globals + offsetof(s_camera_scripting_object_view, mode));
	long *object =
		(long *)((byte *)g_camera_scripting_globals + offsetof(s_camera_scripting_object_view, object_index));
	*mode = _camera_scripting_mode_none;
	*object = NONE;
}

/* The end of a transition to first person is cut: position and distance are set at once. */
#define k_first_person_cut_seconds 0.2f

__declspec(noinline) void camera_observer_submit_command(long user_index, s_observer_command *command);
// camera_modes_update calls camera_activate_free_view in the original, so it must not be expanded there.
__declspec(noinline) void camera_activate_free_view(long local_index, bool force);

// Runs the camera of each assigned local player and passes its command to the observer. Only the first assigned
// slot sees a pending reset or runs the scripted callback directly. A camera that sets no view leaves the last
// command without its flag for a view.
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
			valid = g_local_player_assignments->entries[index] != NONE;
		}
		if (valid)
		{
			/* which camera it is now */
			s_camera_update_input input;
			((byte *)entry)[offsetof(s_camera_mode_state, blocks_look)] = false;
			((byte *)entry)[offsetof(s_camera_mode_state, blocks_input)] = false;
			memset(&input, 0, sizeof(input));
			input.local_player_index = index;
			input.elapsed_seconds = g_camera_modes.elapsed_seconds;
			switch (g_camera_modes.mode)
			{
			case _camera_control_player:
			case _camera_control_player_1:
				camera_update_player_mode(index, g_camera_modes.reset_pending);
				break;
			case _camera_control_director:
				camera_activate_free_view(index, g_camera_modes.reset_pending);
				break;
			case _camera_control_unchanged:
				break;
			case _camera_control_first_person:
				if (g_camera_modes.reset_pending)
				{
					entry->mode_state_data = 0.0f;
					entry->second_state_word = 0.0f;
					entry->proc = camera_apply_player_look;
					entry->unused10c = 1.0f;
					entry->unused108 = 0;
				}
				break;
			}

			/* Only the first assigned player runs the scripted callback. The other slots
			   submit their previous commands with the view flag cleared. */
			s_observer_command command;
			g_camera_modes.reset_pending = 0;
			memset(&command, 0, sizeof(command));
			if (entry->proc)
			{
				if (entry->proc == camera_scripting_on_director_update)
				{
					long first = NONE;
					for (long user = 0; user < k_local_player_limit; user++)
					{
						if (g_local_player_assignments->entries[user] != NONE)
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
				((void (__stdcall *)(void *, void *, s_observer_command *))entry->proc)(
					&entry->mode_state_data, &input, &command);
			}
		command_ready:

			/* Extend a shorter blend to the remaining transition time. Near the end of a
			   transition to first person, cut position and distance to their final values. */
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
							k_camera_channel_has_own_timer_flag | k_camera_channel_cuts_flag;
						command.channel_timers[_camera_channel_distance] = 0.0f;
						command.channel_flags[_camera_channel_distance] =
							k_camera_channel_has_own_timer_flag | k_camera_channel_cuts_flag;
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
				*(s_observer_command *)((byte *)entry + offsetof(s_camera_mode_state, command)) = command;
			}
			else
			{
				((s_observer_command *)((byte *)entry + offsetof(s_camera_mode_state, command)))->flags &=
					~k_camera_command_sets_view_flag;
			}
			camera_observer_submit_command(index,
				(s_observer_command *)((byte *)entry + offsetof(s_camera_mode_state, command)));
		}
	}
}

// Gets where the camera of a unit is and which way it looks, for the view that suits the unit. Returns that view, first
// person or following.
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
