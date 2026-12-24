// @flags /O2 /arch:SSE /Gr
/* Moves players to other places in the level: to a teammate when they respawn and to the others after a BSP
   switch. A unit that fits nowhere is hidden and kept for the player's next spawn. */

#include "base_definitions.h"
#include "globals.h"

struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long object_get_root(long object_index);
bool unit_request_by_type(long unit_index, long type);
bool vehicle_can_relocate_with_player(long unit_index);
bool __stdcall player_teleport_near_target(long player_index, long target_index, point3f const *position, bool detach);
bool trigger_volume_contains_object(long object_index, long trigger_volume_index);

// Requests an immediate exit if the biped has a parent. Tries to place the biped around the target's
// root object or just above the supplied position. Returns false if there is no biped or placement fails.
// @retail 0x14e970
bool player_teleport_biped(long player_index, long target_index, point3f const *position)
{
	long unit_index = *(long *)(g_player_records->data + (player_index & 0xffff) * 0x21c + 0x2c);
	s_object *unit = object_try_get(unit_index, 1);
	bool result = false;
	if (unit)
	{
		if (*(long *)((byte *)unit + 0x14) != NONE)
			unit_request_by_type(unit_index, 0x1e);
		point3f adjusted;
		real offset = 0.03280000016093254f;
		adjusted.x = offset * g_real_math_up3d->i + position->x;
		adjusted.y = offset * g_real_math_up3d->j + position->y;
		adjusted.z = offset * g_real_math_up3d->k + position->z;
		result = player_teleport_near_target(player_index, target_index, &adjusted, false);
	}
	return result;
}

// After a BSP switch, leaves riders on the target's root object in place. Other riders try the alternate
// position with an eligible vehicle or request an exit. If placement on foot fails, requests an immediate
// respawn that bypasses the usual delay and safety checks.
// @retail 0x14e0f0
void __stdcall player_relocate_on_bsp_switch(long player_index, long target_index, point3f const *position,
	point3f const *alternate)
{
	byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
	long unit_index = *(long *)(player + 0x2c);
	if (unit_index != NONE)
	{
		byte *headers = g_object_headers->data;
		byte *unit = *(byte **)(headers + (unit_index & 0xffff) * 12 + 8);
		long parent = *(long *)(unit + 0x14);
		if (parent != NONE && object_get_root(parent) != object_get_root(target_index))
		{
			long root = object_get_root(unit_index);
			bool moved = false;
			if (alternate && (1 << headers[(root & 0xffff) * 12 + 3]) & 2)
				if (vehicle_can_relocate_with_player(root))
					moved = player_teleport_near_target(player_index, NONE, alternate, true);
			if (moved)
				return;
			unit_request_by_type(*(long *)(player + 0x2c), 0x1e);
		}
		if (*(long *)(unit + 0x14) == NONE)
		{
			if (!player_teleport_near_target(player_index, target_index, position, true))
			{
				byte *state = (byte *)g_local_player_assignments;
				state[0x9e] = true;
				state[0x9f] = true;
				*(long *)(state + 0xa0) = 0;
			}
		}
	}
}


#include <math.h>

struct s_motion_sensor_globals;
extern s_motion_sensor_globals *g_motion_sensor_globals;

/* The nine directions around a target object in which a place for the player is tried, in this order. */
extern vector3f const g_player_teleport_offset_table[9] = {
    {1,0,0}, {0,1,0}, {0,-1,0},
    {0.7071067690849304f,-0.7071067690849304f,0},
    {0.7071067690849304f,0.7071067690849304f,0},
    {0.5773502588272095f,0.5773502588272095f,0.5773502588272095f},
    {0.5773502588272095f,0.5773502588272095f,-0.5773502588272095f},
    {0.5773502588272095f,-0.5773502588272095f,0.5773502588272095f},
    {0.5773502588272095f,-0.5773502588272095f,-0.5773502588272095f}
};

void player_set_unit(long player_index, long unit_index);
void players_update_dead_flags(void);
void object_make_inactive(long unit_index);
bool object_root_is_in_clusters(long object_index);
void __stdcall object_relink_attached_lights(long object_index, long remove, long add, long siblings, bool flags);
void object_refresh_cluster_record(long object_index);
void __stdcall object_detach_by_type(long object_index);
bool __stdcall object_move_to_clear_spot(long object_index, long ignore_index, point3f const *position,
    point3f *result, real unknown, real radius, bool mode);
real vector3f_normalize_get_length(vector3f *vector);
__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
    vector3f const *forward, vector3f const *up);
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool definition_flag_required);
void object_store_velocities(long object_index, vector3f const *linear, vector3f const *angular, bool skip);
void havok_object_set_velocity(long object_index, void *linear, void *angular, bool force);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);
void object_hide_or_show(long object_index, bool flag);

