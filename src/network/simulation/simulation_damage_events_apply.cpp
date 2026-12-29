// @flags /O2 /arch:SSE /Gr
/* Applies the damage, breakable surface, melee and pickup events that a machine receives in a network game.
   The pickup handler also tells a local player when a teleporter is blocked.
   Start with c_damage_aftermath_event_definition::apply to see how a client rebuilds the host's damage
   report. c_unit_melee_damage_event_definition::apply handles a hit that a client reports.
   The other event methods are in simulation_unit_events.cpp. The dispatcher ignores the return value
   of apply, so even a successful hit or pickup can return false. */

#include "tag_groups.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "simulation_unit_events.h"
#include "object_tag_definitions.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "model_tag.h"
#include "weapon_definition.h"
#include "damage_report.h"
#include "unit_hit.h"
#include "event_definitions.h"
#include <string.h>

#include "map_tags_and_load_progress.h"
#include "damage.h"
#include "breakable_surface_effects.h"
#include "breakable_surface_state.h"
#include "unit_object_type.h"
#include "breakable_surface_groups.h"
#include "simulation_entity_object.h"
#include "simulation_entity_create.h"
#include "bipeds.h"
#include "object_queries.h"
#include "hud_prompts_and_item_messages.h"
#include "equipment.h"
#include "sound_play_requests.h"
#include "player_lifecycle.h"
#include "teleporters.h"
#include "port_differences.h"

enum
{
	k_melee_damage_kind_limit = 0x2a /* A melee hit with a damage kind from here on counts as kind 0. */
};

// Returns the value, or the nearer end of the range if it lies outside.
static __forceinline long long_clamp_to_range(long value, long minimum, long maximum)
{
	long result;
	if (value < minimum)
		result = minimum;
	else if (value > maximum)
		result = maximum;
	else
		result = value;
	return result;
}

// Passes the host's request to destroy a stage of an object's damage region, or to play its warning effect, to the
// damage system. Returns true if it does. A damage region of an object is destroyed in stages, and the warning effect
// plays during the delay before a stage. Ignores stages already spent here (s_object_region_state::spent_stages) and
// delay notifications with no effect to play.
// @retail 0x9c910
bool c_damage_section_response_event_definition::apply(long entity_count, long const *entities, long data_size, void const *event_data)
{
	bool result = false;
	long object_index = simulation_entity_get_object(entities[0]);
	if (object_index != NONE)
	{
		s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
		s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
		long model_index = definition->model_tag_index;
		if (model_index != NONE)
		{
			s_object_region_state *states = (s_object_region_state *)((byte *)object + object->region_states_offset);
			s_damage_section_response_event_data const *event = (s_damage_section_response_event_data const *)event_data;
			long region_index = event->region_index;
			if (region_index >= 0 && region_index < (long)((dword)object->region_states_size / (long)sizeof(s_object_region_state)))
			{
				s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;
				if (model->damage_info_count > 0)
				{
					s_damage_info_region *region = &model->damage_info->regions[region_index];
					/* From here on event_data holds the stage index, to match the original's code. */
					long stage_index = event->stage_index;
					event_data = (void const *)stage_index;
					if (stage_index >= 0 && stage_index < region->stage_count)
					{
						if (long_clamp_to_range(event->kind, _damage_section_destroy, _damage_section_delay_effect) == event->kind)
						{
							long stage_bit = event->stage_index;
							if (!(states[region_index].spent_stages & (1 << stage_bit)))
							{
								if (event->kind != _damage_section_delay_effect ||
									region->stages[stage_bit].effect_index != NONE)
								{
									damage_apply_remote_stage(region_index, object_index, (long)event_data, event->kind);
									result = true;
								}
							}
						}
					}
				}
			}
		}
	}
	return result;
}

// The client fills this view of s_damage_event for a broken surface. It names the fields the message carries
// and keeps the message's vector form of origin. The client sets material_index to NONE and leaves the other
// fields absent from the message at zero.
struct s_surface_break_parameters
{
	long definition_index;
	byte flags_and_ownership[0x18]; /* through ignored_object_index */
	long leaf_index;
	long cluster_and_bsp;
	byte position[sizeof(point3f)];
	vector3f origin;
	vector3f direction;
	byte node_direction_through_remaining_vitality[0x34];
	short material_index;
	byte shot_and_material_data[10]; /* Shot identifier, material response and damage kind in s_damage_event. */
};
CHECK_SIZE(s_surface_break_parameters, 0x88);
CHECK_OFFSET(s_surface_break_parameters, origin, 0x30);
CHECK_OFFSET(s_surface_break_parameters, material_index, 0x7c);

/* Plays the effects of a surface that broke on the host and always returns false.
   The group's entity reports which surfaces remain. This handler leaves the surface itself unchanged. */
