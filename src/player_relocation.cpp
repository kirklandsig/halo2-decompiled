// @flags /O2 /arch:SSE /Gr
/* Moves players to other places in the level: to a teammate when they respawn and to the others after a BSP
   switch. A unit that fits nowhere is hidden and kept for the player's next spawn. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"

#include "player_relocation.h"
#include "object_queries.h"
#include "unit_requests.h"
#include "vehicles.h"
#include "trigger_volumes.h"
#include "radar_blips.h"
#include "player_lifecycle.h"
#include "player_interaction.h"
#include "object_attachment.h"
#include "object_memory_and_update.h"
#include "object_transforms.h"
#include "unit_object_type.h"
#include "render_light_setup.h"
#include "moving_platform_velocity.h"
#include "game_havok_world.h"
#include "simulation_entity_create.h"
#if GAME_BUILD // how many players a campaign on one screen takes
#include "campaign_players.h"
#include "object_deletion.h"
#endif

bool __stdcall player_teleport_near_target(long player_index, long target_index, point3f const *position, bool play_effect);

// Requests an immediate exit if the biped has a parent. Tries to place the biped around the target's
// root object or just above the supplied position. Returns false if there is no biped or placement fails.
// @retail 0x14e970
bool player_teleport_biped(long player_index, long target_index, point3f const *position)
{
	long unit_index = PLAYER_DATUM_AT(player_index)->unit_index;
	s_object *unit = object_try_get(unit_index, k_object_biped_flag);
	bool result = false;
	if (unit)
	{
		if (((s_object_common_datum *)unit)->parent_index != NONE)
			unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
		point3f adjusted;
		real offset = 0.03280000016093254f;
		adjusted.x = offset * g_real_math_up3d->i + position->x;
		adjusted.y = offset * g_real_math_up3d->j + position->y;
		adjusted.z = offset * g_real_math_up3d->k + position->z;
		result = player_teleport_near_target(player_index, target_index, &adjusted, false);
	}
	return result;
}

#if GAME_BUILD // a campaign on one screen for three or four, whose levels and scripts are made for two
void player_reserve_unit_for_respawn(long player_index, long target_index);

static bool campaign_has_extra_players()
{
	return g_current_game->game_type == 1 && port_campaign_players() > 2 && *(long *)g_local_player_assignments > 2;
}

static void players_iterator_begin(s_data_datum_iterator *iterator)
{
	iterator->data = g_player_records;
	iterator->index = NONE;
	iterator->datum_index = NONE;
}

static long next_player_unit(s_data_datum_iterator *iterator)
{
	while (data_datum_iterator_next(iterator))
		if (((s_player_datum *)iterator->datum)->unit_index != NONE)
			return ((s_player_datum *)iterator->datum)->unit_index;
	return NONE;
}

/* A level has starting places for two players. For one who finds none free in a campaign of three or four: the
   unit of the first teammate who has one, or NONE. */
long campaign_find_unit_to_start_beside(long player_index)
{
	if (!campaign_has_extra_players())
		return NONE;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long unit_index = next_player_unit(&iterator);
	return iterator.datum_index == player_index ? next_player_unit(&iterator) : unit_index;
}

/* An initial spawn has no countdown to pick a teammate. Keep the new unit until every
   place has been tried, then keep it for the next tick if none was clear. */
bool campaign_start_beside_teammate(long player_index)
{
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	long last = NONE;
	long unit_index;
	while ((unit_index = next_player_unit(&iterator)) != NONE)
	{
		if (iterator.datum_index == player_index)
			continue;
		s_object_common_datum *unit = (s_object_common_datum *)object_try_get(unit_index, k_object_unit_mask);
		if (!unit)
			continue;
		last = unit_index;
		point3f position = unit->bounds_center;
		if (player_teleport_biped(player_index, last, &position))
			return true;
	}
	player_reserve_unit_for_respawn(player_index, last);
	return false;
}

void campaign_release_kept_unit(long player_index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->kept_unit_index != NONE && g_current_game->game_type == 1 && port_campaign_players() > 2)
	{
		long unit_index = player->kept_unit_index;
		player->kept_unit_index = NONE;
		object_request_deletion(unit_index);
	}
}

/* object_list_from_players puts the last living player first. Pair the first two
   script entries with one extra player each, in player order. */
