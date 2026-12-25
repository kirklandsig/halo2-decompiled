// @flags /O2 /Oi /arch:SSE /Gr
/* Maps each gamepad's button hold times, trigger pressures and stick positions to player actions.
   Each local player can choose a layout and invert vertical aim for all play or just for flight. */

#include "base_definitions.h"
#include "globals.h"
#include <math.h>
#include "input_gamepad_mapping.h"
#include "input_gamepad_preferences.h"

struct s_gamepad_preferences
{
    real look_sensitivity_horizontal;
    real look_sensitivity_vertical;
    char button_map[16];
    short stick_layout;
    bool is_look_inverted;
    bool is_flight_look_inverted;
};

struct s_mapped_gamepad_state
{
    byte button_frames_down[16];
    word button_msec_down[16];
    real left_trigger;
    real right_trigger;
    real move_forward;
    real move_left;
    real look_yaw;
    real look_pitch;
    real uninverted_look_pitch;
    byte dual_fire_button_index;
    byte b_button_action_index;
    bool are_triggers_swapped;
    byte field_4f;
};

/* The signs of x and y select a quadrant's diagonal angle in radians. */
PRIVATE real const g_input_stick_diagonal_angle_table[4] =
{
    0.7853981852531433f, 2.356194496154785f,
    -0.7853981852531433f, -2.356194496154785f
};

/* Each stick axis spans -1 to 1. The step is 1/32767 per count after dead zone correction,
   before the direction adjustment for diagonal travel. */
PRIVATE real const k_stick_limit = 1.0f;

/* The PC version uses a literal numerator so the step can be computed at compile time. */
#if GAME_BUILD
PRIVATE real const k_stick_step = 1.0f / 32767.0f;
#else
PRIVATE real const k_stick_step = k_stick_limit / 32767.0f;
#endif

PRIVATE __forceinline real input_clamp_stick_axis(real value)
{
    return value < -k_stick_limit ? -k_stick_limit : (value > k_stick_limit ? k_stick_limit : value);
}

/* Each connected pad maps its buttons and sticks to actions using the layout for its slot.
   While input is suppressed, all connected pads use the same blank sample. */