// @retail 0x9cca0
bool c_breakable_surface_damage_event_definition::apply(long entity_count, long const *entities, long data_size, void const *event_data)
{
	s_surface_damage_event_data const *event = (s_surface_damage_event_data const *)event_data;
	if (cache_tag_get_in_group(_tag_code_damage, event->damage_definition_index))
	{
		s_surface_break_parameters damage;
		memset((byte *)&damage + (long)sizeof(damage.definition_index), 0,
			offsetof(s_surface_break_parameters, material_index) - sizeof(damage.definition_index));
		memset(damage.shot_and_material_data, 0, sizeof(damage.shot_and_material_data));
		damage.leaf_index = event->leaf_index;
		damage.cluster_and_bsp = event->cluster_and_bsp;
		damage.origin = event->origin;
		damage.material_index = NONE;
		damage.definition_index = event->damage_definition_index;
		damage.direction = event->direction;
		// The PC version checks that the surface still matches the event.
		// Both versions make this check for a melee hit below.
		PORT_RETURN_IF(!breakable_surface_matches_index(event->instance_index, event->collision_surface_index,
			event->breakable_index), false);
		if (g_breakable_surface_state->breaking_enabled && damage.definition_index != NONE)
			breakable_surface_play_effects(event->instance_index, event->breakable_index,
				(s_surface_shatter_event const *)&damage, event->collision_surface_index);
	}
	return false;
}

extern short g_surface_material_none;

// Applies a client's melee hit when the checks pass and always returns false.
// A living biped must strike an object or a valid breakable surface, and the damage definition must be valid.
// Discards a stale surface reference even if the object is valid.
// @retail 0x9f880
bool c_unit_melee_damage_event_definition::apply(long entity_count, long const *entities, long data_size, void const *event_data)
{
	long attacker_index = simulation_entity_get_object(entities[0]);
	long target_index = simulation_entity_get_object(entities[1]);
	s_unit_melee_damage_event_data const *event = (s_unit_melee_damage_event_data const *)event_data;
	long breakable_slot = event->breakable_index;
	long instance_index = event->instance_index;
	long surface_index = event->collision_surface_index;
	if (breakable_slot != NONE && !breakable_surface_matches_index(instance_index, surface_index, breakable_slot))
	{
		breakable_slot = NONE;
		instance_index = NONE;
		surface_index = NONE;
	}

	// Read event->kind_and_modifier by byte address to keep this load ahead of the material lookup.
	byte kind_and_modifier = ((byte const *)event)[offsetof(s_unit_melee_damage_event_data, kind_and_modifier)];
	if ((kind_and_modifier & k_damage_reporting_mask) >= k_melee_damage_kind_limit)
		kind_and_modifier &= (long)(k_damage_lethal_region | k_damage_from_behind_or_attachment);

	// Written this way to match the original's code. An invalid material falls back to g_surface_material_none.
	struct s_melee_material_index
	{
		signed short material_index : 16;
	};
	s_melee_material_index material;
	material.material_index = event->material_index;
	byte *global_material_bytes = 0;
	if (material.material_index != NONE && material.material_index >= 0 &&
		material.material_index < g_globals_tag->material_count)
		global_material_bytes = g_globals_tag->materials + material.material_index * (long)k_global_material_size;
	if (!global_material_bytes)
		material.material_index = g_surface_material_none;
	if (attacker_index != NONE)
	{
		s_object_common_datum *attacker = OBJECT_DATUM_AT(attacker_index);
		if (attacker->object_type == _object_kind_biped && !TEST_FIELD_BIT(attacker->body_depleted) &&
			(target_index != NONE || breakable_slot != NONE) &&
			cache_tag_get_in_group(_tag_code_damage, event->damage_definition_index))
		{
			s_unit_melee_hit hit;
			hit.object_index = target_index;
			hit.shatter_bit_slot = breakable_slot;
			hit.level_instance_slot = instance_index;
			hit.bsp_surface_index = surface_index;
			hit.material_index = material.material_index;
			hit.damage_scale = event->scale;
			// The console field is declared bool, but the whole damage byte travels with the hit.
			*(byte *)&hit.damage_reporting_type = kind_and_modifier;
			unit_apply_melee_damage(attacker_index, event->damage_definition_index, &hit);
		}
	}
	return false;
}

/* Rebuilds the host's damage report from the event and applies it to the target if the damage tag is valid.
   Returns true if the target exists, even with an invalid tag. The local player record supplies the attacker's
   team and salt, the part of the player index that distinguishes successive players in the same slot.
   A hit on a lethal region of a biped passes the hit node and direction to biped_on_death. */
