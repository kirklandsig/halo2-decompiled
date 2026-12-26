// @flags /O2 /arch:SSE /Gr
/* Play a remote shot. simulation_item_events.cpp decodes the event. */

#include "object_kinds.h"
#include "simulation_event_shots.h"
#include "unit_record.h"
#include "globals.h"
#include "event_definitions.h"
#include "object_surface_lighting.h"
#include "weapons.h"
#include "weapon_definition.h"
#include "object_nodes_access.h"
#include "matrix_products.h"
#include "simulation_entity_object.h"

enum
{
	k_fire_event_slot_count = sizeof(((s_unit_record *)0)->weapon_object_indices) / sizeof(long),
	k_aim_point_valid = 2,
	_fire_event_source = 0,
	_fire_event_target = 1
};

// Resolve the transmitted aim strengths and target entity on this machine.
void simulation_aim_target_to_object(s_aim_target_result const *source, s_object_relevance_source *result);

// The shot sender tests this same barrel flag before it includes a lock.
struct s_fire_event_barrel
{
	dword : 13;
	dword uses_lock_on_target : 1;
	dword : 18;
	byte unknown04[0xec - 4];
};
CHECK_SIZE(s_fire_event_barrel, 0xec);
CHECK_OFFSET(s_weapon_definition, barrel_count, 0x2d0);
CHECK_OFFSET(s_weapon_definition, barrels, 0x2d4);

// The network view reads the aim flags as an unsigned word.
#define FIRE_EVENT_AIM(unit) (*(s_object_relevance_source *)&(unit)->aim_target)

/* Replays a shot if the weapon definition and barrel match. The first entity names the weapon directly
   or a living unit whose slot selects it. Only the unit path applies the sender's aim and lock target.
   The relative aim point stays valid while all pending barrels fire. Success means the shot was attempted. */
// @retail 0xa2ba0
bool c_weapon_fire_event::v11(
	long entity_count, long const *entities, long data_size, void const *payload)
{
	bool result = false;
	long source_object = simulation_entity_get_object(entities[_fire_event_source]);

	if (source_object != NONE)
	{
		s_object_header_datum *header = (s_object_header_datum *)g_object_headers->data + (source_object & 0xffff);
		long type = header->type;
		s_weapon_fire_event_data const *event = (s_weapon_fire_event_data const *)payload;
		long aim_unit_index = NONE;
		long weapon_index = NONE;

		// A shot from a unit selects its weapon by slot. Apply the aim to the gunner if present.
		if (type == _object_kind_weapon)
		{
			weapon_index = source_object;
		}
		else if (((1 << type) & k_object_unit_mask) && event->slot >= 0 && event->slot < k_fire_event_slot_count &&
			!(bool)((s_unit_record *)header->object)->body_depleted)
		{
			s_unit_record *unit = (s_unit_record *)header->object;

			weapon_index = unit->weapon_object_indices[event->slot];
			aim_unit_index = unit->gunner_index != NONE ? unit->gunner_index : source_object;
		}
		if (weapon_index != NONE)
		{
			s_weapon_firing_view *weapon = (s_weapon_firing_view *)OBJECT_DATUM_AT(weapon_index);
			s_weapon_definition *definition =
				(s_weapon_definition *)g_tag_instances[weapon->definition_index & 0xffff].bytes;

			if (event->definition_index == weapon->definition_index && event->barrel >= 0 &&
				event->barrel < definition->barrel_count)
			{
				if (aim_unit_index != NONE)
				{
					s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(aim_unit_index);
					s_object_relevance_source aim;

					// Rebuild the local aim target from the transmitted entity and strengths.
					aim.target_object_index = NONE;
					aim.target_marker_index = NONE;
					aim.aimed_player_index = NONE;
					aim.primary_aim_strength = 0.0f;
					aim.secondary_aim_strength = 0.0f;
					aim.aim_flags = 0;
					simulation_aim_target_to_object(&event->aim_target, &aim);
					if ((aim.primary_aim_strength > 0.0f || aim.secondary_aim_strength > 0.0f) && aim.target_object_index != NONE)
						FIRE_EVENT_AIM(unit) = aim;

					// The weapon's stored lock has its own entity and marker, independent of the unit's aim.
					if ((bool)((s_fire_event_barrel *)definition->barrels)[event->barrel].uses_lock_on_target &&
						event->has_lock_target)
					{
						long target_object_index = simulation_entity_get_object(event->target_entity_index);

						if (target_object_index != NONE && event->target_marker_index != NONE)
						{
							weapon->target_marker_index = (char)event->target_marker_index;
							weapon->target_object_index = target_object_index;
						}
					}

					// Place the node-relative aim point in the target's current pose.
					if (event->has_relative_aim_point && entities[_fire_event_target] != NONE)
					{
						long target_index = simulation_entity_get_object(entities[_fire_event_target]);

						if (target_index != NONE)
						{
							long node_count = 0;
							transform4x3f *matrices = object_nodes_get(target_index, &node_count);

							if (event->node >= 0 && event->node < node_count)
							{
								transform4x3f_apply_point(&matrices[event->node], &event->point,
									&FIRE_EVENT_AIM(unit).target_point);
								FIRE_EVENT_AIM(unit).aim_flags |= k_aim_point_valid;
							}
						}
					}
					unit_set_aim_and_look(aim_unit_index, (vector3f *)&event->direction);
				}

				// A dry fire still starts recovery. Only barrels with pending shots create projectiles.
				weapon_barrel_take_shot(weapon_index, (short)event->barrel);
				weapon_barrel_begin_recovery(weapon_index, (short)event->barrel);
				weapon_fire_pending_barrels(weapon_index);

				// Clear the point flag even if the target or its node could not be resolved.
				if (aim_unit_index != NONE && event->has_relative_aim_point)
				{
					s_unit_record *unit = (s_unit_record *)OBJECT_DATUM_AT(aim_unit_index);
					s_object_relevance_source *relevance = &FIRE_EVENT_AIM(unit);

					relevance->aim_flags &= ~k_aim_point_valid;
				}
				result = true;
			}
		}
	}
	return result;
}
