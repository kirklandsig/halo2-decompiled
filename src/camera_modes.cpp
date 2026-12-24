// @flags /O2 /arch:SSE /Gr
/* Chooses the camera of each local player and runs it: first person, following a unit in its seat, observing
   without a unit of its own, the camera director's free camera, or the scripted camera. The command that the
   camera gives goes on to the camera observer, which moves the view. */
#include "camera_modes.h"
#include "projection_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "local_players.h"
#include <string.h>

byte g_camera_director_scripting_enabled;

struct s_observer_command;
void __stdcall camera_apply_player_look(void *state, void *input, s_observer_command *command);
void __stdcall camera_follow_update(void *state, void *input, s_observer_command *command);
void __stdcall camera_scripting_on_director_update(long user_index, long unused, s_observer_command *command);
void __stdcall camera_director_on_update(void *state, void *input, s_observer_command *command);
void __stdcall camera_spectator_on_update(void *state, void *input, s_observer_command *command);

void camera_update_player_mode(long local_index, bool reset);

// Puts a local player back into first person view and forgets the seat phase. Does nothing unless the camera
// mode is 0.
// @retail 0x155710
void camera_reset_player_view(long index)
{
	if (g_camera_modes.mode == 0)
	{
		g_camera_modes.entries[index].seat_phase = 0;
		camera_update_player_mode(index, true);
	}
}

// @retail 0x155d60
bool camera_is_observer(long index)
{
	return g_camera_modes.entries[index].proc == camera_spectator_on_update;
}

// Returns the kind of view of a local player: 0 first person, 1 following, 2 scripted, 3 any other. A first
// person view counts as 3 until the transition to it is over.
// @retail 0x155760
long camera_get_view_type(long index)
{
	s_camera_mode_state *entry = g_camera_modes.entries + index;
	long result = 3;
	if (entry->proc == camera_apply_player_look)
	{
		if (entry->value == g_math_real_zero)
		{
			result = 0;
		}
	}
	else if (entry->proc == camera_follow_update)
	{
		result = 1;
	}
	else if (entry->proc == camera_scripting_on_director_update || (entry->proc == camera_director_on_update && g_camera_director_scripting_enabled))
	{
		result = 2;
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
	entry->value10c = 1.0f;
	entry->flag108 = 0;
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
			entry->value = value;
		}
	}
}

/* the fields of a unit or vehicle that the camera code reads */
struct s_camera_object
{
	long definition_index;
	byte unknown04[0x14 - 4];
	long parent_index;
	byte unknown18[0xaa - 0x18];
	byte type;
	byte unknownab[0x1fc - 0xab];
	short seat_index;
};

struct s_camera_object_header
{
	byte unknown00[8];
	s_camera_object *object;
};

struct s_camera_seat
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword uses_third_person_camera : 1;
	dword flag5 : 1;
	dword uses_transition_camera : 1;
	dword : 25;
	byte unknown04[0xb0 - 4];
};

struct s_camera_unit_definition
{
	byte unknown00[0x1cc];
	s_camera_seat *seats;
};

struct s_camera_player
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
bool unit_animation_is_seat_entry(long object_index);
long unit_animation_get_name(long object_index);

// Returns the view that suits a unit: 0 first person, 1 following. mode gets the seat phase: 0 not in a seat,
// 1 getting in, 2 seated, 3 getting out. The phases 1 and 3 exist only for seats with a transition camera,
// and both use the following view.
// @retail 0x155810
short camera_choose_unit_view(long unit_index, short *mode)
{
	short result = 0;
	s_camera_object *unit = (s_camera_object *)object_try_get(unit_index, 3);

	*mode = 0;
	if (unit && unit->parent_index != NONE)
	{
		s_camera_object *parent = ((s_camera_object_header *)g_object_headers->data)[unit->parent_index & 0xffff].object;
		long label = unit_animation_get_name(unit_index);

		if ((1 << parent->type) & 3)
		{
			s_camera_unit_definition *definition = (s_camera_unit_definition *)g_tag_instances[parent->definition_index & 0xffff].bytes;
			s_camera_seat *seat = &definition->seats[unit->seat_index];
			bool flag6 = seat->uses_transition_camera;

			if (TEST_FIELD_BIT(seat->uses_third_person_camera))
			{
				result = 1;
			}
			if (flag6)
			{
				bool mode_selected = false;

				if (unit_animation_is_seat_entry(unit_index))
				{
					*mode = 1;
					mode_selected = true;
				}
				else if (label == 0x400004a)
				{
					*mode = 3;
					mode_selected = true;
				}
				if (mode_selected)
				{
					result = 1;
					goto done;
				}
			}
		}
		*mode = 2;
	}
done:
	return result;
}

