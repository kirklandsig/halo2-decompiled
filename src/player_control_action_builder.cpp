#include "camera_modes.h"
#include "base_definitions.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include "network_message_types.h"
#include <math.h>
#include <string.h>
// @flags /O2 /Ob1 /arch:SSE /Gr

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;
struct s_player_control_user_binding
{
    byte field_0[0x24];
    long controller_index;
    short user_index;
    byte field_2a[0x21c - 0x2a];
};
struct s_player_control_action_state
{
    long unit_index;
    dword action_buttons;
    short interaction_flags;
    byte field_a[6];
    real facing_yaw;
    real facing_pitch;
    vector2f movement; /* a pair of angles */
    real main_fire_pressure;
    real offhand_fire_pressure;
    short weapon_set_identifier;
    char main_hand_slot;
    char offhand_slot;
    short next_grenade_index;
    short desired_zoom_level;
    bool can_recenter_pitch;
    char recenter_frame_count;
    byte field_32[0x44 - 0x32];
    byte aim_target[0x24];
    bool has_aim_assist;
    byte field_69[3];
    byte interaction_targets[0xc];
    byte field_78[0x89 - 0x78];
    bool is_zoom_held;
    short previous_zoom_level;
    short zoom_hold_frame_count;
    byte field_8e[3];
    bool wants_weapon_lowered;
    bool is_lower_button_held;
    byte field_93;
};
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
struct s_player_input_sample
{
    vector2f movement; /* a pair of angles */
    real main_fire_pressure;
    real offhand_fire_pressure;
    real yaw_delta;
    real pitch_delta;
    dword action_buttons;
    byte request_flags;
    byte field_1d[3];
    word interaction_flags;
    byte field_22[6];
    s_aim_target aim_target;
};
struct s_player_control_input_context
{
    void *gamepad;
    byte *control_settings;
};
struct s_player_control_unit_view
{
    byte field_0[0x14];
    long parent_index;
    byte field_18[0x168 - 0x18];
    real aim_direction;
    real field_16c;
    real field_170;
    byte field_174[0x212 - 0x174];
    char current_weapon_index;
    char offhand_slot;
    short weapon_set_identifier;
    byte field_216[0x23d - 0x216];
    char next_grenade_index;
    char grenades_by_type[2];
    byte field_240[0x348 - 0x240];
    word state_flags;
};
struct s_player_control_object_header
{
    word field_0;
    byte field_2;
    byte object_type;
    long field_4;
    s_player_control_unit_view *unit;
};

#pragma pack(push, 1)
struct s_player_control_action_output
{
    dword action_buttons;
    real facing_yaw;
    real facing_pitch;
    real move_forward;
    real move_left;
    real main_fire_pressure;
    real offhand_fire_pressure;
    word interaction_flags;
    long desired_weapons;
    word next_grenade_index;
    word desired_zoom_level;
    word field_26;
    byte interaction_targets[0xc];
    byte aim_target[0x24];
    byte field_58[4];
};

#pragma pack(pop)
struct s_player_control_interaction_targets
{
    dword field_0;
    dword field_4;
    dword field_8;
};
__forceinline void player_control_copy_interaction_targets(s_player_control_interaction_targets *arg_0, s_player_control_interaction_targets const *arg_1)
{
    *arg_0 = *arg_1;
}
void __stdcall player_control_read_gamepad(long arg_0, long arg_1, real arg_2, real arg_3, s_player_control_input_context *arg_4, s_player_input_sample *arg_5);
void __stdcall player_find_interaction_target(long arg_0, void *arg_1);
bool __stdcall window_manager_is_input_captured(long arg_0);
bool main_has_pending_request(void);
short __stdcall unit_find_next_weapon_slot(long arg_0, long arg_1, short arg_2, short arg_3);
short unit_find_unstowable_weapon_slot(long arg_0);
short unit_grenades_left_of_type(long arg_0, short arg_1);
bool unit_can_zoom(long arg_0);
short unit_cycle_magnification(long arg_0, short arg_1);
long camera_get_view_type(long arg_0);
void __stdcall player_control_apply_look_delta(long arg_0, real arg_1, real arg_2);
void player_action_initialize(s_player_action *arg_0);
short unit_find_next_grenade_type(long unit_index, short grenade_type, short direction);
bool cutscene_is_playing(void);
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);

