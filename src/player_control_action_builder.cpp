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
    long field_24;
    short field_28;
    byte field_2a[0x21c - 0x2a];
};
struct s_player_control_action_state
{
    long field_0;
    dword field_4;
    short field_8;
    byte field_a[6];
    real field_10;
    real field_14;
    vector2f field_18; /* a pair of angles */
    real field_20;
    real field_24;
    short field_28;
    char field_2a;
    char field_2b;
    short field_2c;
    short field_2e;
    bool field_30;
    char field_31;
    byte field_32[0x44 - 0x32];
    byte field_44[0x24];
    bool field_68;
    byte field_69[3];
    byte field_6c[0xc];
    byte field_78[0x89 - 0x78];
    bool field_89;
    short field_8a;
    short field_8c;
    byte field_8e[3];
    bool field_91;
    bool field_92;
    byte field_93;
};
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
    vector2f field_0; /* a pair of angles */
    real field_8;
    real field_c;
    real field_10;
    real field_14;
    dword field_18;
    byte field_1c;
    byte field_1d[3];
    word field_20;
    byte field_22[6];
    s_aim_target field_28;
};
struct s_player_control_input_context
{
    void *field_0;
    byte *field_4;
};
struct s_player_control_unit_view
{
    byte field_0[0x14];
    long field_14;
    byte field_18[0x168 - 0x18];
    real field_168;
    real field_16c;
    real field_170;
    byte field_174[0x212 - 0x174];
    char field_212;
    char field_213;
    short field_214;
    byte field_216[0x23d - 0x216];
    char field_23d;
    char field_23e[2];
    byte field_240[0x348 - 0x240];
    word field_348;
};
struct s_player_control_object_header
{
    word field_0;
    byte field_2;
    byte field_3;
    long field_4;
    s_player_control_unit_view *field_8;
};