long campaign_script_partner(long unit_index)
{
	if (unit_index == NONE || !campaign_has_extra_players())
		return NONE;

	long units[MAXIMUM_CAMPAIGN_PLAYERS];
	long count = 0;
	s_data_datum_iterator iterator;
	players_iterator_begin(&iterator);
	while (count < MAXIMUM_CAMPAIGN_PLAYERS && (units[count] = next_player_unit(&iterator)) != NONE)
		++count;
	for (long i = 0; i < count - 2; ++i)
		if (units[count - 1 - i] == unit_index)
			return units[i];
	return NONE;
}

static void campaign_retry_placement()
{
	// As after a BSP switch, wait for the scene to end even on difficulties
	// where a dead player cannot respawn.
	byte *state = (byte *)g_local_player_assignments;
	state[0x9e] = true;
	state[0x9f] = true;
	((s_players_globals *)state)->respawn_delay_ticks = 0;
}

void campaign_players_follow_placed_unit(long unit_index)
{
	long partner = campaign_script_partner(unit_index);
	if (partner == NONE || object_get_root(partner) == object_get_root(unit_index))
		return;
	s_unit_record *unit = (s_unit_record *)object_try_get(partner, k_object_unit_mask);
	s_object_common_datum *placed = (s_object_common_datum *)object_try_get(unit_index, k_object_unit_mask);
	if (!unit || unit->controlling_player == NONE || !placed)
		return;
	point3f position = placed->bounds_center;
	if (!player_teleport_biped(unit->controlling_player, unit_index, &position))
		campaign_retry_placement();
}

void campaign_players_hide_with_unit(long unit_index, bool hidden)
{
	long partner = campaign_script_partner(unit_index);
	if (partner != NONE)
		object_hide_or_show(partner, hidden);
}
#endif

// After a BSP switch, leaves riders on the target's root object in place. Other riders try the alternate
// position with an eligible vehicle or request an exit. If placement on foot fails, requests an immediate
// respawn that bypasses the usual delay and safety checks.
// @retail 0x14e0f0
void __stdcall player_relocate_on_bsp_switch(long player_index, long target_index, point3f const *position,
	point3f const *alternate)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	long unit_index = player->unit_index;
	if (unit_index != NONE)
	{
		byte *headers = g_object_headers->data;
		s_object_common_datum *unit = (s_object_common_datum *)(*(byte **)(headers + (unit_index & 0xffff) * 12 + 8));
		long parent = unit->parent_index;
		if (parent != NONE && object_get_root(parent) != object_get_root(target_index))
		{
			long root = object_get_root(unit_index);
			bool moved = false;
			if (alternate && (1 << headers[(root & 0xffff) * 12 + 3]) & k_object_vehicle_flag)
				if (vehicle_can_relocate_with_player(root))
					moved = player_teleport_near_target(player_index, NONE, alternate, true);
			if (moved)
				return;
			unit_request_by_type(player->unit_index, _unit_request_vehicle_exit_immediate);
		}
		if (unit->parent_index == NONE)
		{
			if (!player_teleport_near_target(player_index, target_index, position, true))
			{
				byte *state = (byte *)g_local_player_assignments;
				state[0x9e] = true;
				state[0x9f] = true;
				((s_players_globals *)state)->respawn_delay_ticks = 0;
			}
		}
	}
}


#include <math.h>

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

__declspec(noinline) void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position,
    vector3f const *forward, vector3f const *up);

static inline byte *attachment_object(long index)
{
    return *(byte **)(g_object_headers->data + (index & 0xffff) * 12 + 8);
}

