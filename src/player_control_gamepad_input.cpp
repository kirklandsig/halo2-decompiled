// @flags /O2 /Ob1 /arch:SSE /Gr
/* Converts gamepad input into movement, view changes and action requests for one local player per frame. */

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "quaternion_and_segment_math.h"
#include "vector_magnitudes.h"
#include "slot_handler.h"
#include "unit_weapon_views.h"
#include "normalize3d.h"
#include "object_tag_definitions.h"
#include "units.h"
#include <math.h>
#include <string.h>

struct s_aim_target
{
    long object_index;
    long marker_index;
    long player_index;
    byte field_c[0xc];
    short flags;
    byte field_1a[2];
    real primary_score;
    real secondary_score;
};

/* Trigger pressures range from 0 to 1. View changes are in radians. */
struct s_player_input_sample
{
    real movement; /* Positive values move the player forward. */
    real move_left;
    real main_fire_pressure;
    real offhand_fire_pressure;
    real yaw_delta;
    real pitch_delta;
    dword action_buttons;
    /* Bits 0 and 1 request the next weapon and grenade. Bits 2 and 3 record a zoom press and hold.
       Bits 4 and 5 mean confirm and cancel. Bit 6 tracks the button that lowers the weapon. */
    dword request_flags;
    /* Bits 0 and 4 stay set while the respective interaction buttons are down. Bits 1 and 5 mark
       hold times at or above the threshold. Bit 8 marks a new confirm press. */
    word interaction_flags;
    byte field_22[2];
    real uninverted_pitch;
    s_aim_target aim_target;
};
struct s_player_control_input_context
{
    s_input_state *gamepad;
    byte *field_4;
};

/* After input_apply_layouts maps the player's buttons and sticks, button indices refer to actions.
   Actions 0 and 1 are jump and next grenade. Actions 2 and 3 are the two interactions. Actions 4 through 7
   are melee, light, grenade and fire. Actions 8 through 11 are start, back, crouch and zoom.
   Actions 14 and 15 are confirm and cancel. */
struct s_player_control_gamepad_state
{
    byte button_frame_count[0x10];
    word button_hold_time[0x10]; /* Hold times are in milliseconds. */
    real left_trigger_pressure;
    real right_trigger_pressure;
    real move_forward;
    real move_left;
    real look_yaw;
    real look_pitch;
    real uninverted_pitch;
    byte dual_fire_button_index;
    byte b_button_action_index;
    bool are_triggers_swapped;
    byte field_4f;
};

/* Each local player occupies 0x94 bytes in g_player_control_globals starting at offset 0x14. */
struct s_player_control_input_state
{
    long unit_index;
    byte field_4[8];
    word blocked_buttons;
    word blocked_until_release;
    byte field_10[0x2e - 0x10];
    short desired_zoom_level;
    byte field_30[4];
    vector3f carrier_forward;
    long carrier_object_index;
    byte field_44[0x68 - 0x44];
    bool has_aim_assist;
    byte field_69[0x78 - 0x69];
    real yaw_hold_time;
    real pitch_hold_time;
    byte field_80[8];
    byte is_crouch_held;
    byte field_89[5];
    byte is_weapon_switch_held;
    byte is_switch_blocked;
    byte is_dual_fire_held;
    byte field_91[2];
    byte is_jump_blocked;
};
struct s_small_index;
struct s_havok_component;
struct s_cutscene_globals;
struct s_player_action;
struct s_player_action_triggers;
extern s_cutscene_globals *g_cutscene_globals;
extern byte g_input_gamepad_globals[];
real magnitude3d(vector3f const *vector);
real player_control_sample_response_curve(short count, real const *values, real t);
real unit_zoom_level_scale(long unit_index, short zoom_level);
short havok_component_main_body_index(s_small_index const *data);
bool biped_is_airborne(long object_index);
bool weapon_can_zoom(long weapon_index);
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);
void __stdcall player_find_aim_target(long user_index, s_aim_target *aim_target, vector3f *turn_rates);
void player_control_update_action_flags(s_player_action *action, s_player_action_triggers const *triggers);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))
__forceinline byte *player_control_lookup_object_record(long object_index)
{
    return *(byte **)(g_object_headers->data + (object_index & 0xffff) * 12 + 8);
}
__forceinline bool player_control_is_biped(long object_index)
{
    return object_index != NONE && ((1 << g_object_headers->data[(object_index & 0xffff) * 12 + 3]) & 1);
}
__forceinline void player_control_reset_aim_target(s_aim_target *target)
{
    target->primary_score = 0.0f;
    target->secondary_score = 0.0f;
    target->object_index = NONE;
    target->marker_index = NONE;
    target->player_index = NONE;
    target->flags = 0;
}