#pragma inline_depth(0)
static __forceinline void player_control_action_set_defaults(s_player_action *arg_0)
{
    player_action_initialize(arg_0);
}
#pragma inline_depth(8)
// Updates view and equipment choices from gamepad input and fills the player action for this tick.
// @retail 0x186ab0
void __stdcall player_control_build_action(long arg_0, real arg_1, real arg_2, s_player_action *arg_3)
{
    s_player_control_user_binding *local_0 = (s_player_control_user_binding *)g_player_records->data + (arg_0 & 0xffff);
    s_player_control_action_state *local_1 = (s_player_control_action_state *)((byte *)g_player_control_globals + 0x14) + local_0->user_index;
    s_player_control_input_context local_2;
    s_player_input_sample local_3;
    byte *local_5 = (byte *)g_globals_tag;
    local_2.control_settings = *(byte **)(local_5 + 0xf4);
    local_2.gamepad = NULL;
    player_control_read_gamepad(local_0->controller_index, local_0->user_index, arg_1, arg_2, &local_2, &local_3);
    byte reset = window_manager_is_input_captured(local_0->controller_index) | main_has_pending_request() | ((byte *)g_camera_modes.entries)[local_0->user_index * 0x140 + 0x56];
    if (reset)
    {
        bool local_4 = (local_3.interaction_flags >> 8) & 1;
        memset(&local_3, 0, sizeof(local_3));
        local_3.aim_target.primary_score = 0.0f;
        local_3.aim_target.secondary_score = 0.0f;
        local_3.aim_target.object_index = NONE;
        local_3.aim_target.marker_index = NONE;
        local_3.aim_target.player_index = NONE;
        local_3.aim_target.flags = 0;
        if (local_4)
            local_3.interaction_flags |= 0x100;
        else
            local_3.interaction_flags &= ~0x100;
    }
    if (local_1->unit_index != NONE)
    {
        s_player_control_unit_view *local_4 = ((s_player_control_object_header *)g_object_headers->data)[local_1->unit_index & 0xffff].unit;
        if (local_1->weapon_set_identifier != local_4->weapon_set_identifier)
            *(long *)&local_1->weapon_set_identifier = *(long *)&local_4->weapon_set_identifier;
        byte request_flags = local_3.request_flags;
        bool local_5 = (request_flags & 1) != 0;
        char local_6 = local_1->main_hand_slot;
        if (local_4->offhand_slot != NONE)
            local_5 = false;
        if (local_6 == NONE)
            local_6 = local_4->current_weapon_index;
        if (local_5 || local_6 == NONE)
            local_1->main_hand_slot = (char)unit_find_next_weapon_slot(local_1->unit_index, NONE, local_6, local_5);
        short local_7 = unit_find_unstowable_weapon_slot(local_1->unit_index);
        if (local_7 != NONE && local_4->current_weapon_index != local_7)
        {
            local_1->main_hand_slot = (char)local_7;
            local_1->offhand_slot = NONE;
        }
        if (local_1->main_hand_slot == local_1->offhand_slot && local_1->main_hand_slot != NONE)
            local_1->offhand_slot = NONE;
        if (!unit_grenades_left_of_type(local_1->unit_index, local_1->next_grenade_index))
            local_1->next_grenade_index = local_4->next_grenade_index;
        if ((request_flags & 2) || local_1->next_grenade_index == NONE || !unit_grenades_left_of_type(local_1->unit_index, local_1->next_grenade_index))
        {
            s_player_control_unit_view const *unit = ((s_player_control_object_header *)g_object_headers->data)[local_1->unit_index & 0xffff].unit;
            short start = local_1->next_grenade_index;
            short result = NONE;
            if (start == NONE)
                start = 0;
            short type = start;
            do
            {
                long index = type;
                if (unit->grenades_by_type[index] > 0)
                {
                    result = type;
                    if (type != start)
                        break;
                }
                type = type == 1 ? 0 : (short)(index + 1);
            } while (type != start);
            local_1->next_grenade_index = result;
        }
        if (!cutscene_is_playing() && !(g_player_control_globals->look_restrictions & 1) &&
            (!g_game_time_globals->active || !g_game_time_globals->is_paused) && !camera_get_view_type(local_0->user_index) &&
            local_1->unit_index != NONE && unit_can_zoom(local_1->unit_index))
        {
            if (request_flags & 4)
            {
                local_1->previous_zoom_level = local_1->desired_zoom_level;
                local_1->desired_zoom_level = unit_cycle_magnification(local_1->unit_index, local_1->desired_zoom_level);
                if (local_1->desired_zoom_level != NONE)
                {
                    local_1->is_zoom_held = true;
                    local_1->zoom_hold_frame_count = 0;
                }
            }
            else if (request_flags & 8)
            {
                if (local_1->is_zoom_held && local_1->zoom_hold_frame_count < 0x7f)
                    local_1->zoom_hold_frame_count++;
            }
            else
            {
                if (local_1->is_zoom_held && local_1->zoom_hold_frame_count > 0xf)
                    local_1->desired_zoom_level = local_1->previous_zoom_level;
                local_1->is_zoom_held = false;
            }
        }
        else
        {
            local_1->desired_zoom_level = NONE;
            local_1->is_zoom_held = false;
        }
        if (!((byte *)g_camera_modes.entries)[local_0->user_index * 0x140 + 0x55])
            player_control_apply_look_delta(local_0->user_index, local_3.yaw_delta, local_3.pitch_delta);
        if (local_4->parent_index == NONE)
        {
            bool local_14 = false;
            if ((bool)((*(dword *)&g_player_slots[local_0->controller_index] >> 4) & 1))
                local_14 = (bool)((*(dword *)((byte *)&g_player_slots[local_0->controller_index] + 0x114) >> 3) & 1);
            if (local_14 &&
                (real)fabs((double)local_1->movement.i) > 0.5f && local_3.pitch_delta < 0.0001f && !local_1->has_aim_assist)
            {
                long local_9 = local_1->recenter_frame_count + 1;
                if (local_9 < 0) local_9 = 0;
                else if (local_9 > 0x7f) local_9 = 0x7f;
                local_1->recenter_frame_count = (char)local_9;
                local_1->can_recenter_pitch = (short)(char)local_9 > *(short *)(local_2.control_settings + 0x6e);
            }
            else
            {
                local_1->recenter_frame_count = 0;
                local_1->can_recenter_pitch = false;
            }
        }
        else
            local_1->can_recenter_pitch = false;
        if ((byte *)g_current_game_options + 8 && ((byte *)g_current_game_options)[0xd] != 3)
        {
            bool toggle = false;
            if (request_flags & 0x40)
            {
                if (!local_1->is_lower_button_held)
                {
                    toggle = true;
                    local_1->is_lower_button_held = true;
                }
            }
            else
                local_1->is_lower_button_held = false;
            if (toggle)
                local_1->wants_weapon_lowered = !local_1->wants_weapon_lowered;
            if ((local_3.action_buttons & 0x60) || (local_3.action_buttons & 0x4630200))
                local_1->wants_weapon_lowered = false;
            if (local_1->wants_weapon_lowered && local_4->parent_index == NONE)
                local_3.action_buttons |= 0x4000;
        }
    }
    player_find_interaction_target(arg_0, local_1->interaction_targets);
    memcpy(local_1->aim_target, &local_3.aim_target, sizeof(local_1->aim_target));
    local_1->action_buttons = local_3.action_buttons;
    local_1->interaction_flags = local_3.interaction_flags;
    local_1->movement = local_3.movement;
    local_1->main_fire_pressure = local_3.main_fire_pressure;
    local_1->offhand_fire_pressure = local_3.offhand_fire_pressure;
    if (local_1->unit_index != NONE)
    {
        s_player_control_object_header *local_4 = (s_player_control_object_header *)g_object_headers->data + (local_1->unit_index & 0xffff);
        if ((1 << local_4->object_type) & 1)
        {
            s_player_control_unit_view *object = local_4->unit;
            if ((bool)((object->state_flags >> 5) & 1))
            {
                vector3f_get_yaw_and_pitch((vector2f *)&local_1->facing_yaw, (vector3f const *)&object->aim_direction);
                local_1->facing_yaw = (real)fmod((double)(local_1->facing_yaw + 6.2831854820251465f), 6.2831854820251465);
                local_1->facing_pitch = (real)fmod((double)(local_1->facing_pitch + 9.424777984619141f), 6.2831854820251465) - 3.1415927410125732f;
                object->state_flags &= ~0x20;
            }
        }
    }
    player_control_action_set_defaults(arg_3);
    s_player_control_action_output *local_4 = (s_player_control_action_output *)arg_3;
    local_4->facing_yaw = local_1->facing_yaw;
    local_4->facing_pitch = local_1->facing_pitch;
    local_4->interaction_flags = local_1->interaction_flags;
    local_4->action_buttons = local_1->action_buttons;
    local_4->desired_weapons = *(long *)&local_1->weapon_set_identifier;
    local_4->next_grenade_index = local_1->next_grenade_index;
    local_4->desired_zoom_level = local_1->desired_zoom_level;
    local_4->move_forward = local_1->movement.i;
    local_4->move_left = local_1->movement.j;
    local_4->main_fire_pressure = local_1->main_fire_pressure;
    local_4->offhand_fire_pressure = local_1->offhand_fire_pressure;
    *(s_player_control_interaction_targets *)local_4->interaction_targets = *(s_player_control_interaction_targets const *)local_1->interaction_targets;
    memcpy(local_4->aim_target, local_1->aim_target, sizeof(local_4->aim_target));
}