#pragma pack(push, 1)
struct s_player_control_action_output
{
    dword field_0;
    real field_4;
    real field_8;
    real field_c;
    real field_10;
    real field_14;
    real field_18;
    word field_1c;
    long field_1e;
    word field_22;
    word field_24;
    word field_26;
    byte field_28[0xc];
    byte field_34[0x24];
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
    s_player_control_action_state *local_1 = (s_player_control_action_state *)((byte *)g_player_control_globals + 0x14) + local_0->field_28;
    s_player_control_input_context local_2;
    s_player_input_sample local_3;
    byte *local_5 = (byte *)g_globals_tag;
    local_2.field_4 = *(byte **)(local_5 + 0xf4);
    local_2.field_0 = NULL;
    player_control_read_gamepad(local_0->field_24, local_0->field_28, arg_1, arg_2, &local_2, &local_3);
    byte reset = window_manager_is_input_captured(local_0->field_24) | main_has_pending_request() | ((byte *)g_camera_modes.entries)[local_0->field_28 * 0x140 + 0x56];
    if (reset)
    {
        bool local_4 = (local_3.field_20 >> 8) & 1;
        memset(&local_3, 0, sizeof(local_3));
        local_3.field_28.field_1c = 0.0f;
        local_3.field_28.field_20 = 0.0f;
        local_3.field_28.field_0 = NONE;
        local_3.field_28.field_4 = NONE;
        local_3.field_28.field_8 = NONE;
        local_3.field_28.field_18 = 0;
        if (local_4)
            local_3.field_20 |= 0x100;
        else
            local_3.field_20 &= ~0x100;
    }
    if (local_1->field_0 != NONE)
    {
        s_player_control_unit_view *local_4 = ((s_player_control_object_header *)g_object_headers->data)[local_1->field_0 & 0xffff].field_8;
        if (local_1->field_28 != local_4->field_214)
            *(long *)&local_1->field_28 = *(long *)&local_4->field_214;
        byte request_flags = local_3.field_1c;
        bool local_5 = (request_flags & 1) != 0;
        char local_6 = local_1->field_2a;
        if (local_4->field_213 != NONE)
            local_5 = false;
        if (local_6 == NONE)
            local_6 = local_4->field_212;
        if (local_5 || local_6 == NONE)
            local_1->field_2a = (char)unit_find_next_weapon_slot(local_1->field_0, NONE, local_6, local_5);
        short local_7 = unit_find_unstowable_weapon_slot(local_1->field_0);
        if (local_7 != NONE && local_4->field_212 != local_7)
        {
            local_1->field_2a = (char)local_7;
            local_1->field_2b = NONE;
        }
        if (local_1->field_2a == local_1->field_2b && local_1->field_2a != NONE)
            local_1->field_2b = NONE;
        if (!unit_grenades_left_of_type(local_1->field_0, local_1->field_2c))
            local_1->field_2c = local_4->field_23d;
        if ((request_flags & 2) || local_1->field_2c == NONE || !unit_grenades_left_of_type(local_1->field_0, local_1->field_2c))
        {
            s_player_control_unit_view const *unit = ((s_player_control_object_header *)g_object_headers->data)[local_1->field_0 & 0xffff].field_8;
            short start = local_1->field_2c;
            short result = NONE;
            if (start == NONE)
                start = 0;
            short type = start;
            do
            {
                long index = type;
                if (unit->field_23e[index] > 0)
                {
                    result = type;
                    if (type != start)
                        break;
                }
                type = type == 1 ? 0 : (short)(index + 1);
            } while (type != start);
            local_1->field_2c = result;
        }
        if (!cutscene_is_playing() && !(g_player_control_globals->flags10 & 1) &&
            (!g_game_time_globals->active || !g_game_time_globals->unknown01) && !camera_get_view_type(local_0->field_28) &&
            local_1->field_0 != NONE && unit_can_zoom(local_1->field_0))
        {
            if (request_flags & 4)
            {
                local_1->field_8a = local_1->field_2e;
                local_1->field_2e = unit_cycle_magnification(local_1->field_0, local_1->field_2e);
                if (local_1->field_2e != NONE)
                {
                    local_1->field_89 = true;
                    local_1->field_8c = 0;
                }
            }
            else if (request_flags & 8)
            {
                if (local_1->field_89 && local_1->field_8c < 0x7f)
                    local_1->field_8c++;
            }
            else
            {
                if (local_1->field_89 && local_1->field_8c > 0xf)
                    local_1->field_2e = local_1->field_8a;
                local_1->field_89 = false;
            }
        }
        else
        {
            local_1->field_2e = NONE;
            local_1->field_89 = false;
        }
        if (!((byte *)g_camera_modes.entries)[local_0->field_28 * 0x140 + 0x55])
            player_control_apply_look_delta(local_0->field_28, local_3.field_10, local_3.field_14);
        if (local_4->field_14 == NONE)
        {
            bool local_14 = false;
            if ((bool)((*(dword *)&g_player_slots[local_0->field_24] >> 4) & 1))
                local_14 = (bool)((*(dword *)((byte *)&g_player_slots[local_0->field_24] + 0x114) >> 3) & 1);
            if (local_14 &&
                (real)fabs((double)local_1->field_18.i) > 0.5f && local_3.field_14 < 0.0001f && !local_1->field_68)
            {
                long local_9 = local_1->field_31 + 1;
                if (local_9 < 0) local_9 = 0;
                else if (local_9 > 0x7f) local_9 = 0x7f;
                local_1->field_31 = (char)local_9;
                local_1->field_30 = (short)(char)local_9 > *(short *)(local_2.field_4 + 0x6e);
            }
            else
            {
                local_1->field_31 = 0;
                local_1->field_30 = false;
            }
        }
        else
            local_1->field_30 = false;
        if ((byte *)g_current_game_options + 8 && ((byte *)g_current_game_options)[0xd] != 3)
        {
            bool toggle = false;
            if (request_flags & 0x40)
            {
                if (!local_1->field_92)
                {
                    toggle = true;
                    local_1->field_92 = true;
                }
            }
            else
                local_1->field_92 = false;
            if (toggle)
                local_1->field_91 = !local_1->field_91;
            if ((local_3.field_18 & 0x60) || (local_3.field_18 & 0x4630200))
                local_1->field_91 = false;
            if (local_1->field_91 && local_4->field_14 == NONE)
                local_3.field_18 |= 0x4000;
        }
    }
    player_find_interaction_target(arg_0, local_1->field_6c);
    memcpy(local_1->field_44, &local_3.field_28, sizeof(local_1->field_44));
    local_1->field_4 = local_3.field_18;
    local_1->field_8 = local_3.field_20;
    local_1->field_18 = local_3.field_0;
    local_1->field_20 = local_3.field_8;
    local_1->field_24 = local_3.field_c;
    if (local_1->field_0 != NONE)
    {
        s_player_control_object_header *local_4 = (s_player_control_object_header *)g_object_headers->data + (local_1->field_0 & 0xffff);
        if ((1 << local_4->field_3) & 1)
        {
            s_player_control_unit_view *object = local_4->field_8;
            if ((bool)((object->field_348 >> 5) & 1))
            {
                vector3f_get_yaw_and_pitch((vector2f *)&local_1->field_10, (vector3f const *)&object->field_168);
                local_1->field_10 = (real)fmod((double)(local_1->field_10 + 6.2831854820251465f), 6.2831854820251465);
                local_1->field_14 = (real)fmod((double)(local_1->field_14 + 9.424777984619141f), 6.2831854820251465) - 3.1415927410125732f;
                object->field_348 &= ~0x20;
            }
        }
    }
    player_control_action_set_defaults(arg_3);
    s_player_control_action_output *local_4 = (s_player_control_action_output *)arg_3;
    local_4->field_4 = local_1->field_10;
    local_4->field_8 = local_1->field_14;
    local_4->field_1c = local_1->field_8;
    local_4->field_0 = local_1->field_4;
    local_4->field_1e = *(long *)&local_1->field_28;
    local_4->field_22 = local_1->field_2c;
    local_4->field_24 = local_1->field_2e;
    local_4->field_c = local_1->field_18.i;
    local_4->field_10 = local_1->field_18.j;
    local_4->field_14 = local_1->field_20;
    local_4->field_18 = local_1->field_24;
    *(s_player_control_interaction_targets *)local_4->field_28 = *(s_player_control_interaction_targets const *)local_1->field_6c;
    memcpy(local_4->field_34, local_1->field_44, sizeof(local_4->field_34));
}
