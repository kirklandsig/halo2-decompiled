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
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_aim_target
{
    long field_0;
    long field_4;
    long field_8;
    byte field_c[0xc];
    short field_18;
    byte field_1a[2];
    real field_1c;
    real field_20;
};
struct s_player_input_sample
{
    real field_0;
    real field_4;
    real field_8;
    real field_c;
    real field_10;
    real field_14;
    dword field_18;
    dword field_1c;
    word field_20;
    byte field_22[2];
    real field_24;
    s_aim_target field_28;
};
struct s_player_control_input_context
{
    s_input_state *field_0;
    byte *field_4;
};
struct s_player_control_gamepad_state
{
    byte field_0[0x10];
    word field_10[0x10];
    real field_30;
    real field_34;
    real field_38;
    real field_3c;
    real field_40;
    real field_44;
    real field_48;
    byte field_4c;
    byte field_4d;
    bool field_4e;
    byte field_4f;
};
struct s_player_control_input_state
{
    long field_0;
    byte field_4[8];
    word field_c;
    word field_e;
    byte field_10[0x2e - 0x10];
    short field_2e;
    byte field_30[4];
    vector3f field_34;
    long field_40;
    byte field_44[0x68 - 0x44];
    bool field_68;
    byte field_69[0x78 - 0x69];
    real field_78;
    real field_7c;
    byte field_80[8];
    byte field_88;
    byte field_89[5];
    byte field_8e;
    byte field_8f;
    byte field_90;
    byte field_91[2];
    byte field_93;
};
struct s_small_index;
struct s_havok_component;
struct s_cutscene_globals;
struct s_player_action;
struct s_player_action_triggers;
extern s_cutscene_globals *g_cutscene_globals;
extern byte g_input_gamepad_globals[];
real magnitude3d(vector3f const *arg_0);
real player_control_sample_response_curve(short arg_0, real const *arg_1, real arg_2);
real unit_zoom_level_scale(long arg_0, short arg_1);
short havok_component_main_body_index(s_small_index const *arg_0);
bool biped_is_airborne(long arg_0);
bool weapon_can_zoom(long arg_0);
vector2f *vector3f_get_yaw_and_pitch(vector2f *arg_0, vector3f const *arg_1);
void __stdcall player_find_aim_target(long arg_0, s_aim_target *arg_1, vector3f *arg_2);
void player_control_update_action_flags(s_player_action *arg_0, s_player_action_triggers const *arg_1);

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define PIN(value, minimum, maximum) ((value) < (minimum) ? (minimum) : ((value) > (maximum) ? (maximum) : (value)))
__forceinline byte *player_control_lookup_object_record(long arg_0)
{
    return *(byte **)(g_object_headers->data + (arg_0 & 0xffff) * 12 + 8);
}
__forceinline bool player_control_is_biped(long arg_0)
{
    return arg_0 != NONE && ((1 << g_object_headers->data[(arg_0 & 0xffff) * 12 + 3]) & 1);
}
__forceinline void player_control_reset_aim_target(s_aim_target *arg_0)
{
    arg_0->field_1c = 0.0f;
    arg_0->field_20 = 0.0f;
    arg_0->field_0 = NONE;
    arg_0->field_4 = NONE;
    arg_0->field_8 = NONE;
    arg_0->field_18 = 0;
}

union s_player_control_angle_pair
{
    real field_0[2];
    vector2f field_8;
};

/* scales one turn axis by how long its stick has been held past the threshold: the ramp is {time, maximum scale} */
static __forceinline void turn_hold_scale_185be0(real *turn, real *hold_time, real stick, real const *threshold, real const *ramp, real dt)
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