static inline byte *attachment_object(long index)
{
    return *(byte **)(g_object_headers->data + (index & 0xffff) * 12 + 8);
}

// Hides and detaches a unit after a failed move. The next spawn can reuse it from the shared reserve.
// The player's previous unit becomes the target if supplied, or the hidden unit otherwise.
// @retail 0x14ee20
void player_reserve_unit_for_respawn(long player_index, long target_index)
{
    byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
    long unit_index = *(long *)(player + 0x2c);
    if (unit_index != NONE)
    {
        byte *unit = attachment_object(unit_index);
        byte *record = g_player_records->data + (player_index & 0xffff) * 0x21c;
        *(long *)(record + 0x30) = *(long *)(record + 0x2c);
        player_set_unit(player_index, NONE);
        players_update_dead_flags();
        object_make_inactive(unit_index);
        object_hide_or_show(unit_index, true);
        if (target_index != NONE)
            *(long *)(player + 0x30) = target_index;
        byte *state = (byte *)g_local_player_assignments;
        state[4] = false;
        state[5] = false;
        if (*(long *)(unit + 0x14) != NONE)
            object_detach_by_type(unit_index);
        *(long *)((byte *)g_local_player_assignments + 0xac) = unit_index;
    }
}

/* Returns the point at a scaled offset from the position of a frame, along the axes of the frame. */
static inline void transform_offset_point(transform4x3f const *frame, real scale, vector3f const *offset, point3f *point)
{
    real x = offset->i;
    real y = offset->j;
    real z = offset->k;

    if (scale != 1.0f)
    {
        x *= scale;
        y *= scale;
        z *= scale;
    }
    point->x = frame->up.i * z + frame->left.i * y + frame->forward.i * x + frame->position.x;
    point->y = frame->up.j * z + frame->left.j * y + frame->forward.j * x + frame->position.y;
    point->z = frame->up.k * z + frame->left.k * y + frame->forward.k * x + frame->position.z;
}

/* Moves the player's root object near the target or supplied position. A move into a switch volume for
   the current BSP counts as failure. Failure reserves the unit for respawn. On success, detach sets player
   flag bit 13 so players_late_update can start an effect at the unit. */
