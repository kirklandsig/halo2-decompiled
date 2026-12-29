// @flags /O2 /Gr
// Looks up settings for actors and squads in a character tag and its parents.
// Simple lookups, including the boarding settings in vehicle_settings, stop at the first nonempty block.
// In ten more blocks the actor's style (s_ai_style) picks the entry. actor_get_character_swarm_settings explains how.
// A style is a tag from the actor's command script or its squad's order. actor_find_style finds it.
// The style_tag_index in the character tag plays no part in these lookups.
// actor_get_character_perception_settings picks an entry by the actor's vehicle and alert level.
// Weapons, firing patterns, grenades and vehicle_entries search the parent chain for a matching key.

#include "base_definitions.h"
#include "globals.h"
#include "actor_behavior.h"
#include "actor_behavior_cover_triggers.h"
#include "actor_behavior_evasion.h"
#include "actor_shared_records.h"
#include "ai_actor.h"
#include "actor_styles.h"
#include "squads.h"
#include "character_tag_accessors.h"
#include "actor_unit_management.h"

// A style lists its choices in a different order from the blocks in a character.
// Style slot 9 selects weapon ranges separately in ai_style_weapon_range_index.
enum
{
	_style_block_index_crouch = 0,
	_style_block_index_evasion = 1,
	_style_block_index_cover = 2,
	_style_block_index_tracking = 3,
	_style_block_index_search = 4,
	_style_block_index_retreat = 5,
	_style_block_index_melee = 6,
	_style_block_index_wait = 7,
	_style_block_index_idle_animation = 8,
	_style_block_index_swarm = 10
};

// The order of the blocks in s_character_definition::style_blocks.
enum
{
	_character_style_block_swarm = 0,
	_character_style_block_wait = 1,
	_character_style_block_crouch = 2,
	_character_style_block_melee = 3,
	_character_style_block_evasion = 4,
	_character_style_block_cover = 5,
	_character_style_block_retreat = 6,
	_character_style_block_tracking = 7,
	_character_style_block_search = 8,
	_character_style_block_idle_animation = 9
};

// The sizes of three records that other files describe (see s_character_definition::style_blocks).
#define k_character_swarm_settings_size 0x28
#define k_character_crouch_settings_size 0x10
#define k_character_idle_animation_settings_size 0xc

// The lowest alert state that counts as high alert for perception.
enum
{
	k_perception_high_alert_state = 4
};

// The entries of s_character_definition::situation_entries. Entry 0 serves in all other cases.
#define _perception_situation_vehicle 1
#define _perception_situation_high_alert 2
#define _perception_situation_low_alert 3 /* at or below k_alert_baseline */

// Returns the character's general settings: its flags, such as k_character_flying_flag, its type and its strength.
// This lookup and the next six take the first nonempty block among the character and its parents, or give zero if
// all of them lack it. The other six return its address as a long.
// @retail 0x1e4990
s_actor_creation_definition *character_general_settings_get(long character_index)
{
	s_actor_creation_definition *result = NULL;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->general_settings.count > 0)
			{
				result = (s_actor_creation_definition *)character->general_settings.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the address of the chances that a squad spawns the character's substitute in its place, or zero.
// They depend on the difficulty and on the squad's substitution mode.
// @retail 0x1e49d0
long character_get_substitution_chances(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->substitution_chances.count > 0)
			{
				result = (long)character->substitution_chances.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the address of the vitality settings (s_character_vitality_settings), or zero: how much damage the
// character takes, when it flinches and how it recovers.
// @retail 0x1e4a10
long character_vitality_settings_get(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->vitality_settings.count > 0)
			{
				result = (long)character->vitality_settings.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the address of the movement settings (s_character_movement_view), or zero: the character's size for path
// searches and what it jumps over, smashes or ignores on its way.
// @retail 0x1e4a50
long character_movement_settings_get(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->movement_settings.count > 0)
			{
				result = (long)character->movement_settings.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the address of the delays before the character speaks its first and second lines to a player who stares at
// it (s_player_stare_delays), or zero.
// @retail 0x1e4a90
long character_get_player_stare_delays(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->player_stare_delays.count > 0)
			{
				result = (long)character->player_stare_delays.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the address of the distances and the speed limit for boarding vehicles, or zero.
// @retail 0x1e4ad0
long character_vehicle_settings_get(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->vehicle_settings.count > 0)
			{
				result = (long)character->vehicle_settings.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the address of the taunt settings, or zero.
// @retail 0x1e4b10
long character_taunt_settings_get(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->taunt_settings.count > 0)
			{
				result = (long)character->taunt_settings.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Returns the entry of the swarm settings that the actor's style picks, or NULL if the character and its parents
// have none. This lookup and the next nine stop at the first nonempty block, starting with the character.
// A nonzero choice of the style counts from one. Zero
// uses the style's zero-based default index. Without a style or when the choice is too high, the actor uses the
// first entry.
// @retail 0x1e4b50
void *actor_get_character_swarm_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_swarm])
				settings_index = style->block_indices[_style_block_index_swarm] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_swarm].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_swarm].count)
				result = character->style_blocks[_character_style_block_swarm].address +
					settings_index * k_character_swarm_settings_size;
			else
				result = character->style_blocks[_character_style_block_swarm].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the crouch settings that the actor's style picks, or NULL.
// @retail 0x1e4be0
void *actor_get_character_crouch_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_crouch])
				settings_index = style->block_indices[_style_block_index_crouch] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_crouch].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_crouch].count)
				result = character->style_blocks[_character_style_block_crouch].address +
					settings_index * k_character_crouch_settings_size;
			else
				result = character->style_blocks[_character_style_block_crouch].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the evasion settings that the actor's style picks, or NULL.
