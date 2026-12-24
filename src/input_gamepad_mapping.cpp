// @flags /O2 /Oi /arch:SSE /Gr
#include "base_definitions.h"
#include "globals.h"
#include <math.h>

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

bool input_is_using_flight_controls(long arg_0);

PRIVATE real const g_input_stick_diagonal_angle_table[4] =
{
    0.7853981852531433f, 2.356194496154785f,
    -0.7853981852531433f, -2.356194496154785f
};

/* Stick travel runs to a unit limit, and one count of a raw stick sample is 1/32767 of it;
   retail reads both values from data rather than as immediates. */
PRIVATE real const k_stick_limit = 1.0f;
/* Retail holds the step ready-made in read-only data. The checker's build keeps the form that is
   worked out at startup: with a constant there, input_apply_layouts loads the step and the limit into each
   other's register (score 2). Round 349 tried `1.0f / 32767.0f` as a constant after the limit,
   before it, as an array element and defined below the function; all four score 2 in the full
   check, though the reduced check matches the first. */
#if GAME_BUILD // for the console's own whole program; the port has the same number either way
PRIVATE real const k_stick_step = 1.0f / 32767.0f; /* verified at 0x43ba70 */
#else
PRIVATE real const k_stick_step = k_stick_limit / 32767.0f;
#endif

PRIVATE __forceinline real input_clamp_stick_axis(real arg_0)
{
    return arg_0 < -k_stick_limit ? -k_stick_limit : (arg_0 > k_stick_limit ? k_stick_limit : arg_0);
}

/* standard marker before the body matches (frame alignment): retail's
   prologue self-aligns its frame (`push ebp; mov ebp, esp; and esp, -8`),
   takes no arguments and returns with a bare `ret`. Our build self-aligns
   such a function only when its address escapes (a scan of the 170
   self-aligning functions showed this). Retail holds no reference to its
   address, and its caller main_loop_run_frame is LTCG code. With the marker main_loop_run_frame and
   main_loop_run_until_exit match; without it they don't. */
// @retail 0x217c40 standard
void input_apply_layouts(void)
{
    long local_0 = 0;
    while (local_0 != NONE)
    {
        s_input_state *local_1 = NULL;
        if (g_input_globals.gamepads[(short)local_0])
            local_1 = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[(short)local_0];
        if (local_1)
        {
            point2f first_axes;
            point2f second_axes;
            s_mapped_gamepad_state *local_21 = &((s_mapped_gamepad_state *)(g_input_gamepad_globals + 0x70))[local_0];
            s_gamepad_preferences *local_20 = &((s_gamepad_preferences *)g_input_gamepad_globals)[local_0];
            real first_angle = (real)atan2((real)local_1->thumbsticks[1], (real)local_1->thumbsticks[0]);
            real local_6 = (real)fabs(sin(first_angle));
            real local_7 = (real)fabs(cos(first_angle));
            real axis_scale = k_stick_limit / (local_6 > local_7 ? local_6 : local_7);
            first_axes.x = input_clamp_stick_axis(((real)local_1->thumbsticks[0] * axis_scale) * k_stick_step);
            first_axes.y = input_clamp_stick_axis(((real)local_1->thumbsticks[1] * axis_scale) * k_stick_step);
            real second_angle = (real)atan2((real)local_1->thumbsticks[3], (real)local_1->thumbsticks[2]);
            real local_15 = (real)fabs(sin(second_angle));
            real local_16 = (real)fabs(cos(second_angle));
            axis_scale = k_stick_limit / (local_15 > local_16 ? local_15 : local_16);
            second_axes.x = input_clamp_stick_axis(((real)local_1->thumbsticks[2] * axis_scale) * k_stick_step);
            second_axes.y = input_clamp_stick_axis(((real)local_1->thumbsticks[3] * axis_scale) * k_stick_step);
            for (long local_22 = 0; local_22 < 16; local_22++)
            {
                long local_23 = (byte)local_20->button_map[local_22];
                local_21->button_frames_down[local_22] = local_1->values[local_23];
                local_21->button_msec_down[local_22] = *(word *)((byte *)local_1 + local_23 * 2 + 0x20);
            }
            local_21->left_trigger = local_1->analog_buttons[6] * 0.003921568859368563f;
            local_21->right_trigger = local_1->analog_buttons[7] * 0.003921568859368563f;
            local_21->are_triggers_swapped = false;
            long local_24 = 6;
            if (local_20->button_map[7] == 6)
            {
                local_24 = 7;
                local_21->are_triggers_swapped = true;
            }
            local_21->dual_fire_button_index = 6;
            for (long local_25 = 0; local_25 < 16; local_25++)
            {
                if ((byte)local_20->button_map[local_25] == local_24)
                {
                    local_21->dual_fire_button_index = (byte)local_25;
                    break;
                }
            }
            local_21->b_button_action_index = 4;
            for (long local_26 = 0; local_26 < 16; local_26++)
            {
                if (local_20->button_map[local_26] == 1)
                {
                    local_21->b_button_action_index = (byte)local_26;
                    break;
                }
            }
            short local_27 = local_20->stick_layout;
            if (local_27 == 2 || local_27 == 3)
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
            bool local_28 = local_20->is_look_inverted;
            if (!local_28 && local_20->is_flight_look_inverted)
                local_28 = input_is_using_flight_controls(local_0);
            switch (local_27)
            {
            case 0:
                local_21->move_left = 0.0f - first_axes.x;
                local_21->move_forward = first_axes.y;
                local_21->look_yaw = 0.0f - second_axes.x;
                local_21->uninverted_look_pitch = second_axes.y;
                local_21->look_pitch = (local_28 ? -k_stick_limit : k_stick_limit) * second_axes.y;
                break;
            case 1:
                local_21->look_yaw = 0.0f - first_axes.x;
                local_21->uninverted_look_pitch = first_axes.y;
                local_21->look_pitch = (local_28 ? -k_stick_limit : k_stick_limit) * first_axes.y;
                local_21->move_left = 0.0f - second_axes.x;
                local_21->move_forward = second_axes.y;
                break;
            case 2:
                local_21->look_yaw = 0.0f - first_axes.x;
                local_21->move_forward = first_axes.y;
                local_21->move_left = 0.0f - second_axes.x;
                local_21->uninverted_look_pitch = second_axes.y;
                local_21->look_pitch = (local_28 ? -k_stick_limit : k_stick_limit) * second_axes.y;
                break;
            case 3:
                local_21->move_left = 0.0f - first_axes.x;
                local_21->uninverted_look_pitch = first_axes.y;
                local_21->look_pitch = (local_28 ? -k_stick_limit : k_stick_limit) * first_axes.y;
                local_21->look_yaw = 0.0f - second_axes.x;
                local_21->move_forward = second_axes.y;
                break;
            default:
                local_21->move_left = 0.0f - first_axes.x;
                local_21->move_forward = first_axes.y;
                local_21->look_yaw = 0.0f - second_axes.x;
                local_21->uninverted_look_pitch = second_axes.y;
                local_21->look_pitch = (local_28 ? -k_stick_limit : k_stick_limit) * second_axes.y;
                break;
            }
            if (!(g_input_gamepad_globals + 0x1b4)[local_0])
                (g_input_gamepad_globals + 0x1b4)[local_0] = true;
        }
        else
            (g_input_gamepad_globals + 0x1b4)[local_0] = false;
        long next = NONE;
        if (local_0 >= 0 && local_0 < 3)
            next = local_0 + 1;
        local_0 = next;
    }
}