/* the state of camera_follow_update, which starts at first_person_fov of the camera mode entry */
struct s_camera_follow_state
{
	byte initialized;
	byte value11;
	byte is_restricted;
	byte value13;
	byte alternate;
	byte unknown15;
	short value16;
	long unit_index;
	short seat_index;
	byte unknown1e[2];
	real yaw;
	real pitch;
	real scale;
};

void camera_install_update_callback(long index, void *proc, bool use_defaults);

// Switches a local player between the first person and the following camera when the seat phase changes. With
// force the camera is set up again in any case, and at once instead of with a transition.
// @retail 0x155920
void camera_update_seat_view(long local_index, bool force)
{
	s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
	long unit_index;
	short mode;
	short result;

	if (local_player_exists(local_index))
	{
		unit_index = ((s_camera_player *)g_player_records->data)[g_local_player_assignments->entries[local_index] & 0xffff].unit_index;
	}
	else
	{
		unit_index = NONE;
	}
	result = camera_choose_unit_view(unit_index, &mode);
	if (force || entry->seat_phase != (word)mode)
	{
		if (result == 1)
		{
			if (force || entry->proc == camera_apply_player_look)
			{
				s_camera_follow_state *state = (s_camera_follow_state *)&entry->first_person_fov;

				state->initialized = 0;
				state->value11 = 0;
				state->is_restricted = 0;
				state->value13 = 0;
				state->value16 = 0;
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
			entry->first_person_fov = 0.0f;
			entry->value14 = 0.0f;
			camera_install_update_callback(local_index, camera_apply_player_look, !force);
		}
		entry->seat_phase = mode;
	}
}

struct s_unknown_78;
extern s_unknown_78 *g_camera_scripting_globals;

// Gives all local cameras to the scripted camera, or gives each player the view that suits its unit again.
// The second byte of the scripted camera's state marks a new command.
// @retail 0x155a30
void __stdcall camera_scripting_set_enabled(byte value)
{
	/* Read through a pointer to match the original's code. */
	byte const *value_reference = &value;
	*g_camera_scripting_enabled = *value_reference;
	for (long index = 0; index < 4; index++)
	{
		s_camera_mode_state *entry = &g_camera_modes.entries[index];
		if (*value_reference)
		{
			entry->proc = camera_scripting_on_director_update;
			entry->value10c = 1.0f;
			entry->flag108 = 0;
		}
		else
		{
			camera_update_seat_view(index, true);
		}
		((byte *)g_camera_scripting_globals)[0] = *value_reference;
		((byte *)g_camera_scripting_globals)[1] = 1;
	}
}

struct s_view_state;
struct s_observer_state;
void camera_director_initialize(s_view_state *state, long local_index);
void camera_spectator_initialize(s_observer_state *observer, long local_index, long target);

// Gives a local player the camera of the camera director. Sets it up if it was not in use, or with force.
// @retail 0x155d80
void camera_activate_free_view(long local_index, bool force)
{
    s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
    if (force || entry->proc != camera_director_on_update)
    {
        camera_director_initialize((s_view_state *)&entry->first_person_fov, local_index);
        camera_install_update_callback(local_index, camera_director_on_update, false);
    }
}

// With reset, returns to first person. Otherwise keeps the camera in step with the player: the view that
// suits its unit, or the observer camera while it has none. Outside multiplayer a player that has not spawned
// yet (bit 3 of the flags) does not observe. Nothing changes under scripted control or at game speed 0.
// @retail 0x155c60
void camera_update_player_mode(long local_index, bool reset)
{
    s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
    if (reset)
    {
        entry->first_person_fov = 0.0f;
        entry->value14 = 0.0f;
        camera_install_update_callback(local_index, camera_apply_player_look, false);
    }
    else
    {
        long player_index = NONE;
        if (local_index != NONE)
            player_index = g_local_player_assignments->entries[local_index];
        s_camera_player *player = &((s_camera_player *)g_player_records->data)[player_index & 0xffff];
        bool observer = player->unit_index == NONE;
        if (g_current_game_options->state != 2)
            observer = observer && !(((byte *)player)[2] & 8);
        if (!*g_camera_scripting_enabled && g_game_time_globals->scale > 0.0f)
        {
            camera_update_seat_view(local_index, false);
            if (observer)
            {
                if (entry->proc != camera_spectator_on_update)
                {
                    camera_spectator_initialize((s_observer_state *)&entry->first_person_fov, local_index, NONE);
                    camera_install_update_callback(local_index, camera_spectator_on_update, true);
                }
            }
            else if (entry->proc == camera_spectator_on_update)
                camera_update_seat_view(local_index, true);
        }
    }
}

// Lets the local player whose unit falls to its death watch it with the observer camera, which moves on to
// another target after two seconds.
// @retail 0x155b60
void camera_start_fall_observer(long unit_index)
{
    byte *unit = (byte *)object_try_get(unit_index, 3);
    long owner = unit ? *(long *)(unit + 0x13c) : NONE;
    if (owner != NONE)
    {
        unit = (byte *)object_try_get(unit_index, 3);
        long player_index = NONE;
        if (unit)
            player_index = *(long *)(unit + 0x13c);
        s_camera_player *player = &((s_camera_player *)g_player_records->data)[player_index & 0xffff];
        long local_index = *(short *)((byte *)player + 0x28);
        if (local_index != NONE)
        {
            s_camera_mode_state *entry = &g_camera_modes.entries[local_index];
            s_observer_state *state = (s_observer_state *)&entry->first_person_fov;
            camera_spectator_initialize(state, local_index, NONE);
            *(real *)((byte *)state + 0x38) = 2.0f;
            /* The steps of camera_install_update_callback, written out to match the original's code. The two
               comparisons are never true. */
            g_camera_modes.entries[local_index].proc = camera_spectator_on_update;
            g_camera_modes.entries[local_index].value10c = 1.0f;
            g_camera_modes.entries[local_index].flag108 = 0;
            if (g_scenario)
            {
                s_camera_defaults *defaults = ((s_camera_globals_view *)g_globals_tag)->defaults;
                real value;
                if ((void *)camera_spectator_on_update == (void *)camera_follow_update)
                    value = defaults->follow_transition_time;
                else if ((void *)camera_spectator_on_update == (void *)camera_apply_player_look)
                    value = defaults->first_person_transition_time;
                else
                    value = defaults->default_transition_time;
                if (value != g_math_real_zero)
                    g_camera_modes.entries[local_index].value = value;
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
typedef char assert_camera_axis_defaults_size[(sizeof(s_camera_axis_defaults) == 0x20) ? 1 : -1];

extern real const g_camera_secondary_axis_scale, g_real_math_lowest_float, g_real_math_highest_float;
s_camera_axis_defaults g_camera_axis_defaults_table[4] = { { { 5, 4, -1 }, 0.15f } };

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
        for (long i = 1; i < 4; i++)
        {
            g_camera_axis_defaults_table[i].indices[2] = -1;
            g_camera_axis_defaults_table[i].scale = g_camera_secondary_axis_scale;
        }
        for (long i = 0; i < 4; i++)
        {
            g_camera_axis_defaults_table[i].minimum = g_real_math_lowest_float;
            g_camera_axis_defaults_table[i].maximum = g_real_math_highest_float;
            g_camera_axis_defaults_table[i].enabled = i != 1;
        }
    }
};
static c_camera_axis_defaults_initializer initialize_camera_axis_defaults;

/* the state of an input axis, from +0x110 of the camera mode entry on */
struct s_camera_axis_state
{
    dword value;
    real current;
    real target;
};

// Sets up the camera and the input axes of every local player and clears the scripted camera's mode and unit.
// The mode is 0 here, so each camera starts in first person and the other cases never run.
// @retail 0x155380
void camera_modes_reset(void)
{
    memset(g_camera_modes.data, 0, sizeof(g_camera_modes.data));
    g_camera_modes.mode = 0;
    g_camera_modes.reset_pending = 0;
    for (long index = 0; index < 4; index++)
    {
        s_camera_mode_state *entry = &g_camera_modes.entries[index];
        if (!entry->initialized[0])
        {
            long *field = (long *)((byte *)entry + 0x50);
            ((byte *)field)[4] = 0;
            *field = 0;
            entry->value = 0.0f;
            switch (g_camera_modes.mode)
            {
            case 0:
            case 1:
            {
                real *value14 = &entry->value14;
                *value14 = 0.0f;
                entry->first_person_fov = 0.0f;
                camera_install_update_callback(index, camera_apply_player_look, false);
                break;
            }
            case 2:
                camera_director_initialize((s_view_state *)&entry->first_person_fov, index);
                camera_install_update_callback(index, camera_director_on_update, false);
                break;
            case 4:
            {
                real *value14 = &entry->value14;
                *value14 = 0.0f;
                entry->first_person_fov = 0.0f;
                camera_install_update_callback(index, camera_apply_player_look, false);
                break;
            }
            case 3:
                break;
            }
            /* The initial values lie eight words apart in the table; walked this way to match the original's
               code. */
            dword const *value = ((dword const (*)[8])&g_camera_axis_defaults_table[0].initial_value)[0];
            real *target = (real *)((byte *)entry + 0x118);
            long remaining = 4;
            do
            {
                *(dword *)(target - 2) = *value;
                *target = 0.0f;
                target[-1] = 0.0f;
                value += 8;
                target += 3;
            } while (--remaining);
            entry->initialized[0] = 1;
        }
    }
    short *mode = (short *)((byte *)g_camera_scripting_globals + 2);
    long *object = (long *)((byte *)g_camera_scripting_globals + 0x3c);
    *mode = 0;
    *object = NONE;
}

/* What a camera asks of the camera observer. Bit 0 of flags marks a command that sets the view. timer is the
   blend time in seconds; a channel with a set bit 0 in channel_flags uses its own time instead. The channels
   are position, offset and screen offset, then distance, field of view and orientation. */
struct s_observer_command
{
    dword flags;
    byte unknown004[0x88 - 0x4];
    real timer;
    byte channel_flags[0x94 - 0x8c];
    vector3f position_channel_timers;
    vector3f view_channel_timers;
};

struct s_camera_update_input
{
    long local_index;
    long unknown04;
    real elapsed;
    byte unknown0c[0x2c - 0xc];
};

__declspec(noinline) void camera_observer_submit_command(long user_index, s_observer_command *command);
// camera_modes_update calls camera_activate_free_view in the original, so it must not be expanded there.
__declspec(noinline) void camera_activate_free_view(long local_index, bool force);

// Runs the camera of each local player and hands its command to the camera observer. Only the first player in
// the game runs the scripted camera. A camera that sets no view leaves the last command with bit 0 cleared.
// @retail 0x1554b0
void camera_modes_update(real elapsed)
{
    *(real *)g_camera_modes.data = elapsed;
    for (long index = 0; index < 4; index++)
    {
        s_camera_mode_state *entry = &g_camera_modes.entries[index];
        bool valid = false;
        if (index != NONE)
            valid = g_local_player_assignments->entries[index] != NONE;
        if (valid)
        {
            s_camera_update_input input;
            ((byte *)entry)[0x55] = 0;
            ((byte *)entry)[0x56] = 0;
            memset(&input, 0, sizeof(input));
            input.local_index = index;
            input.elapsed = *(real *)g_camera_modes.data;
            switch (g_camera_modes.mode)
            {
            case 0:
            case 1:
                camera_update_player_mode(index, g_camera_modes.reset_pending);
                break;
            case 2:
                camera_activate_free_view(index, g_camera_modes.reset_pending);
                break;
            case 3:
                break;
            case 4:
                if (g_camera_modes.reset_pending)
                {
                    entry->first_person_fov = 0.0f;
                    entry->value14 = 0.0f;
                    entry->proc = camera_apply_player_look;
                    entry->value10c = 1.0f;
                    entry->flag108 = 0;
                }
                break;
            }
            s_observer_command command;
            g_camera_modes.reset_pending = 0;
            memset(&command, 0, sizeof(command));
            if (entry->proc)
            {
                if (entry->proc == camera_scripting_on_director_update)
                {
                    long first = NONE;
                    for (long user = 0; user < 4; user++)
                    {
                        if (g_local_player_assignments->entries[user] != NONE)
                        {
                            first = user;
                            break;
                        }
                    }
                    if (index != first) goto command_ready;
                }
                ((void (__stdcall *)(void *, void *, s_observer_command *))entry->proc)(&entry->first_person_fov, &input, &command);
            }
        command_ready:
            if (command.flags & 1)
            {
                if (entry->value != 0.0f)
                {
                    /* The last 0.2 seconds of a transition to first person are cut: position and distance
                       are set at once. */
                    if (entry->value < 0.2f && entry->proc == camera_apply_player_look)
                    {
                        entry->value = 0.0f;
                        command.position_channel_timers.i = 0.0f;
                        command.channel_flags[0] = 3;
                        command.view_channel_timers.i = 0.0f;
                        command.channel_flags[3] = 3;
                    }
                    else if (!(command.timer > entry->value))
                        command.timer = entry->value;
                    real remaining = entry->value - elapsed;
                    if (remaining < 0.0f) remaining = 0.0f;
                    entry->value = remaining;
                }
                *(s_observer_command *)((byte *)entry + 0x5c) = command;
            }
            else
                ((s_observer_command *)((byte *)entry + 0x5c))->flags &= ~1;
            camera_observer_submit_command(index, (s_observer_command *)((byte *)entry + 0x5c));
        }
    }
}

void camera_get_first_person_view(long unit_index, point3f *position, vector3f *forward);
void camera_get_follow_view(long unit_index, point3f *position, vector3f *forward);

// Gets where the camera of a unit is and which way it looks, for the view that suits the unit. Returns that
// view as camera_choose_unit_view does.
// @retail 0x1557c0
short camera_compute_pose(long unit_index, point3f *position, vector3f *forward)
{
    short mode;
    short result = camera_choose_unit_view(unit_index, &mode);
    if (result == 0)
        camera_get_first_person_view(unit_index, position, forward);
    else
        camera_get_follow_view(unit_index, position, forward);
    return result;
}