// @retail 0x1e4c70
void *actor_get_character_evasion_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_evasion])
				settings_index = style->block_indices[_style_block_index_evasion] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_evasion].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_evasion].count)
				result = character->style_blocks[_character_style_block_evasion].address +
					settings_index * (long)sizeof(s_character_evade_settings);
			else
				result = character->style_blocks[_character_style_block_evasion].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the cover settings that the actor's style picks, or NULL.
// @retail 0x1e4d10
void *actor_get_character_cover_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_cover])
				settings_index = style->block_indices[_style_block_index_cover] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_cover].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_cover].count)
				result = character->style_blocks[_character_style_block_cover].address +
					settings_index * (long)sizeof(s_character_cover_thresholds);
			else
				result = character->style_blocks[_character_style_block_cover].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the settings for tracking a target that the actor's style picks, or NULL.
// @retail 0x1e4db0
void *actor_get_character_tracking_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_tracking])
				settings_index = style->block_indices[_style_block_index_tracking] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_tracking].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_tracking].count)
				result = character->style_blocks[_character_style_block_tracking].address +
					settings_index * (long)sizeof(s_character_tracking_settings);
			else
				result = character->style_blocks[_character_style_block_tracking].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the settings for a joint search that the actor's style picks, or NULL.
// @retail 0x1e4e50
void *actor_get_character_search_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_search])
				settings_index = style->block_indices[_style_block_index_search] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_search].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_search].count)
				result = character->style_blocks[_character_style_block_search].address +
					settings_index * (long)sizeof(s_character_search_settings);
			else
				result = character->style_blocks[_character_style_block_search].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the retreat settings that the actor's style picks, or NULL.
// @retail 0x1e4ef0
void *actor_get_character_retreat_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_retreat])
				settings_index = style->block_indices[_style_block_index_retreat] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_retreat].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_retreat].count)
				result = character->style_blocks[_character_style_block_retreat].address +
					settings_index * (long)sizeof(s_character_retreat_settings);
			else
				result = character->style_blocks[_character_style_block_retreat].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the melee settings that the actor's style picks, or NULL.
// @retail 0x1e4f90
void *actor_get_character_melee_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_melee])
				settings_index = style->block_indices[_style_block_index_melee] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_melee].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_melee].count)
				result = character->style_blocks[_character_style_block_melee].address +
					settings_index * (long)sizeof(s_character_melee_settings);
			else
				result = character->style_blocks[_character_style_block_melee].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the wait ranges that the actor's style picks, or NULL. Its bounds are in seconds.
// @retail 0x1e5030
void *actor_get_character_wait_range(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_wait])
				settings_index = style->block_indices[_style_block_index_wait] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_wait].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_wait].count)
				result = character->style_blocks[_character_style_block_wait].address +
					settings_index * (long)sizeof(s_character_wait_range);
			else
				result = character->style_blocks[_character_style_block_wait].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry of the settings for idle animations that the actor's style picks, or NULL.
// @retail 0x1e50c0
void *actor_get_idle_animation_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short settings_index = 0;
		s_ai_style *style = actor_find_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_idle_animation])
				settings_index = style->block_indices[_style_block_index_idle_animation] - 1;
			else
				settings_index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_idle_animation].count > 0)
		{
			if (settings_index < character->style_blocks[_character_style_block_idle_animation].count)
				result = character->style_blocks[_character_style_block_idle_animation].address +
					settings_index * k_character_idle_animation_settings_size;
			else
				result = character->style_blocks[_character_style_block_idle_animation].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// Returns the entry with the firing patterns for a weapon tag from the actor's character or its parents, or NULL.
// Firing patterns have their own weapon table and can come from a different parent than the weapon settings.
// @retail 0x1e5300
void *actor_get_character_firing_pattern_settings(long actor_index, long weapon_tag_index)
{
	void *result = NULL;
	long character_index = actor_datum_get(actor_index)->character_index;
	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		short i = 0;
		while (i < character->weapon_firing_patterns.count)
		{
			s_character_weapon_firing_patterns *entry =
				&((s_character_weapon_firing_patterns *)character->weapon_firing_patterns.address)[i];
			if (entry->weapon_tag_index == weapon_tag_index)
			{
				result = entry;
				goto done;
			}
			i++;
		}
		character_index = character->parent_index;
	}
done:
	return result;
}