// Hides and detaches a unit after a failed move. The next spawn can reuse it from the shared reserve.
// The player's previous unit becomes the target if supplied, or the hidden unit otherwise.
// @retail 0x14ee20
void player_reserve_unit_for_respawn(long player_index, long target_index)
{
    s_player_datum *player = PLAYER_DATUM_AT(player_index);
    long unit_index = player->unit_index;
    if (unit_index != NONE)
    {
        s_object_common_datum *unit = (s_object_common_datum *)attachment_object(unit_index);
        s_player_datum *record = (s_player_datum *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
        record->previous_unit_index = record->unit_index;
        player_set_unit(player_index, NONE);
        players_update_dead_flags();
        object_make_inactive(unit_index);
        object_hide_or_show(unit_index, true);
        if (target_index != NONE)
            player->previous_unit_index = target_index;
        byte *state = (byte *)g_local_player_assignments;
        state[4] = false;
        state[5] = false;
        if (unit->parent_index != NONE)
            object_detach_by_type(unit_index);
#if GAME_BUILD
        // Two players can need their units back at the same time. The player's own
        // kept unit follows the player through a slot swap and a checkpoint.
        if (campaign_has_extra_players())
        {
            player->kept_unit_index = unit_index;
            players_update_dead_flags();
            if (target_index == NONE && !player->is_initial_spawn)
                campaign_retry_placement();
            return;
        }
#endif
        ((s_players_globals *)g_local_player_assignments)->reserved_unit_index = unit_index;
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
   the current BSP counts as failure. Failure reserves the unit for respawn. On success, play_effect sets player
   flag bit 13 so players_late_update can start an effect at the unit. */
// @retail 0x14e200
bool __stdcall player_teleport_near_target(long player_index, long target_index, point3f const *position, bool play_effect)
{
    s_record_pool volatile const *objects = g_object_headers;
    s_player_datum *player = PLAYER_DATUM_AT(player_index);
    long unit_index = player->unit_index;
    s_unit_record *unit = (s_unit_record *)(*(byte **)(objects->data + (unit_index & 0xffff) * 12 + 8));
    real horizontal;
    bool result = false;
    if (target_index != NONE && object_get_root(target_index) != target_index)
    {
        long root = object_get_root(unit_index);
        long target_root = object_get_root(target_index);
        byte *headers = objects->data;
        byte *target = *(byte **)(headers + (target_root & 0xffff) * 12 + 8);
        real placement_radius = (bool)(((dword)(1 << headers[(root & 0xffff) * 12 + 3]) >> _object_kind_vehicle) & 1) ? 2.0f : 0.35f;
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
        byte const *definition = g_tag_instances[unit->definition_index & 0xffff].bytes;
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
    player->cluster_index = NONE;
    if (result)
    {
        s_loaded_scenario const *scenario = g_scenario;
        for (short i = 0; i < scenario->relocation_count; ++i)
        {
            s_bsp_switch_trigger const *trigger = (s_bsp_switch_trigger const *)(scenario->relocations + i * 0xe);
            if (trigger->source_bsp_index == g_scenario_loaded_structure && trigger_volume_contains_object(player->unit_index, trigger->trigger_volume_index))
            {
                result = false;
                break;
            }
        }
    }
    if (result)
    {
        /* Clear the unit's velocity and reset the local motion sensor. */
        unit->linear_velocity = *g_real_math_zero_vector3d;
        if (player->user_index != NONE)
        {
            byte *sensor_globals = (byte *)g_motion_sensor_globals;
            byte *sensor = sensor_globals + player->user_index * 0x2f0;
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
            unit->facing_goal = direction;
            unit->aim_goal = direction;
            unit->look_goal = direction;
            if (player->user_index != NONE)
            {
                s_player_control_view *view = &g_player_control_globals->entries[player->user_index];
                s_view_angles *angles = &view->angles;
                angles->yaw = (real)atan2(direction.j, direction.i);
                horizontal = direction.i * direction.i;
                horizontal += direction.j * direction.j;
                angles->pitch = (real)atan2(direction.k, sqrt(horizontal));
                if (view->yaw < 0.0f)
                    view->yaw += 6.2831854820251465f;
            }
            if (((1 << g_object_headers->data[(target_index & 0xffff) * 12 + 3]) & k_object_biped_flag) &&
                ((1 << g_object_headers->data[(player->unit_index & 0xffff) * 12 + 3]) & k_object_biped_flag))
            {
                vector3f velocity;
                if (object_get_platform_velocity(target_index, &velocity, false))
                {
                    byte *current = attachment_object(player->unit_index);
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
                    long current_index = player->unit_index;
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
        if (play_effect)
            player->flags_word |= 0x2000;
    }
    else
    {
#if GAME_BUILD
        // At the start of a level another teammate may still have room.
        if (target_index != NONE && !play_effect && player->is_initial_spawn && campaign_has_extra_players())
            return false;
#endif
        player_reserve_unit_for_respawn(player_index, target_index);
    }
    return result;
}
