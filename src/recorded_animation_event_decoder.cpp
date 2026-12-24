// @flags /O2 /Ob1 /Gr /arch:SSE
/* Decodes recorded animations in version 4. Timed events update the unit's initial controls.
   A single turn can change facing, aim and look together. recorded_animation_control_fields.cpp
   reads the individual control fields. */

#include "base_definitions.h"
#include "unit_recording_playback.h"
#include "real_math_types.h"

/* Angles are in thousandths of half a turn. */
struct s_recorded_animation_angle_delta
{
	short yaw;
	short pitch;
};

struct s_recorded_animation_angles
{
	short yaw;
	short pitch;
};

// Adds changes of 16 bits to a yaw and a pitch. A yaw that passes 1000 or -1000 is changed by half a turn, as
// in recorded_animation_add_byte_angles.
// @retail 0x29ed40
PRIVATE void recorded_animation_add_short_angles(s_recorded_animation_angle_delta const *data, s_recorded_animation_angles *controller)
{
	controller->yaw += data->yaw;
	if (controller->yaw > 1000)
		controller->yaw -= 1000;
	else if (controller->yaw < -1000)
		controller->yaw += 1000;
	controller->pitch += data->pitch;
}

// Converts recorded yaw and pitch into a unit direction vector.
// @retail 0x29ed80
PRIVATE void recorded_animation_decode_direction(vector3f *vector, s_recorded_animation_angles const *controller)
{
	real yaw = (real)controller->yaw * 0.00314159272f;
	real pitch = (real)controller->pitch * 0.00314159272f;
	vector->i = (real)(cos(yaw) * cos(pitch));
	vector->j = (real)(sin(yaw) * cos(pitch));
	vector->k = (real)sin(pitch);
}

/* The angles of the three directions of the unit. Turn events change them, and the vectors in the control
   state are computed from them. */
struct s_recorded_animation_directions
{
    s_recorded_animation_angles facing;
    s_recorded_animation_angles aiming;
    s_recorded_animation_angles looking;
};

/* The control state of the unit with the fields used here. */
struct playback_unit_control_view
{
    byte fields[0x28];
    vector3f facing;
    vector3f aiming;
    vector3f looking;
    byte fields4c[0x30];
};

/* The first byte of an event. The upper six bits are the type. The lower two tell how the delay is stored: 0
   no delay, 1 one tick, 2 in the next byte, 3 in the next two bytes. */
struct s_recorded_animation_event_header
{
    byte type_and_time;
};

void recorded_animation_add_byte_angles(const char *data, short *controller);

// Turns the unit by changes of one byte. The event types 7 to 14 are a mask from 0 to 7: 1 facing, 2 aiming,
// 4 looking. The first selected direction is turned and the other selected ones become equal to it.
// @retail 0x29edc0
PRIVATE void __stdcall recorded_animation_on_byte_turn(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, s_recorded_animation_event_header const *header, byte const **cursor)
{
    char const *data = (char const *)*cursor;
    short mask = (header->type_and_time >> 2) - 7;
    short facing = mask & 1;
    if (mask & 1)
    {
        recorded_animation_add_byte_angles(data, (short *)&controller->facing);
        real yaw = (real)controller->facing.yaw * 0.00314159272f;
        real pitch = (real)controller->facing.pitch * 0.00314159272f;
        control->facing.i = (real)(cos(yaw) * cos(pitch));
        control->facing.j = (real)(sin(yaw) * cos(pitch));
        control->facing.k = (real)sin(pitch);
    }
    short aiming = mask & 2;
    if (mask & 2)
    {
        if (facing)
        {
            controller->aiming = controller->facing;
            control->aiming = control->facing;
        }
        else
        {
            recorded_animation_add_byte_angles(data, (short *)&controller->aiming);
            recorded_animation_decode_direction(&control->aiming, &controller->aiming);
        }
    }
    if (mask & 4)
    {
        if (facing)
        {
            controller->looking = controller->facing;
            control->looking = control->facing;
        }
        else if (aiming)
        {
            controller->looking = controller->aiming;
            control->looking = control->aiming;
        }
        else
        {
            recorded_animation_add_byte_angles(data, (short *)&controller->looking);
            recorded_animation_decode_direction(&control->looking, &controller->looking);
        }
    }
    *cursor += 2;
}