// @retail 0x9c610
bool c_damage_aftermath_event_definition::apply(long entity_count, long const *entities, long data_size, void const *event_data)
{
	bool result = false;
	long object_index = simulation_entity_get_object(entities[0]);
	long source_object_index = simulation_entity_get_object(entities[1]);
	if (object_index != NONE)
	{
		s_damage_aftermath_event_data const *input = (s_damage_aftermath_event_data const *)event_data;
		long player_index = NONE;
		long team_index = NONE;
		short attacker_slot = input->attacker_slot_index;
		if (attacker_slot != NONE)
		{
			long player_slot = attacker_slot;
			if (player_slot != NONE && player_slot >= 0 && player_slot < g_player_records->high_water_index)
			{
				s_player_datum *player = (s_player_datum *)(g_player_records->data + player_slot * g_player_records->size);
				short salt = player->identifier;
				if (salt)
				{
					player_index = ((long)salt << (long)k_record_pool_salt_shift) | player_slot;
					team_index = player->team;
				}
			}
		}
		if (cache_tag_get_in_group(_tag_code_damage, input->damage_definition_index))
		{
			short team = (short)team_index;
			s_damage_report report;
			memset(&report, 0, sizeof(report));
			report.owner.object_index = source_object_index;
			report.owner.player_index = player_index;
			report.owner.team = team;
			report.definition_index = input->damage_definition_index;
			if (input->has_direction_byte)
				report.direction = input->direction;
			report.flags = input->flags;
			report.scale = input->damage_scale;
			report.feedback_scale = input->player_effect_scale;
			report.reaction_type_bits = input->reaction_type_bits;
			report.reaction_animation_index = input->reaction_animation_index;
			report.body_damage = input->body_damage;
			report.hit_node_index = input->hit_node_index;
			report.shield_damage = input->shield_damage;
			report.damage_kind = input->damage_kind_and_modifier;
			report.unused_real = 0.0f;
			// The event omits the origin and distance, so the hit plays at the target's position.
			object_get_world_position(object_index, &report.origin);
			report.distance = 0.0f;
			if (input->flags & k_damage_report_shield_depleted)
				object_mark_shield_depleted(object_index);
			damage_apply_aftermath(&report, object_index);
			if (((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].type == _object_kind_biped &&
				(input->flags & k_damage_report_lethal_region))
				biped_on_death(object_index, input->hit_node_index, (point3f const *)&input->direction, false);
		}
		result = true;
	}
	return result;
}

// Shows the pickup or blocked teleporter message to the local user who controls the unit and always returns false.
// A pickup of a shield overcharge, healing or camouflage also requests a screen flash for the controlling player.
// Pickup sounds play without a particular user as the listener.
// @retail 0x9ffa0
bool c_unit_pickup_event_definition::apply(long entity_count, long const *entities, long data_size, void const *event_data)
{
	long unit_index = simulation_entity_get_object(entities[0]);
	if (unit_index != NONE)
	{
		s_unit_record *unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
		if (unit && unit->controlling_player != NONE)
		{
			/* The repeated lookup matches the original's code. */
			unit = (s_unit_record *)object_try_get(unit_index, k_object_unit_mask);
			long player_index = NONE;
			if (unit)
				player_index = unit->controlling_player;
			long local_index = PLAYER_DATUM_AT(player_index)->user_index;
			if (local_index != NONE)
			{
				s_unit_pickup_event_data const *event = (s_unit_pickup_event_data const *)event_data;
				if (event->type == _unit_meets_blocked_teleporter ||
					(event->item_definition_index != NONE && cache_tag_get_in_group(_tag_code_item, event->item_definition_index)))
				{
					switch (event->type)
					{
					case _unit_takes_weapon:
						hud_message_show_item_pickup(event->item_definition_index, local_index);
						break;
					case _unit_takes_grenade:
						hud_message_item_announce_single(event->item_definition_index, local_index);
						equipment_play_tag_pickup_sound(event->item_definition_index);
						break;
					case _unit_takes_ammunition:
					{
						// Only weapon tags have a separate sound for ammunition.
						s_weapon_definition *item_definition = (s_weapon_definition *)g_tag_instances[event->item_definition_index & k_tag_index_mask].bytes;
						if ((1 << item_definition->object_type_low) & k_object_weapon_flag)
						{
							long pickup_sound_index = item_definition->ammunition_pickup_sound;
							if (pickup_sound_index != NONE)
								sound_play_nonspatial(1.0f, pickup_sound_index);
						}
						else
							equipment_play_tag_pickup_sound(event->item_definition_index);
						hud_message_item_announce_quantity(local_index, event->item_definition_index, event->rounds);
						break;
					}
					case _unit_takes_powerup:
					{
						s_pickup_equipment_tag *equipment_definition =
							(s_pickup_equipment_tag *)g_tag_instances[event->item_definition_index & k_tag_index_mask].bytes;
						short equipment_kind = equipment_definition->kind;
						s_unit_record *receiving_unit = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
						long receiving_player_index = receiving_unit->controlling_player;
						if (equipment_kind == _equipment_shield_overcharge)
							player_request_shield_overcharge_flash(receiving_player_index);
						else if (equipment_kind == _equipment_healing)
							player_request_healing_flash(receiving_player_index);
						else if (equipment_kind == _equipment_camouflage)
							player_request_camouflage_flash(receiving_player_index);
						equipment_play_tag_pickup_sound(event->item_definition_index);
						hud_message_show_item_pickup(event->item_definition_index, local_index);
						break;
					}
					case _unit_meets_blocked_teleporter:
					{
						s_unit_record *blocked_unit = (s_unit_record *)OBJECT_DATUM_AT(unit_index);
						long blocked_player_index = blocked_unit->controlling_player;
						if (blocked_player_index != NONE)
							teleporter_display_blocked_message(blocked_player_index);
						break;
					}
					}
				}
			}
		}
	}
	return false;
}