// @retail 0x14e200
bool __stdcall player_teleport_near_target(long player_index, long target_index, point3f const *position, bool detach)
{
    s_record_pool volatile const *objects = g_object_headers;
    byte *player = g_player_records->data + (player_index & 0xffff) * 0x21c;
    long unit_index = *(long *)(player + 0x2c);
    byte *unit = *(byte **)(objects->data + (unit_index & 0xffff) * 12 + 8);
    real horizontal;
    bool result = false;
    if (target_index != NONE && object_get_root(target_index) != target_index)
    {
        long root = object_get_root(unit_index);
        long target_root = object_get_root(target_index);
        byte *headers = objects->data;
        byte *target = *(byte **)(headers + (target_root & 0xffff) * 12 + 8);
        real placement_radius = (bool)(((dword)(1 << headers[(root & 0xffff) * 12 + 3]) >> 1) & 1) ? 2.0f : 0.35f;
        vector3f direction = *(vector3f *)(target + 0x88);
        target_index = target_root;
        horizontal = direction.j * direction.j;
        horizontal += direction.i * direction.i;
        if (!(horizontal > 0.0f))
        {
            if (*(real *)(target + 0x78) < 0.7071067690849304f)
                direction = *(vector3f *)(target + 0x70);
            else
                direction = *(vector3f *)(target + 0x7c);
        }
        byte const *definition = g_tag_instances[*(long *)unit & 0xffff].bytes;
        real search_radius = *(real const *)(definition + 0x270);
        real offset_scale = search_radius * 3.0f + *(real *)(target + 0x3c);
        direction.i = 0.0f - direction.i;
        direction.j = 0.0f - direction.j;
        direction.k = 0.0f;
        vector3f_normalize_get_length(&direction);
        transform4x3f frame;
        matrix4x3_from_position_and_axes(&frame, (point3f *)(target + 0x30), &direction, g_real_math_up3d);
        /* Try nine offsets around the target's root, each with up to eight random alternatives.
           The first pass ignores the root for collisions. The second includes it. */
        long pass = target_root == NONE ? 1 : 0;
        while (!result && pass < 2)
        {
            long ignore = pass == 0 ? target_root : NONE;
            for (unsigned short offset_index = 0; offset_index < 9 && !result; ++offset_index)
            {
                point3f placed;

                transform_offset_point(&frame, offset_scale, &g_player_teleport_offset_table[(short)offset_index], &placed);
                result = object_move_to_clear_spot(root, ignore, &placed, NULL, placement_radius, 1.0f, 0);
                if (!result)
                {
                    for (short attempt = 0; attempt < 8 && !result; ++attempt)
                    {
                        g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * 0x19660d + 0x3c6ef35f;
                        vector3f random_offset = g_random_unit_vector_table[(short)(((g_random_seeds->deterministic_seed >> 16) * 1026) >> 16)];
                        point3f candidate;
                        candidate.x = random_offset.i * search_radius + placed.x;
                        candidate.y = random_offset.j * search_radius + placed.y;
                        candidate.z = random_offset.k * search_radius + placed.z;
                        result = object_move_to_clear_spot(root, ignore, &candidate, NULL, placement_radius, 1.0f, 0);
                    }
                }
            }
            ++pass;
        }
    }
    else
    {
        long root = object_get_root(unit_index);
        result = object_move_to_clear_spot(root, target_index, position, NULL, 0, 1.0f, 0);
    }
    *(short *)(player + 0x2a) = NONE;
    if (result)
    {
        byte const *scenario = (byte const *)g_scenario;
        for (short i = 0; i < *(long const *)(scenario + 0x130); ++i)
        {
            byte const *trigger = *(byte const **)(scenario + 0x134) + i * 0xe;
            if (*(short const *)(trigger + 2) == g_scenario_loaded_structure && trigger_volume_contains_object(*(long *)(player + 0x2c), *(short const *)trigger))
            {
                result = false;
                break;
            }
        }
    }
    if (result)
    {
        /* Clear the unit's velocity and reset the local motion sensor. */
        *(vector3f *)(unit + 0x88) = *g_real_math_zero_vector3d;
        if (*(short *)(player + 0x28) != NONE)
        {
            byte *sensor_globals = (byte *)g_motion_sensor_globals;
            byte *sensor = sensor_globals + *(short *)(player + 0x28) * 0x2f0;
            *(long *)(sensor_globals + 0xbc4) = 0;
            *(long *)(sensor + 0x2ec) = 0;
            *(long *)(sensor + 0x2e8) = 0;
            long i = 0;
            do
            {
                *(long *)(sensor + 0x40 + i * 0x44) = 0;
                i++;
            }
            while (i < 10);
        }
        if (target_index != NONE)
        {
            /* Match the facing of the target's root. Two bipeds can also share platform motion. */
            byte *target = attachment_object(target_index);
            vector3f direction = *(vector3f *)(target + 0x70);
            *(vector3f *)(unit + 0x150) = direction;
            *(vector3f *)(unit + 0x15c) = direction;
            *(vector3f *)(unit + 0x180) = direction;
            if (*(short *)(player + 0x28) != NONE)
            {
                s_player_control_view *view = &g_player_control_globals->entries[*(short *)(player + 0x28)];
                s_view_angles *angles = &view->angles;
                angles->yaw = (real)atan2(direction.j, direction.i);
                horizontal = direction.i * direction.i;
                horizontal += direction.j * direction.j;
                angles->pitch = (real)atan2(direction.k, sqrt(horizontal));
                if (view->yaw < 0.0f)
                    view->yaw += 6.2831854820251465f;
            }
            if (((1 << g_object_headers->data[(target_index & 0xffff) * 12 + 3]) & 1) &&
                ((1 << g_object_headers->data[(*(long *)(player + 0x2c) & 0xffff) * 12 + 3]) & 1))
            {
                vector3f velocity;
                if (object_get_platform_velocity(target_index, &velocity, false))
                {
                    byte *current = attachment_object(*(long *)(player + 0x2c));
                    target = attachment_object(target_index);
                    if ((bool)((*(word *)(target + 0xc0) >> 1) & 1))
                        *(word *)(current + 0xc0) |= 2;
                    else
                        *(word *)(current + 0xc0) &= ~2;
                    if ((bool)((*(word *)(target + 0xc0) >> 2) & 1))
                        *(word *)(current + 0xc0) |= 4;
                    else
                        *(word *)(current + 0xc0) &= ~4;
                    *(long *)(current + 0xb8) = *(long *)(target + 0xb8);
                    *(long *)(current + 0x3e4) = *(long *)(target + 0x3e4);
                    *(long *)(current + 0x3e8) = *(long *)(target + 0x3e8);
                    long current_index = *(long *)(player + 0x2c);
                    object_store_velocities(current_index, &velocity, NULL, false);
                    havok_object_set_velocity(current_index, &velocity, NULL, 1);
                    if (velocity.j * velocity.j + velocity.k * velocity.k + velocity.i * velocity.i > 0.0001f)
                    {
                        object_set_physics_at_rest(current_index, false);
                        object_wake_with_parents(current_index);
                        object_request_late_update(current_index);
                    }
                }
            }
        }
        if (detach)
            *(word *)(player + 2) |= 0x2000;
    }
    else
    {
        player_reserve_unit_for_respawn(player_index, target_index);
    }
    return result;
}