/* Returns settings for the active weapon or NULL. For a gunner, actor_find_active_weapon checks
   the weapon holder before the actor's own unit. */
// @retail 0x1e5240
void *actor_get_current_weapon_settings(long actor_index)
{
	void *result = NULL;
	long weapon_index = actor_find_active_weapon(actor_index);

	if (weapon_index != NONE)
		result = actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
	return result;
}

// Returns the settings for a weapon tag from the actor's character or its parents, or NULL.
// @retail 0x1e5280
void *actor_get_character_weapon_settings(long actor_index, long weapon_tag_index)
{
	void *result = NULL;
	long character_index = actor_datum_get(actor_index)->character_index;

	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		short i = 0;

		while (i < character->weapons.count)
		{
			s_character_weapon_settings *entry = &((s_character_weapon_settings *)character->weapons.address)[i];
			if (entry->weapon_tag_index == weapon_tag_index)
			{
				result = entry;
				goto done;
			}
			i++;
		}
		character_index = character->parent_index;
	}
done:
	return result;
}

// Returns the character's throwing rules for the grenade type the actor's unit has selected, or NULL.
// @retail 0x1e5380
void *actor_get_current_grenade_settings(long actor_index)
{
	void *result = NULL;
	s_actor_datum *actor = actor_datum_get(actor_index);
	long unit_index = actor->unit_index;

	if (unit_index != NONE)
	{
		short grenade_type = ai_object_get(unit_index)->selected_grenade_type;
		if (grenade_type != NONE)
			result = character_grenade_settings_get(actor->character_index, grenade_type);
	}
	return result;
}

// Returns the throwing rules for a grenade type from the character or its parents, or NULL.
// @retail 0x1e53e0
void *character_grenade_settings_get(long character_index, short grenade_type)
{
	void *result = NULL;

	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		short i = 0;

		while (i < character->grenades.count)
		{
			s_character_grenade_settings *entry = &((s_character_grenade_settings *)character->grenades.address)[i];
			if (entry->grenade_type == grenade_type)
			{
				result = entry;
				goto done;
			}
			i++;
		}
		character_index = character->parent_index;
	}
done:
	return result;
}

// Returns how far the character turns to aim and to look and how long it keeps a direction, from its own settings or
// its parents', or NULL. s_actor_looking_properties is in actor_aim_and_gaze.cpp.
// @retail 0x1e5160
s_actor_looking_properties *character_looking_settings_get(long character_index)
{
	s_actor_looking_properties *result = NULL;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->looking_settings.count > 0)
			{
				result = (s_actor_looking_properties *)character->looking_settings.address;
				break;
			}
			character_index = character->parent_index;
		}
		while (character_index != NONE);
	}
	return result;
}

// Gets the actor's perception settings for its current situation. The vehicle entry takes precedence
// over the alert level entry. Even a single default entry takes precedence over all of the parent's settings.
// @retail 0x1e51a0
void *actor_get_character_perception_settings(long actor_index)
{
	s_actor_datum *actor = actor_datum_get(actor_index);
	long character_index = actor->character_index;
	void *result = NULL;
	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		if (character->situation_entries.count > _perception_situation_vehicle && actor->vehicle_index != NONE)
		{
			result = character->situation_entries.address +
				_perception_situation_vehicle * (long)sizeof(s_sight_range_settings);
			break;
		}
		if (character->situation_entries.count > _perception_situation_high_alert &&
			actor->alert_state >= k_perception_high_alert_state)
		{
			result = character->situation_entries.address +
				_perception_situation_high_alert * (long)sizeof(s_sight_range_settings);
			break;
		}
		if (character->situation_entries.count > _perception_situation_low_alert &&
			actor->alert_state <= k_alert_baseline)
		{
			result = character->situation_entries.address +
				_perception_situation_low_alert * (long)sizeof(s_sight_range_settings);
			break;
		}
		if (character->situation_entries.count > 0)
		{
			result = character->situation_entries.address;
			break;
		}
		character_index = character->parent_index;
	}
	return result;
}

// Returns the first settings for the given vehicle definition in the actor's character or its parents, or NULL.
// @retail 0x1e5450
s_character_vehicle_entry *actor_get_character_vehicle_entry(long actor_index, long definition_index)
{
	s_character_vehicle_entry *result = NULL;
	long character_index = actor_datum_get(actor_index)->character_index;

	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		short i = 0;

		while (i < character->vehicle_entries.count)
		{
			s_character_vehicle_entry *vehicle = &((s_character_vehicle_entry *)character->vehicle_entries.address)[i];
			if (vehicle->vehicle_definition_index == definition_index)
			{
				result = vehicle;
				goto done;
			}
			i++;
		}

		character_index = character->parent_index;
	}

done:
	return result;
}