// Turns the unit by changes of two bytes. The event types 15 to 22 are the mask of
// recorded_animation_on_byte_turn from 0 to 7.
// @retail 0x29ef20
PRIVATE void __stdcall recorded_animation_on_short_turn(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, s_recorded_animation_event_header const *header, byte const **cursor)
{
    s_recorded_animation_angle_delta const *data = (s_recorded_animation_angle_delta const *)*cursor;
    short mask = (header->type_and_time >> 2) - 15;
    short facing = mask & 1;
    if (mask & 1)
    {
        recorded_animation_add_short_angles(data, &controller->facing);
        real yaw = (real)controller->facing.yaw * 0.00314159272f;
        real pitch = (real)controller->facing.pitch * 0.00314159272f;
        control->facing.i = (real)(cos(yaw) * cos(pitch));
        control->facing.j = (real)(sin(yaw) * cos(pitch));
        control->facing.k = (real)sin(pitch);
    }
    short aiming = mask & 2;
    if (mask & 2)
    {
        if (facing)
        {
            controller->aiming = controller->facing;
            control->aiming = control->facing;
        }
        else
        {
            recorded_animation_add_short_angles(data, &controller->aiming);
            recorded_animation_decode_direction(&control->aiming, &controller->aiming);
        }
    }
    if (mask & 4)
    {
        if (facing)
        {
            controller->looking = controller->facing;
            control->looking = control->facing;
        }
        else if (aiming)
        {
            controller->looking = controller->aiming;
            control->looking = control->aiming;
        }
        else
        {
            recorded_animation_add_short_angles(data, &controller->looking);
            recorded_animation_decode_direction(&control->looking, &controller->looking);
        }
    }
    *cursor += 4;
}

void __stdcall recorded_animation_on_stance(long a, byte *dest, long c, char **cursor);
void __stdcall recorded_animation_on_aiming_mode(long a, byte *dest, long c, char **cursor);
void __stdcall recorded_animation_on_control_flags(long a, byte *dest, long c, long **cursor);
void __stdcall recorded_animation_on_primary_weapon(long a, byte *dest, long c, byte **cursor);
void __stdcall recorded_animation_on_secondary_weapon(long a, byte *dest, long c, byte **cursor);
void __stdcall recorded_animation_on_movement(long a, byte *dest, long c, real **cursor);

typedef void (__stdcall *animation_event_handler)(s_recorded_animation_directions *,
    playback_unit_control_view *, s_recorded_animation_event_header const *, byte const **);

// The handlers by event type. Type 1 marks the end of the recording.
animation_event_handler const g_recorded_animation_event_handlers_table[24] =
{
    NULL,
    NULL,
    (animation_event_handler)recorded_animation_on_stance,
    (animation_event_handler)recorded_animation_on_aiming_mode,
    (animation_event_handler)recorded_animation_on_control_flags,
    (animation_event_handler)recorded_animation_on_primary_weapon,
    (animation_event_handler)recorded_animation_on_movement,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_byte_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    recorded_animation_on_short_turn,
    (animation_event_handler)recorded_animation_on_secondary_weapon
};

void recorded_animation_read_unit_control(playback_unit_control_view *control,
    byte const **cursor, byte version);

// Reads the initial controls and three pairs of angles. version selects the layout of the controls
// independently of the recording's event format.
// @retail 0x29f080
void __stdcall recorded_animation_read_initial_state(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, byte const **cursor, byte version)
{
    recorded_animation_read_unit_control(control, cursor, version);
    *controller = *(s_recorded_animation_directions const *)*cursor;
    *cursor += sizeof(s_recorded_animation_directions);
}

// Applies due events and subtracts their delays from the remaining ticks.
// The cursor stays on the end marker. The result is false only
// when the remaining ticks equal the marker's delay. A larger value returns true.
// @retail 0x29f0c0
bool __stdcall recorded_animation_apply_due_events(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, long *remaining_ticks, byte const **cursor)
{
    s_recorded_animation_event_header const *header;
    unsigned short ticks;
    for (;;)
    {
        header = (s_recorded_animation_event_header const *)*cursor;
        unsigned short header_size;
        switch (header->type_and_time & 3)
        {
        case 0:
            ticks = 0;
            header_size = 1;
            break;
        case 1:
            ticks = 1;
            header_size = 1;
            break;
        case 2:
            ticks = (*cursor)[1];
            header_size = 2;
            break;
        case 3:
            ticks = *(unsigned short const *)(*cursor + 1);
            header_size = 3;
            break;
        default:
            __assume(0);
        }
        if (*remaining_ticks < ticks || (header->type_and_time >> 2) == 1)
            break;
        *cursor += header_size;
        animation_event_handler handler = g_recorded_animation_event_handlers_table[header->type_and_time >> 2];
        if (handler)
            handler(controller, control, header, cursor);
        *remaining_ticks -= ticks;
    }
    if ((header->type_and_time >> 2) == 1 && *remaining_ticks == ticks)
        return false;
    return true;
}

// The two functions for the current format, version 4. g_recorded_animation_legacy_version has those for the
// older versions.
extern s_recorded_animation_version const g_recorded_animation_current_version =
{
    recorded_animation_read_initial_state,
    recorded_animation_apply_due_events
};