// Maps sticks, triggers and buttons to actions, adjusting look for seat speed, zoom and aim assistance.
// @retail 0x185be0
void __stdcall player_control_read_gamepad(long arg_0, long arg_1, real arg_2, real arg_3, s_player_control_input_context *arg_4, s_player_input_sample *arg_5)
{
    byte *local_0 = *(byte **)((byte *)g_globals_tag + 0xf4);
    s_player_control_input_state *local_1 = (s_player_control_input_state *)((byte *)g_player_control_globals + 0x14) + arg_1;
    s_player_control_gamepad_state local_2;
    memset(&local_2, 0, sizeof(local_2));
    memset(arg_5, 0, sizeof(*arg_5));
    s_aim_target *aim = &arg_5->field_28;
    player_control_reset_aim_target(aim);
    if (arg_0 != NONE && g_input_gamepad_handles[(short)arg_0])
    {
        s_input_state *gamepad = g_input_suppressed ? &g_input_suppressed_gamepad_state : &g_input_gamepad_states[(short)arg_0];
        arg_4->field_0 = gamepad;
        byte local_3[16];
        word local_4[16];
        memset(local_3, 0, sizeof(local_3));
        memset(local_4, 0, sizeof(local_4));
        s_player_control_gamepad_state const *state = &((s_player_control_gamepad_state *)(g_input_gamepad_globals + 0x70))[arg_0];
        local_2 = *state;
        s_player_control_angle_pair local_5;
        local_5.field_0[0] = *(real *)(g_input_gamepad_globals + arg_0 * 0x1c) * 0.01745329238474369f;
        local_5.field_0[1] = *(real *)(g_input_gamepad_globals + arg_0 * 0x1c + 4) * 0.01745329238474369f;
        long local_7 = local_1->field_0;
        if (local_7 != NONE)
        {
            byte *local_8 = player_control_lookup_object_record(local_7);
            long local_9 = *(long *)(local_8 + 0x14);
            if (local_9 != NONE)
            {
                if (*(short *)(local_8 + 0x1fc) != NONE)
                {
                    byte *local_11 = player_control_lookup_object_record(local_9);
                    s_unit_seat_definition *local_13 = (s_unit_seat_definition *)((s_unit_definition *)g_tag_instances[*(long *)local_11 & 0xffff].data)->unit.seats.address + *(short *)(local_8 + 0x1fc);
                    real local_14 = local_13->blend_speed_lower;
                    real local_15 = local_13->blend_speed_upper - local_14;
                    real local_16 = 0.0f;
                    if (local_15 > 0.0f)
                    {
                        local_16 = (magnitude3d((vector3f *)(local_11 + 0x88)) - local_14) / local_15;
                        local_16 = PIN(local_16, 0.0f, 1.0f);
                    }
                    if (local_13->blend_power != 0.0f)
                        local_16 = (real)pow(local_16, local_13->blend_power);
                    if (local_13->blend_yaw_lower > 0.0f || local_13->blend_yaw_upper > 0.0f)
                        local_5.field_0[0] = ((local_13->blend_yaw_upper - local_13->blend_yaw_lower) * local_16 + local_13->blend_yaw_lower) * 0.01745329238474369f;
                    if (local_13->blend_pitch_lower > 0.0f || local_13->blend_pitch_upper > 0.0f)
                        local_5.field_0[1] = ((local_13->blend_pitch_upper - local_13->blend_pitch_lower) * local_16 + local_13->blend_pitch_lower) * 0.01745329238474369f;
                }
            }
        }
        arg_5->field_0 = local_2.field_38;
        arg_5->field_4 = local_2.field_3c;
        if (!(g_player_control_globals->flags10 & 1) && (!g_game_time_globals->active || !g_game_time_globals->unknown01))
        {
            real local_8 = (real)fabs(local_2.field_44);
            real local_9 = (real)fabs(local_2.field_40);
            real local_10;
            if (local_8 > 0.1f && local_9 > 0.1f)
            {
                if (local_8 > local_9) { local_9 /= local_8; local_8 = 1.0f; }
                else { local_8 /= local_9; local_9 = 1.0f; }
                local_10 = (real)sqrt(local_9 * local_9 + local_8 * local_8);
            }
            else local_10 = 1.0f;
            real local_11 = PIN(local_10 * local_2.field_40, -1.0f, 1.0f);
            real local_12 = PIN(local_10 * local_2.field_44, -1.0f, 1.0f);
            s_player_control_angle_pair local_13;
            local_13.field_0[0] = player_control_sample_response_curve(*(short *)(local_0 + 0x74), *(real **)(local_0 + 0x78), local_11) * local_5.field_0[0];
            local_13.field_0[1] = player_control_sample_response_curve(*(short *)(local_0 + 0x74), *(real **)(local_0 + 0x78), local_12) * local_5.field_0[1];
            turn_hold_scale_185be0(&local_13.field_0[0], &local_1->field_78, local_11, (real *)(local_0 + 0x48), (real *)(local_0 + 0x4c), arg_2);
            turn_hold_scale_185be0(&local_13.field_0[1], &local_1->field_7c, local_12, (real *)(local_0 + 0x48), (real *)(local_0 + 0x54), arg_2);
            if (local_1->field_0 != NONE && local_1->field_2e != NONE)
            {
                real local_15 = 1.0f / unit_zoom_level_scale(local_1->field_0, local_1->field_2e);
                local_13.field_0[0] *= local_15;
                local_13.field_0[1] *= local_15;
            }
            if (local_1->field_0 != NONE)
            {
                real local_15 = 1.0f - *(real *)(player_control_lookup_object_record(local_1->field_0) + 0x2e4) *
                    *(real *)(*(byte **)((byte *)g_globals_tag + 0x134) + 0x7c);
                local_13.field_0[0] *= local_15;
                local_13.field_0[1] *= local_15;
            }
            vector3f local_15;
            player_find_aim_target(arg_1, aim, &local_15);
            local_1->field_68 = local_15.k > 0.0f;
            real local_16;
            real local_17;
            if (local_1->field_68 && arg_2 > 0.0f && (fabs(local_13.field_0[0]) > 0.0001f || fabs(local_13.field_0[1]) > 0.0001f ||
                fabs(arg_5->field_0) > 0.0001f || fabs(arg_5->field_4) > 0.0001f))
            {
                real local_18 = arg_3 / arg_2;
                real local_19 = 1.0f - PIN(*(real *)local_0, 0.0f, 1.0f) * local_15.k;
                real local_20 = PIN(*(real *)(local_0 + 4), 0.0f, 1.0f) * local_15.k;
                vector3f local_23;
                vector3f_scale(&local_15, local_18, &local_23);
                real local_21 = local_23.i;
                real local_22 = local_23.j;
                local_21 = PIN(local_21, -3.1415927410125732f, 3.1415927410125732f);
                local_22 = PIN(local_22, -1.5707963705062866f, 1.5707963705062866f);
                local_16 = local_21 * local_20 + local_19 * local_13.field_0[0];
                local_17 = local_22 * local_20 + local_19 * local_13.field_0[1];
            }
            else
            {
                local_17 = local_13.field_0[1];
                local_16 = local_13.field_0[0];
            }
            arg_5->field_10 = local_16 * arg_2;
            arg_5->field_14 = local_17 * arg_2;
            arg_5->field_24 = local_2.field_48;
            if (local_1->field_0 != NONE)
            {
                s_object_header_view *header = object_header_get(local_1->field_0);
                if ((1 << header->type) & 1)
                {
                    long local_18 = *(long *)(header->object + 0x3e4);
                    if (local_18 != NONE)
                    {
                        byte *const &parent = player_control_lookup_object_record(local_18);
                        long local_19 = *(long *)(parent + 0xb4);
                        if (local_19 != NONE)
                        {
                            s_havok_component *local_20 = havok_component_get(local_19);
                            long local_24 = havok_component_main_body_index((s_small_index *)local_20);
                            if (local_24 != NONE)
                            {
                                transform4x3f local_21;
                                local_20->rigid_body_matrix_get(local_24, &local_21);
                                local_15 = local_21.forward;
                                if (local_18 == local_1->field_40)
                                {
                                    vector3f_get_yaw_and_pitch(&local_5.field_8, &local_15);
                                    vector3f_get_yaw_and_pitch(&local_13.field_8, &local_1->field_34);
                                    arg_5->field_10 += local_5.field_8.i - local_13.field_8.i;
                                    arg_5->field_14 += local_5.field_8.j - local_13.field_8.j;
                                }
                            }
                        }
                        local_1->field_34 = local_15;
                    }
                    local_1->field_40 = local_18;
                }
            }
        }
        else
        {
            arg_5->field_10 = 0.0f;
            arg_5->field_14 = 0.0f;
            arg_5->field_24 = 0.0f;
        }
        word local_8 = local_1->field_e & local_1->field_c;
        if (local_8)
        {
            for (long local_9 = 0; local_9 < 16; ++local_9)
            {
                if ((local_8 & (1 << local_9)) && !local_2.field_0[local_9])
                {
                    local_1->field_c &= ~(1 << local_9);
                    local_1->field_e &= ~(1 << local_9);
                }
            }
        }
        for (long local_24 = 0; local_24 < 16; local_24++)
        {
            if (!(local_1->field_c & (1 << local_24)))
            {
                local_3[local_24] = local_2.field_0[local_24];
                local_4[local_24] = local_2.field_10[local_24];
            }
        }
        bool local_9 = player_control_is_biped(local_1->field_0) && biped_is_airborne(local_1->field_0);
        if (local_3[10] == 1)
        {
            if (local_9 || arg_5->field_4 * arg_5->field_4 + arg_5->field_0 * arg_5->field_0 < 0.25f) local_1->field_88 = 1;
        }
        else if (!local_3[10]) local_1->field_88 = 0;
        SET_FLAG(arg_5->field_18, 0, local_1->field_88 != 0);
        bool local_10 = local_3[11] == 1;
        if (local_10 && local_1->field_2e == NONE && arg_4->field_0)
        {
            long local_11;
            if (local_1->field_0 != NONE) local_11 = unit_get_current_weapon(local_1->field_0);
            else local_11 = NONE;
            if (arg_4->field_0->analog_buttons[6] > 0x7f || arg_4->field_0->analog_buttons[7] > 0x7f) local_10 = false;
            if (local_11 != NONE && !weapon_can_zoom(local_11) && (local_2.field_44 * local_2.field_44) + local_2.field_40 * local_2.field_40 > 0.64000004529953f) local_10 = false;
        }
        SET_FLAG(arg_5->field_1c, 2, local_10);
        SET_FLAG(arg_5->field_1c, 3, local_3[11] != 0);
        if (local_2.field_4e)
        {
            arg_5->field_8 = local_2.field_30;
            arg_5->field_c = local_2.field_34;
        }
        else
        {
            arg_5->field_8 = local_2.field_34;
            arg_5->field_c = local_2.field_30;
        }
        long local_11 = local_3[local_2.field_4c];
        byte *local_12 = &local_3[local_2.field_4c];
        if (local_1->field_0 != NONE && *(char *)(player_control_lookup_object_record(local_1->field_0) + 0x212) != NONE && *(char *)(player_control_lookup_object_record(local_1->field_0) + 0x213) != NONE)
        {
            *local_12 = 0;
            local_1->field_90 = local_11 > 0;
        }
        else if (local_1->field_90)
        {
            if (local_11 > 0) { local_11 = 0; *local_12 = 0; }
            else local_1->field_90 = 0;
        }
        SET_FLAG(arg_5->field_18, 16, local_3[7] != 0);
        SET_FLAG(arg_5->field_18, 21, local_11 != 0);
        SET_FLAG(arg_5->field_18, 17, local_11 != 0);
        if (g_current_game_options->state != 2) SET_FLAG(arg_5->field_18, 29, local_3[local_2.field_4d] != 0);
        SET_FLAG(arg_5->field_18, 11, local_11 != 0);
        SET_FLAG(arg_5->field_18, 14, local_11 != 0);
        SET_FLAG(arg_5->field_18, 26, local_3[6] != 0);
        SET_FLAG(arg_5->field_18, 7, local_3[12] != 0);
        SET_FLAG(arg_5->field_18, 8, local_3[13] != 0);
        SET_FLAG(arg_5->field_18, 2, local_3[5] != 0);
        SET_FLAG(arg_5->field_18, 20, local_3[5] != 0);
        SET_FLAG(arg_5->field_18, 25, local_3[5] != 0);
        local_1->field_93 = (local_3[0] && ((g_cutscene_globals && ((byte *)g_cutscene_globals)[5]) || local_1->field_93)) ? 1 : 0;
        SET_FLAG(arg_5->field_18, 1, local_3[0] && !local_1->field_93);
        SET_FLAG(arg_5->field_18, 4, local_3[4] != 0);
        SET_FLAG(arg_5->field_18, 5, local_3[4] != 0);
        SET_FLAG(arg_5->field_18, 6, local_3[7] != 0);
        SET_FLAG(arg_5->field_1c, 1, local_3[1] == 1);
        SET_FLAG(arg_5->field_1c, 4, local_3[14] != 0);
        SET_FLAG(arg_5->field_1c, 5, local_3[15] != 0);
        SET_FLAG(arg_5->field_20, 8, local_3[14] == 1);
        s_input_state *local_14 = NULL;
        if (g_input_gamepad_handles[(short)arg_0]) local_14 = g_input_suppressed ? &g_input_suppressed_gamepad_state : &g_input_gamepad_states[(short)arg_0];
        if (local_14 && local_14->button_frames_down[1]) arg_5->field_1c |= 0x40;
        long local_15 = real_truncate(*(real *)(*(byte **)((byte *)g_globals_tag + 0xf4) + 0x7c) * 1000.0f);
        SET_FLAG(arg_5->field_20, 0, local_3[2] > 0);
        SET_FLAG(arg_5->field_20, 1, local_4[2] >= local_15);
        SET_FLAG(arg_5->field_20, 4, local_3[3] > 0);
        SET_FLAG(arg_5->field_20, 5, local_4[3] >= local_15);
        if (local_3[3] > 0) local_1->field_8e = 1;
        else
        {
            if (local_1->field_8e && !local_1->field_8f) arg_5->field_1c |= 1;
            local_1->field_8e = 0;
            local_1->field_8f = 0;
        }
    }
    player_control_update_action_flags((s_player_action *)arg_5, (s_player_action_triggers *)&local_2);
}