// @retail 0x217c40 standard
void input_apply_layouts(void)
{
    long pad_index = 0;
    while (pad_index != NONE)
    {
        s_input_state *sample = NULL;
        if (g_input_globals.gamepads[(short)pad_index])
            sample = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[(short)pad_index];
        if (sample)
        {
            point2f first_axes;
            point2f second_axes;
            s_mapped_gamepad_state *mapped = &((s_mapped_gamepad_state *)(g_input_gamepad_globals + 0x70))[pad_index];
            s_gamepad_preferences *settings = &((s_gamepad_preferences *)g_input_gamepad_globals)[pad_index];
            /* Dividing by the larger absolute direction component maps the circle of full
               stick travel to a square. A diagonal can then reach full strength on both axes. */
            real first_angle = (real)atan2((real)sample->thumbsticks[1], (real)sample->thumbsticks[0]);
            real left_abs_sin = (real)fabs(sin(first_angle));
            real left_abs_cos = (real)fabs(cos(first_angle));
            real axis_scale = k_stick_limit / (left_abs_sin > left_abs_cos ? left_abs_sin : left_abs_cos);
            first_axes.x = input_clamp_stick_axis(((real)sample->thumbsticks[0] * axis_scale) * k_stick_step);
            first_axes.y = input_clamp_stick_axis(((real)sample->thumbsticks[1] * axis_scale) * k_stick_step);
            real second_angle = (real)atan2((real)sample->thumbsticks[3], (real)sample->thumbsticks[2]);
            real right_abs_sin = (real)fabs(sin(second_angle));
            real right_abs_cos = (real)fabs(cos(second_angle));
            axis_scale = k_stick_limit / (right_abs_sin > right_abs_cos ? right_abs_sin : right_abs_cos);
            second_axes.x = input_clamp_stick_axis(((real)sample->thumbsticks[2] * axis_scale) * k_stick_step);
            second_axes.y = input_clamp_stick_axis(((real)sample->thumbsticks[3] * axis_scale) * k_stick_step);
            /* Each action takes its frame count and hold time from the same physical button. */
            for (long action_index = 0; action_index < 16; action_index++)
            {
                long button_index = (byte)settings->button_map[action_index];
                mapped->button_frames_down[action_index] = sample->values[button_index];
                mapped->button_msec_down[action_index] = *(word *)((byte *)sample + button_index * 2 + 0x20);
            }
            mapped->left_trigger = sample->analog_buttons[6] * 0.003921568859368563f;
            mapped->right_trigger = sample->analog_buttons[7] * 0.003921568859368563f;
            /* Buttons 6 and 7 are the left and right triggers. If action 7 uses the left
               trigger, the right trigger fires the other weapon. */
            mapped->are_triggers_swapped = false;
            long dual_fire_trigger = 6;
            if (settings->button_map[7] == 6)
            {
                dual_fire_trigger = 7;
                mapped->are_triggers_swapped = true;
            }
            mapped->dual_fire_button_index = 6;
            for (long trigger_action = 0; trigger_action < 16; trigger_action++)
            {
                if ((byte)settings->button_map[trigger_action] == dual_fire_trigger)
                {
                    mapped->dual_fire_button_index = (byte)trigger_action;
                    break;
                }
            }
            mapped->b_button_action_index = 4;
            for (long b_action = 0; b_action < 16; b_action++)
            {
                if (settings->button_map[b_action] == 1)
                {
                    mapped->b_button_action_index = (byte)b_action;
                    break;
                }
            }
            /* Layouts 2 and 3 mix movement and aim on each stick. They suppress the weaker
               axis outside 35 degrees of a diagonal on the left and 10 degrees on the right.
               Both sticks use the same slope inside their respective angles. */
            short layout = settings->stick_layout;
            if (layout == 2 || layout == 3)
            {
                short first_quadrant = (first_axes.x < 0.0f ? 1 : 0) | (first_axes.y < 0.0f ? 2 : 0);
                short second_quadrant = (second_axes.x < 0.0f ? 1 : 0) | (second_axes.y < 0.0f ? 2 : 0);
                real first_offset = first_angle - g_input_stick_diagonal_angle_table[first_quadrant];
                real second_offset = second_angle - g_input_stick_diagonal_angle_table[second_quadrant];
                real first_magnitude = (real)sqrt(first_axes.y * first_axes.y + first_axes.x * first_axes.x);
                real second_magnitude = (real)sqrt(second_axes.y * second_axes.y + second_axes.x * second_axes.x);
                if ((real)fabs(first_offset) < 0.6108652353286743f)
                {
                    real first_absolute_angle = (real)fabs(first_angle);
                    if (first_absolute_angle < 0.7853981852531433f || first_absolute_angle > 2.356194496154785f)
                    {
                        first_axes.x = (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
                        first_axes.y = (k_stick_limit - (real)fabs(first_offset) * 1.6370222568511963f) * (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
                    }
                    else
                    {
                        first_axes.y = (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
                        first_axes.x = (k_stick_limit - (real)fabs(first_offset) * 1.6370222568511963f) * (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
                    }
                }
                else if (fabs(first_axes.x) > fabs(first_axes.y))
                {
                    first_axes.x = (first_axes.x < 0.0f ? -1 : 1) * first_magnitude;
                    first_axes.y = 0.0f;
                }
                else
                {
                    first_axes.y = (first_axes.y < 0.0f ? -1 : 1) * first_magnitude;
                    first_axes.x = 0.0f;
                }
                first_axes.x = input_clamp_stick_axis(first_axes.x);
                first_axes.y = input_clamp_stick_axis(first_axes.y);
                if ((real)fabs(second_offset) < 0.1745329201221466f)
                {
                    real second_absolute_angle = (real)fabs(second_angle);
                    if (second_absolute_angle < 0.7853981852531433f || second_absolute_angle > 2.356194496154785f)
                    {
                        second_axes.x = (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
                        second_axes.y = (k_stick_limit - (real)fabs(second_offset) * 1.6370222568511963f) * (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
                    }
                    else
                    {
                        second_axes.y = (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
                        second_axes.x = (k_stick_limit - (real)fabs(second_offset) * 1.6370222568511963f) * (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
                    }
                }
                else if (fabs(second_axes.x) > fabs(second_axes.y))
                {
                    second_axes.x = (second_axes.x < 0.0f ? -1 : 1) * second_magnitude;
                    second_axes.y = 0.0f;
                }
                else
                {
                    second_axes.y = (second_axes.y < 0.0f ? -1 : 1) * second_magnitude;
                    second_axes.x = 0.0f;
                }
                second_axes.x = input_clamp_stick_axis(second_axes.x);
                second_axes.y = input_clamp_stick_axis(second_axes.y);
            }
            bool invert_pitch = settings->is_look_inverted;
            if (!invert_pitch && settings->is_flight_look_inverted)
                invert_pitch = input_is_using_flight_controls(pad_index);
            switch (layout)
            {
            case 0:
                mapped->move_left = 0.0f - first_axes.x;
                mapped->move_forward = first_axes.y;
                mapped->look_yaw = 0.0f - second_axes.x;
                mapped->uninverted_look_pitch = second_axes.y;
                mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * second_axes.y;
                break;
            case 1:
                mapped->look_yaw = 0.0f - first_axes.x;
                mapped->uninverted_look_pitch = first_axes.y;
                mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * first_axes.y;
                mapped->move_left = 0.0f - second_axes.x;
                mapped->move_forward = second_axes.y;
                break;
            case 2:
                mapped->look_yaw = 0.0f - first_axes.x;
                mapped->move_forward = first_axes.y;
                mapped->move_left = 0.0f - second_axes.x;
                mapped->uninverted_look_pitch = second_axes.y;
                mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * second_axes.y;
                break;
            case 3:
                mapped->move_left = 0.0f - first_axes.x;
                mapped->uninverted_look_pitch = first_axes.y;
                mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * first_axes.y;
                mapped->look_yaw = 0.0f - second_axes.x;
                mapped->move_forward = second_axes.y;
                break;
            default:
                mapped->move_left = 0.0f - first_axes.x;
                mapped->move_forward = first_axes.y;
                mapped->look_yaw = 0.0f - second_axes.x;
                mapped->uninverted_look_pitch = second_axes.y;
                mapped->look_pitch = (invert_pitch ? -k_stick_limit : k_stick_limit) * second_axes.y;
                break;
            }
            if (!(g_input_gamepad_globals + 0x1b4)[pad_index])
                (g_input_gamepad_globals + 0x1b4)[pad_index] = true;
        }
        else
            (g_input_gamepad_globals + 0x1b4)[pad_index] = false;
        long next = NONE;
        if (pad_index >= 0 && pad_index < 3)
            next = pad_index + 1;
        pad_index = next;
    }
}