/* Turn rates and carrier angles share storage to match the original's code. */
union s_player_control_angle_pair
{
    real turn_rates[2];
    vector2f angles;
};

/* Holding a stick axis at or beyond the threshold speeds up the turn. The two ramp values give the
   time in seconds to reach full speed and the final speed multiplier. */
static __forceinline void player_control_ramp_turn_rate(real *turn, real *hold_time, real stick, real const *threshold, real const *ramp, real dt)
{
    if (fabs(stick) >= *threshold)
    {
        real fraction = PIN(*hold_time / ramp[0], 0.0f, 1.0f);
        real scale = (ramp[1] - 1.0f) * fraction + 1.0f;
        *turn *= scale;
        *hold_time += dt;
    }
    else *hold_time = 0.0f;
}

// Samples the gamepad for player_control_build_action. The seat, vehicle speed, zoom, stun, aim assist
// and carrier rotation affect the view. frame_seconds measures real time and elapsed_seconds measures
// game time. Without a gamepad the sample starts clear and still passes through the action filters.
// @retail 0x185be0
void __stdcall player_control_read_gamepad(long controller_index, long user_index, real frame_seconds, real elapsed_seconds, s_player_control_input_context *input_context, s_player_input_sample *input_sample)
{
    byte *control_settings = *(byte **)((byte *)g_globals_tag + 0xf4);
    s_player_control_input_state *control_state = (s_player_control_input_state *)((byte *)g_player_control_globals + 0x14) + user_index;
    s_player_control_gamepad_state mapped_input;
    memset(&mapped_input, 0, sizeof(mapped_input));
    memset(input_sample, 0, sizeof(*input_sample));
    s_aim_target *aim = &input_sample->aim_target;
    player_control_reset_aim_target(aim);
    if (controller_index != NONE && g_input_globals.gamepads[(short)controller_index])
    {
        s_input_state *gamepad = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[(short)controller_index];
        input_context->gamepad = gamepad;
        byte button_frames[16];
        word button_times[16];
        memset(button_frames, 0, sizeof(button_frames));
        memset(button_times, 0, sizeof(button_times));
        s_player_control_gamepad_state const *state = &((s_player_control_gamepad_state *)(g_input_gamepad_globals + 0x70))[controller_index];
        mapped_input = *state;
        /* Full stick deflection gives these rates in radians per second unless a seat overrides them. */
        s_player_control_angle_pair base_turn_rates;
        base_turn_rates.turn_rates[0] = *(real *)(g_input_gamepad_globals + controller_index * 0x1c) * 0.01745329238474369f;
        base_turn_rates.turn_rates[1] = *(real *)(g_input_gamepad_globals + controller_index * 0x1c + 4) * 0.01745329238474369f;
        long controlled_unit_index = control_state->unit_index;
        if (controlled_unit_index != NONE)
        {
            /* Here pitch_magnitude points to the unit and yaw_magnitude holds its parent index. */
            byte *pitch_magnitude = player_control_lookup_object_record(controlled_unit_index);
            long yaw_magnitude = *(long *)(pitch_magnitude + 0x14);
            if (yaw_magnitude != NONE)
            {
                if (*(short *)(pitch_magnitude + 0x1fc) != NONE)
                {
                    byte *stick_yaw = player_control_lookup_object_record(yaw_magnitude);
                    /* Here stick_yaw points to the vehicle and turn_profile points to its seat definition.
                       turn_response spans the seat's speed range. yaw_rate is the blend fraction. */
                    s_unit_seat_definition *turn_profile = (s_unit_seat_definition *)((s_unit_definition *)g_tag_instances[*(long *)stick_yaw & 0xffff].data)->unit.seats.address + *(short *)(pitch_magnitude + 0x1fc);
                    real minimum_speed = turn_profile->blend_speed_lower;
                    real turn_response = turn_profile->blend_speed_upper - minimum_speed;
                    real yaw_rate = 0.0f;
                    if (turn_response > 0.0f)
                    {
                        yaw_rate = (magnitude3d((vector3f *)(stick_yaw + 0x88)) - minimum_speed) / turn_response;
                        yaw_rate = PIN(yaw_rate, 0.0f, 1.0f);
                    }
                    if (turn_profile->blend_power != 0.0f)
                        yaw_rate = (real)pow(yaw_rate, turn_profile->blend_power);
                    if (turn_profile->blend_yaw_lower > 0.0f || turn_profile->blend_yaw_upper > 0.0f)
                        base_turn_rates.turn_rates[0] = ((turn_profile->blend_yaw_upper - turn_profile->blend_yaw_lower) * yaw_rate + turn_profile->blend_yaw_lower) * 0.01745329238474369f;
                    if (turn_profile->blend_pitch_lower > 0.0f || turn_profile->blend_pitch_upper > 0.0f)
                        base_turn_rates.turn_rates[1] = ((turn_profile->blend_pitch_upper - turn_profile->blend_pitch_lower) * yaw_rate + turn_profile->blend_pitch_lower) * 0.01745329238474369f;
                }
            }
        }
        input_sample->movement = mapped_input.move_forward;
        input_sample->move_left = mapped_input.move_left;
        if (!(g_player_control_globals->look_restrictions & 1) && (!g_game_time_globals->active || !g_game_time_globals->is_paused))
        {
            /* Scale diagonal input so a full diagonal reaches full deflection on both axes.
               turn_profile holds the resulting yaw and pitch rates. */
            real pitch_magnitude = (real)fabs(mapped_input.look_pitch);
            real yaw_magnitude = (real)fabs(mapped_input.look_yaw);
            real diagonal_scale;
            if (pitch_magnitude > 0.1f && yaw_magnitude > 0.1f)
            {
                if (pitch_magnitude > yaw_magnitude) { yaw_magnitude /= pitch_magnitude; pitch_magnitude = 1.0f; }
                else { pitch_magnitude /= yaw_magnitude; yaw_magnitude = 1.0f; }
                diagonal_scale = (real)sqrt(yaw_magnitude * yaw_magnitude + pitch_magnitude * pitch_magnitude);
            }
            else diagonal_scale = 1.0f;
            real stick_yaw = PIN(diagonal_scale * mapped_input.look_yaw, -1.0f, 1.0f);
            real stick_pitch = PIN(diagonal_scale * mapped_input.look_pitch, -1.0f, 1.0f);
            s_player_control_angle_pair turn_profile;
            turn_profile.turn_rates[0] = player_control_sample_response_curve(*(short *)(control_settings + 0x74), *(real **)(control_settings + 0x78), stick_yaw) * base_turn_rates.turn_rates[0];
            turn_profile.turn_rates[1] = player_control_sample_response_curve(*(short *)(control_settings + 0x74), *(real **)(control_settings + 0x78), stick_pitch) * base_turn_rates.turn_rates[1];
            player_control_ramp_turn_rate(&turn_profile.turn_rates[0], &control_state->yaw_hold_time, stick_yaw, (real *)(control_settings + 0x48), (real *)(control_settings + 0x4c), frame_seconds);
            player_control_ramp_turn_rate(&turn_profile.turn_rates[1], &control_state->pitch_hold_time, stick_pitch, (real *)(control_settings + 0x48), (real *)(control_settings + 0x54), frame_seconds);
            if (control_state->unit_index != NONE && control_state->desired_zoom_level != NONE)
            {
                real turn_response = 1.0f / unit_zoom_level_scale(control_state->unit_index, control_state->desired_zoom_level);
                turn_profile.turn_rates[0] *= turn_response;
                turn_profile.turn_rates[1] *= turn_response;
            }
            /* Stun slows the turn independently of zoom. */
            if (control_state->unit_index != NONE)
            {
                real turn_response = 1.0f - *(real *)(player_control_lookup_object_record(control_state->unit_index) + 0x2e4) *
                    *(real *)(*(byte **)((byte *)g_globals_tag + 0x134) + 0x7c);
                turn_profile.turn_rates[0] *= turn_response;
                turn_profile.turn_rates[1] *= turn_response;
            }
            /* turn_response now holds the target's relative yaw and pitch rates in i and j.
               Its k component gives the strength of aim assistance. */
            vector3f turn_response;
            player_find_aim_target(user_index, aim, &turn_response);
            control_state->has_aim_assist = turn_response.k > 0.0f;
            /* While either stick is active, aim assistance slows the player's turn and adds a share
               of the target's motion at the current game speed. */
            real yaw_rate;
            real pitch_rate;
            if (control_state->has_aim_assist && frame_seconds > 0.0f && (fabs(turn_profile.turn_rates[0]) > 0.0001f || fabs(turn_profile.turn_rates[1]) > 0.0001f ||
                fabs(input_sample->movement) > 0.0001f || fabs(input_sample->move_left) > 0.0001f))
            {
                real game_speed = elapsed_seconds / frame_seconds;
                real stick_weight = 1.0f - PIN(*(real *)control_settings, 0.0f, 1.0f) * turn_response.k;
                real tracking_weight = PIN(*(real *)(control_settings + 4), 0.0f, 1.0f) * turn_response.k;
                vector3f aim_turn_rates;
                vector3f_scale(&turn_response, game_speed, &aim_turn_rates);
                /* tracking_motion follows the target in yaw. */
                real tracking_motion = aim_turn_rates.i;
                real aim_pitch_rate = aim_turn_rates.j;
                tracking_motion = PIN(tracking_motion, -3.1415927410125732f, 3.1415927410125732f);
                aim_pitch_rate = PIN(aim_pitch_rate, -1.5707963705062866f, 1.5707963705062866f);
                yaw_rate = tracking_motion * tracking_weight + stick_weight * turn_profile.turn_rates[0];
                pitch_rate = aim_pitch_rate * tracking_weight + stick_weight * turn_profile.turn_rates[1];
            }
            else
            {
                pitch_rate = turn_profile.turn_rates[1];
                yaw_rate = turn_profile.turn_rates[0];
            }
            input_sample->yaw_delta = yaw_rate * frame_seconds;
            input_sample->pitch_delta = pitch_rate * frame_seconds;
            input_sample->uninverted_pitch = mapped_input.uninverted_pitch;
            if (control_state->unit_index != NONE)
            {
                s_object_header_view *header = object_header_get(control_state->unit_index);
                /* A biped turns with its carrier's main body. Here game_speed holds the carrier index. */
                if ((1 << header->type) & 1)
                {
                    long game_speed = *(long *)(header->object + 0x3e4);
                    if (game_speed != NONE)
                    {
                        /* stick_weight is the component index and tracking_weight points to the component. */
                        byte *const &parent = player_control_lookup_object_record(game_speed);
                        long stick_weight = *(long *)(parent + 0xb4);
                        if (stick_weight != NONE)
                        {
                            s_havok_component *tracking_weight = havok_component_get(stick_weight);
                            /* selected_index selects the main body. tracking_motion holds its transform. */
                            long selected_index = havok_component_main_body_index((s_small_index *)tracking_weight);
                            if (selected_index != NONE)
                            {
                                transform4x3f tracking_motion;
                                tracking_weight->rigid_body_matrix_get(selected_index, &tracking_motion);
                                turn_response = tracking_motion.forward;
                                if (game_speed == control_state->carrier_object_index)
                                {
                                    vector3f_get_yaw_and_pitch(&base_turn_rates.angles, &turn_response);
                                    vector3f_get_yaw_and_pitch(&turn_profile.angles, &control_state->carrier_forward);
                                    input_sample->yaw_delta += base_turn_rates.angles.i - turn_profile.angles.i;
                                    input_sample->pitch_delta += base_turn_rates.angles.j - turn_profile.angles.j;
                                }
                            }
                        }
                        /* Without a valid body, the aim data remains in turn_response. */
                        control_state->carrier_forward = turn_response;
                    }
                    control_state->carrier_object_index = game_speed;
                }
            }
        }
        else
        {
            input_sample->yaw_delta = 0.0f;
            input_sample->pitch_delta = 0.0f;
            input_sample->uninverted_pitch = 0.0f;
        }
        /* Here pitch_magnitude masks buttons that unblock on release. yaw_magnitude indexes them.
           Buttons that remain blocked count as unpressed. */
        word pitch_magnitude = control_state->blocked_until_release & control_state->blocked_buttons;
        if (pitch_magnitude)
        {
            for (long yaw_magnitude = 0; yaw_magnitude < 16; ++yaw_magnitude)
            {
                if ((pitch_magnitude & (1 << yaw_magnitude)) && !mapped_input.button_frame_count[yaw_magnitude])
                {
                    control_state->blocked_buttons &= ~(1 << yaw_magnitude);
                    control_state->blocked_until_release &= ~(1 << yaw_magnitude);
                }
            }
        }
        for (long selected_index = 0; selected_index < 16; selected_index++)
        {
            if (!(control_state->blocked_buttons & (1 << selected_index)))
            {
                button_frames[selected_index] = mapped_input.button_frame_count[selected_index];
                button_times[selected_index] = mapped_input.button_hold_time[selected_index];
            }
        }
        /* Here yaw_magnitude indicates an airborne biped. On the ground a crouch can start only
           with the movement stick less than halfway out. */
        bool yaw_magnitude = player_control_is_biped(control_state->unit_index) && biped_is_airborne(control_state->unit_index);
        if (button_frames[10] == 1)
        {
            if (yaw_magnitude || input_sample->move_left * input_sample->move_left + input_sample->movement * input_sample->movement < 0.25f) control_state->is_crouch_held = 1;
        }
        else if (!button_frames[10]) control_state->is_crouch_held = 0;
        SET_FLAG(input_sample->action_buttons, 0, control_state->is_crouch_held != 0);
        /* diagonal_scale now records a new zoom request and stick_yaw holds the weapon index.
           A trigger past halfway blocks the first zoom level. So does a look stick past 80 percent
           with a weapon that cannot zoom. */
        bool diagonal_scale = button_frames[11] == 1;
        if (diagonal_scale && control_state->desired_zoom_level == NONE && input_context->gamepad)
        {
            long stick_yaw;
            if (control_state->unit_index != NONE) stick_yaw = unit_get_current_weapon(control_state->unit_index);
            else stick_yaw = NONE;
            if (input_context->gamepad->analog_buttons[6] > 0x7f || input_context->gamepad->analog_buttons[7] > 0x7f) diagonal_scale = false;
            if (stick_yaw != NONE && !weapon_can_zoom(stick_yaw) && (mapped_input.look_pitch * mapped_input.look_pitch) + mapped_input.look_yaw * mapped_input.look_yaw > 0.64000004529953f) diagonal_scale = false;
        }
        SET_FLAG(input_sample->request_flags, 2, diagonal_scale);
        SET_FLAG(input_sample->request_flags, 3, button_frames[11] != 0);
        if (mapped_input.are_triggers_swapped)
        {
            input_sample->main_fire_pressure = mapped_input.left_trigger_pressure;
            input_sample->offhand_fire_pressure = mapped_input.right_trigger_pressure;
        }
        else
        {
            input_sample->main_fire_pressure = mapped_input.right_trigger_pressure;
            input_sample->offhand_fire_pressure = mapped_input.left_trigger_pressure;
        }
        /* stick_yaw saves the second trigger's frame count for offhand fire. With two weapons,
           clearing the count through stick_pitch suppresses the trigger's usual action. If one hand
           empties while the trigger is down, both counts stay zero until release. */
        long stick_yaw = button_frames[mapped_input.dual_fire_button_index];
        byte *stick_pitch = &button_frames[mapped_input.dual_fire_button_index];
        if (control_state->unit_index != NONE && *(char *)(player_control_lookup_object_record(control_state->unit_index) + 0x212) != NONE && *(char *)(player_control_lookup_object_record(control_state->unit_index) + 0x213) != NONE)
        {
            *stick_pitch = 0;
            control_state->is_dual_fire_held = stick_yaw > 0;
        }
        else if (control_state->is_dual_fire_held)
        {
            if (stick_yaw > 0) { stick_yaw = 0; *stick_pitch = 0; }
            else control_state->is_dual_fire_held = 0;
        }
        SET_FLAG(input_sample->action_buttons, 16, button_frames[7] != 0);
        SET_FLAG(input_sample->action_buttons, 21, stick_yaw != 0);
        SET_FLAG(input_sample->action_buttons, 17, stick_yaw != 0);
        if (g_current_game_options->state != 2) SET_FLAG(input_sample->action_buttons, 29, button_frames[mapped_input.b_button_action_index] != 0);
        SET_FLAG(input_sample->action_buttons, 11, stick_yaw != 0);
        SET_FLAG(input_sample->action_buttons, 14, stick_yaw != 0);
        SET_FLAG(input_sample->action_buttons, 26, button_frames[6] != 0);
        SET_FLAG(input_sample->action_buttons, 7, button_frames[12] != 0);
        SET_FLAG(input_sample->action_buttons, 8, button_frames[13] != 0);
        SET_FLAG(input_sample->action_buttons, 2, button_frames[5] != 0);
        SET_FLAG(input_sample->action_buttons, 20, button_frames[5] != 0);
        SET_FLAG(input_sample->action_buttons, 25, button_frames[5] != 0);
        /* If cutscene byte 5 is set while jump is down, even a held jump is blocked until release. */
        control_state->is_jump_blocked = (button_frames[0] && ((g_cutscene_globals && ((byte *)g_cutscene_globals)[5]) || control_state->is_jump_blocked)) ? 1 : 0;
        SET_FLAG(input_sample->action_buttons, 1, button_frames[0] && !control_state->is_jump_blocked);
        SET_FLAG(input_sample->action_buttons, 4, button_frames[4] != 0);
        SET_FLAG(input_sample->action_buttons, 5, button_frames[4] != 0);
        SET_FLAG(input_sample->action_buttons, 6, button_frames[7] != 0);
        SET_FLAG(input_sample->request_flags, 1, button_frames[1] == 1);
        SET_FLAG(input_sample->request_flags, 4, button_frames[14] != 0);
        SET_FLAG(input_sample->request_flags, 5, button_frames[15] != 0);
        SET_FLAG(input_sample->interaction_flags, 8, button_frames[14] == 1);
        /* minimum_speed now points to the unmapped gamepad for the weapon toggle.
           The repeated lookup matches the original's code. */
        s_input_state *minimum_speed = NULL;
        if (g_input_globals.gamepads[(short)controller_index]) minimum_speed = g_input_globals.suppressed ? &g_input_globals.suppressed_gamepad_state : &g_input_globals.gamepad_states[(short)controller_index];
        if (minimum_speed && minimum_speed->button_frames_down[1]) input_sample->request_flags |= 0x40;
        /* turn_response now gives the hold threshold for both interactions in milliseconds. */
        long turn_response = real_truncate(*(real *)(*(byte **)((byte *)g_globals_tag + 0xf4) + 0x7c) * 1000.0f);
        SET_FLAG(input_sample->interaction_flags, 0, button_frames[2] > 0);
        SET_FLAG(input_sample->interaction_flags, 1, button_times[2] >= turn_response);
        SET_FLAG(input_sample->interaction_flags, 4, button_frames[3] > 0);
        SET_FLAG(input_sample->interaction_flags, 5, button_times[3] >= turn_response);
        /* Release requests a weapon switch unless player_reset_weapon_selection has blocked it. */
        if (button_frames[3] > 0) control_state->is_weapon_switch_held = 1;
        else
        {
            if (control_state->is_weapon_switch_held && !control_state->is_switch_blocked) input_sample->request_flags |= 1;
            control_state->is_weapon_switch_held = 0;
            control_state->is_switch_blocked = 0;
        }
    }
    player_control_update_action_flags((s_player_action *)input_sample, (s_player_action_triggers *)&mapped_input);
}
