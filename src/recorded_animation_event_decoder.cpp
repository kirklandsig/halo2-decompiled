// @flags /O2 /Ob1 /Gr /arch:SSE
/* RECORDED_ANIMATION_EVENT_DECODER.CPP: recorded input direction controllers.
   Existing field readers and recorded_animation_add_byte_angles remain in
   recorded_animation_control_fields.cpp with their upstream definitions. */

#include "base_definitions.h"
#include "unit_recording_playback.h"
#include "real_math_types.h"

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

// Adds signed 16-bit changes to yaw and pitch and wraps yaw when it passes either limit.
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

// The callback table stores four stack arguments for each event handler.
struct s_recorded_animation_directions
{
    s_recorded_animation_angles facing;
    s_recorded_animation_angles aiming;
    s_recorded_animation_angles looking;
};

struct playback_unit_control_view
{
    byte fields[0x28];
    vector3f facing;
    vector3f aiming;
    vector3f looking;
    byte fields4c[0x30];
};

struct s_recorded_animation_event_header
{
    byte type_and_time;
};

void recorded_animation_add_byte_angles(const char *data, short *controller);

// Applies byte deltas to the first selected direction and copies its angles and vector to the others.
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

// Applies 16-bit deltas to the first selected direction and copies its angles and vector to the others.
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

// Existing field readers retain their upstream declarations.
void __stdcall recorded_animation_on_stance(long a, byte *dest, long c, char **cursor);
void __stdcall recorded_animation_on_aiming_mode(long a, byte *dest, long c, char **cursor);
void __stdcall recorded_animation_on_control_flags(long a, byte *dest, long c, long **cursor);
void __stdcall recorded_animation_on_primary_weapon(long a, byte *dest, long c, byte **cursor);
void __stdcall recorded_animation_on_secondary_weapon(long a, byte *dest, long c, byte **cursor);
void __stdcall recorded_animation_on_movement(long a, byte *dest, long c, real **cursor);

typedef void (__stdcall *animation_event_handler)(s_recorded_animation_directions *,
    playback_unit_control_view *, s_recorded_animation_event_header const *, byte const **);

// Retail event dispatch table: type is the header's upper six bits.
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

// Reads the initial unit controls and the three pairs of direction angles from the current recording format.
// @retail 0x29f080
void __stdcall recorded_animation_read_initial_state(s_recorded_animation_directions *controller,
    playback_unit_control_view *control, byte const **cursor, byte version)
{
    recorded_animation_read_unit_control(control, cursor, version);
    *controller = *(s_recorded_animation_directions const *)*cursor;
    *cursor += sizeof(s_recorded_animation_directions);
}

// Applies due events, subtracts their delays and returns false at the exact tick of the end marker.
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

// Retail's current-format codec pair; the legacy pair starts at 0x46fd54.
extern s_recorded_animation_version const g_recorded_animation_current_version =
{
    recorded_animation_read_initial_state,
    recorded_animation_apply_due_events
};
