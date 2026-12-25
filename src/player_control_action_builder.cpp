// @flags /O2 /Ob1 /arch:SSE /Gr
/* Each frame, the local player's gamepad input updates the view, weapon, grenade and zoom choices.
   The action carries these choices and the stick, trigger and button inputs to the simulation. */

#include "camera_modes.h"
#include "base_definitions.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include "network_message_types.h"
#include "mouse_aim.h"
#include <math.h>
#include <string.h>

struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

/* Each record in g_player_records occupies 0x21c bytes. */
struct s_player_control_user_binding
{
    byte field_0[0x24];
    long controller_index;
    short user_index;
    byte field_2a[0x21c - 0x2a];
};

/* Local player entries start at offset 0x14 in g_player_control_globals and occupy 0x94 bytes each. */
struct s_player_control_action_state
{
    long unit_index;
    dword action_buttons;
    short interaction_flags;
    byte field_a[6];
    real facing_yaw;
    real facing_pitch;
    vector2f movement; /* The stick axes are forward and left, in that order. */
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

/* player_control_read_gamepad fills one sample per frame. */
struct s_player_input_sample
{
    vector2f movement; /* The stick axes are forward and left, in that order. */
    real main_fire_pressure;
    real offhand_fire_pressure;
    real yaw_delta;
    real pitch_delta;
    dword action_buttons;
    /* Masks 1 and 2 cycle weapons and grenades. Masks 4 and 8 mark a zoom press and hold.
       Mask 0x40 means the weapon toggle button is down. */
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

/* The packed fields occupy the 0x5c bytes of an s_player_action. */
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
__forceinline void player_control_copy_interaction_targets(s_player_control_interaction_targets *destination, s_player_control_interaction_targets const *source)
{
    *destination = *source;
}
void __stdcall player_control_read_gamepad(long controller_index, long user_index, real frame_seconds, real elapsed_seconds, s_player_control_input_context *input_context, s_player_input_sample *input_sample);
void __stdcall player_find_interaction_target(long player_index, void *output);
bool __stdcall window_manager_is_input_captured(long user_index);
bool main_has_pending_request(void);
short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction);
short unit_find_unstowable_weapon_slot(long unit_index);
short unit_grenades_left_of_type(long unit_index, short grenade_type);
bool unit_can_zoom(long unit_index);
short unit_cycle_magnification(long unit_index, short zoom_level);
long camera_get_view_type(long user_index);
void __stdcall player_control_apply_look_delta(long player_index, real yaw_delta, real pitch_delta);
void player_action_initialize(s_player_action *action);
short unit_find_next_grenade_type(long unit_index, short grenade_type, short direction);
bool cutscene_is_playing(void);
vector2f *vector3f_get_yaw_and_pitch(vector2f *angles, vector3f const *v);

/* The inner call stays out of line to match the original's code. */
#pragma inline_depth(0)
static __forceinline void player_control_action_set_defaults(s_player_action *action)
{
    player_action_initialize(action);
}
#pragma inline_depth(8)

// Reads the gamepad of a local player, updates its view and equipment choices and fills its action.
// frame_seconds measures real time. elapsed_seconds follows the game speed.
// @retail 0x186ab0
void __stdcall player_control_build_action(long acting_player_index, real frame_seconds, real elapsed_seconds, s_player_action *action)
{
    s_player_control_user_binding *player_record = (s_player_control_user_binding *)g_player_records->data + (acting_player_index & 0xffff);
    s_player_control_action_state *control_state = (s_player_control_action_state *)((byte *)g_player_control_globals + 0x14) + player_record->user_index;
    s_player_control_input_context input_context;
    s_player_input_sample input_sample;
    byte *control_input = (byte *)g_globals_tag;
    input_context.control_settings = *(byte **)(control_input + 0xf4);
    input_context.gamepad = NULL;
    player_control_read_gamepad(player_record->controller_index, player_record->user_index, frame_seconds, elapsed_seconds, &input_context, &input_sample);
#if GAME_BUILD
    port_mouse_look(acting_player_index, &input_sample.yaw_delta, &input_sample.pitch_delta);
#endif
    byte reset = window_manager_is_input_captured(player_record->controller_index) | main_has_pending_request() | ((byte *)g_camera_modes.entries)[player_record->user_index * 0x140 + 0x56];
    /* When a menu captures input, a main loop request is pending or the camera blocks input,
       only the confirm press survives in bit 8 of interaction_flags. */
    if (reset)
    {
        bool action_data = (input_sample.interaction_flags >> 8) & 1;
        memset(&input_sample, 0, sizeof(input_sample));
        input_sample.aim_target.primary_score = 0.0f;
        input_sample.aim_target.secondary_score = 0.0f;
        input_sample.aim_target.object_index = NONE;
        input_sample.aim_target.marker_index = NONE;
        input_sample.aim_target.player_index = NONE;
        input_sample.aim_target.flags = 0;
        if (action_data)
            input_sample.interaction_flags |= 0x100;
        else
            input_sample.interaction_flags &= ~0x100;
    }
    if (control_state->unit_index != NONE)
    {
        s_player_control_unit_view *action_data = ((s_player_control_object_header *)g_object_headers->data)[control_state->unit_index & 0xffff].unit;
        /* The four-byte copy starts at the identifier. The current hand slots precede it,
           so the two bytes after the identifier supply the requested slots. */
        if (control_state->weapon_set_identifier != action_data->weapon_set_identifier)
            *(long *)&control_state->weapon_set_identifier = *(long *)&action_data->weapon_set_identifier;
        byte request_flags = input_sample.request_flags;
        /* Here control_input requests a weapon switch unless the other hand is occupied. */
        bool control_input = (request_flags & 1) != 0;
        char search_slot = control_state->main_hand_slot;
        if (action_data->offhand_slot != NONE)
            control_input = false;
        if (search_slot == NONE)
            search_slot = action_data->current_weapon_index;
        if (control_input || search_slot == NONE)
            control_state->main_hand_slot = (char)unit_find_next_weapon_slot(control_state->unit_index, NONE, search_slot, control_input);
        /* Switching to a weapon that cannot be stowed clears the other hand. */
        short unstowable_slot = unit_find_unstowable_weapon_slot(control_state->unit_index);
        if (unstowable_slot != NONE && action_data->current_weapon_index != unstowable_slot)
        {
            control_state->main_hand_slot = (char)unstowable_slot;
            control_state->offhand_slot = NONE;
        }
        if (control_state->main_hand_slot == control_state->offhand_slot && control_state->main_hand_slot != NONE)
            control_state->offhand_slot = NONE;
        if (!unit_grenades_left_of_type(control_state->unit_index, control_state->next_grenade_index))
            control_state->next_grenade_index = action_data->next_grenade_index;
        /* Keep the current grenade type if it is the only one left. */
        if ((request_flags & 2) || control_state->next_grenade_index == NONE || !unit_grenades_left_of_type(control_state->unit_index, control_state->next_grenade_index))
        {
            s_player_control_unit_view const *unit = ((s_player_control_object_header *)g_object_headers->data)[control_state->unit_index & 0xffff].unit;
            short start = control_state->next_grenade_index;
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
            control_state->next_grenade_index = result;
        }
        /* A press cycles zoom. If it selects a magnification level, holding for more than 15 further
           frames and then releasing restores the previous level. */
        if (!cutscene_is_playing() && !(g_player_control_globals->look_restrictions & 1) &&
            (!g_game_time_globals->active || !g_game_time_globals->is_paused) && !camera_get_view_type(player_record->user_index) &&
            control_state->unit_index != NONE && unit_can_zoom(control_state->unit_index))
        {
            if (request_flags & 4)
            {
                control_state->previous_zoom_level = control_state->desired_zoom_level;
                control_state->desired_zoom_level = unit_cycle_magnification(control_state->unit_index, control_state->desired_zoom_level);
                if (control_state->desired_zoom_level != NONE)
                {
                    control_state->is_zoom_held = true;
                    control_state->zoom_hold_frame_count = 0;
                }
            }
            else if (request_flags & 8)
            {
                if (control_state->is_zoom_held && control_state->zoom_hold_frame_count < 0x7f)
                    control_state->zoom_hold_frame_count++;
            }
            else
            {
                if (control_state->is_zoom_held && control_state->zoom_hold_frame_count > 0xf)
                    control_state->desired_zoom_level = control_state->previous_zoom_level;
                control_state->is_zoom_held = false;
            }
        }
        else
        {
            control_state->desired_zoom_level = NONE;
            control_state->is_zoom_held = false;
        }
        if (!((byte *)g_camera_modes.entries)[player_record->user_index * 0x140 + 0x55])
            player_control_apply_look_delta(player_record->user_index, input_sample.yaw_delta, input_sample.pitch_delta);
        if (action_data->parent_index == NONE)
        {
            /* With recentering enabled, the previous movement input must exceed 0.5 forward
               or backward. Aim assist or a pitch delta of at least 0.0001 radians resets the delay.
               Negative pitch deltas pass the test regardless of size. */
            bool is_recentering_enabled = false;
            if ((bool)((*(dword *)&g_player_slots[player_record->controller_index] >> 4) & 1))
                is_recentering_enabled = (bool)((*(dword *)((byte *)&g_player_slots[player_record->controller_index] + 0x114) >> 3) & 1);
            if (is_recentering_enabled &&
                (real)fabs((double)control_state->movement.i) > 0.5f && input_sample.pitch_delta < 0.0001f && !control_state->has_aim_assist)
            {
                long next_frame_count = control_state->recenter_frame_count + 1;
                if (next_frame_count < 0) next_frame_count = 0;
                else if (next_frame_count > 0x7f) next_frame_count = 0x7f;
                control_state->recenter_frame_count = (char)next_frame_count;
                control_state->can_recenter_pitch = (short)(char)next_frame_count > *(short *)(input_context.control_settings + 0x6e);
            }
            else
            {
                control_state->recenter_frame_count = 0;
                control_state->can_recenter_pitch = false;
            }
        }
        else
            control_state->can_recenter_pitch = false;
        /* The first test is always true. It stays here to match the original's code. */
        if ((byte *)g_current_game_options + 8 && ((byte *)g_current_game_options)[0xd] != 3)
        {
            /* Each press toggles the weapon. Melee, firing and throwing a grenade raise it. */
            bool toggle = false;
            if (request_flags & 0x40)
            {
                if (!control_state->is_lower_button_held)
                {
                    toggle = true;
                    control_state->is_lower_button_held = true;
                }
            }
            else
                control_state->is_lower_button_held = false;
            if (toggle)
                control_state->wants_weapon_lowered = !control_state->wants_weapon_lowered;
            if ((input_sample.action_buttons & 0x60) || (input_sample.action_buttons & 0x4630200))
                control_state->wants_weapon_lowered = false;
            if (control_state->wants_weapon_lowered && action_data->parent_index == NONE)
                input_sample.action_buttons |= 0x4000;
        }
    }
    player_find_interaction_target(acting_player_index, control_state->interaction_targets);
    memcpy(control_state->aim_target, &input_sample.aim_target, sizeof(control_state->aim_target));
    control_state->action_buttons = input_sample.action_buttons;
    control_state->interaction_flags = input_sample.interaction_flags;
    control_state->movement = input_sample.movement;
    control_state->main_fire_pressure = input_sample.main_fire_pressure;
    control_state->offhand_fire_pressure = input_sample.offhand_fire_pressure;
    if (control_state->unit_index != NONE)
    {
        s_player_control_object_header *action_data = (s_player_control_object_header *)g_object_headers->data + (control_state->unit_index & 0xffff);
        if ((1 << action_data->object_type) & 1)
        {
            s_player_control_unit_view *object = action_data->unit;
            /* Bit 5 asks the view to match the biped's aim once. */
            if ((bool)((object->state_flags >> 5) & 1))
            {
                vector3f_get_yaw_and_pitch((vector2f *)&control_state->facing_yaw, (vector3f const *)&object->aim_direction);
                control_state->facing_yaw = (real)fmod((double)(control_state->facing_yaw + 6.2831854820251465f), 6.2831854820251465);
                control_state->facing_pitch = (real)fmod((double)(control_state->facing_pitch + 9.424777984619141f), 6.2831854820251465) - 3.1415927410125732f;
                object->state_flags &= ~0x20;
            }
        }
    }
    player_control_action_set_defaults(action);
    s_player_control_action_output *action_data = (s_player_control_action_output *)action;
    action_data->facing_yaw = control_state->facing_yaw;
    action_data->facing_pitch = control_state->facing_pitch;
    action_data->interaction_flags = control_state->interaction_flags;
    action_data->action_buttons = control_state->action_buttons;
    action_data->desired_weapons = *(long *)&control_state->weapon_set_identifier;
    action_data->next_grenade_index = control_state->next_grenade_index;
    action_data->desired_zoom_level = control_state->desired_zoom_level;
    action_data->move_forward = control_state->movement.i;
    action_data->move_left = control_state->movement.j;
    action_data->main_fire_pressure = control_state->main_fire_pressure;
    action_data->offhand_fire_pressure = control_state->offhand_fire_pressure;
    *(s_player_control_interaction_targets *)action_data->interaction_targets = *(s_player_control_interaction_targets const *)control_state->interaction_targets;
    memcpy(action_data->aim_target, control_state->aim_target, sizeof(action_data->aim_target));
}
