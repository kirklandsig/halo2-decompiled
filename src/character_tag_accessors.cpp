// @flags /O2 /Gr
/* The accessors of a character tag (include/character_tag_accessors.h). Each goes through the character and
   the ones it inherits from until it finds what it looks for: a block that is not empty, or in a keyed block
   the element for a weapon, a grenade type or a vehicle. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "actor_styles.h"
#include "squads.h"
#include "character_tag_accessors.h"
#include "actor_unit_management.h"

/* Slots in s_ai_style::block_indices (slot 9 selects weapon range overrides in actor_styles.cpp). */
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

/* Slots in s_character_definition::style_blocks. */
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

#define k_character_swarm_settings_size 0x28
#define k_character_wait_range_size 0x8
#define k_character_crouch_settings_size 0x10
#define k_character_melee_settings_size 0x40
#define k_character_evasion_settings_size 0x14
#define k_character_cover_settings_size 0x40
#define k_character_retreat_settings_size 0x4c
#define k_character_tracking_settings_size 0x14
#define k_character_search_settings_size 0x24
#define k_character_idle_animation_settings_size 0xc

/* Alert state cutoffs and entry indices in s_character_definition::situation_entries. */
enum
{
	k_perception_low_alert_state = 1,
	k_perception_high_alert_state = 4
};

#define _perception_situation_vehicle 1
#define _perception_situation_high_alert 2
#define _perception_situation_low_alert 3

/* The character's general settings; the first byte holds flags. Like the next six, it gives 0 if neither the
   character nor any that it inherits from has the block. */
// @retail 0x1e4990
long character_general_settings_get(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->general_settings.count > 0)
			{
				result = (long)character->general_settings.address;
				break;
			}
			character_index = character->parent_index;
		} while (character_index != NONE);
	}
	return result;
}

/* the values per difficulty that squad_get_character_substitution_chance uses to replace the character */
// @retail 0x1e49d0
long character_get_difficulty_values(long character_index)
{
	long result = 0;
	if (character_index != NONE)
	{
		do
		{
			s_character_definition *character = character_definition_get(character_index);
			if (character->difficulty_values.count > 0)
			{
				result = (long)character->difficulty_values.address;
				break;
			}
			character_index = character->parent_index;
		} while (character_index != NONE);
	}
	return result;
}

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
		} while (character_index != NONE);
	}
	return result;
}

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
		} while (character_index != NONE);
	}
	return result;
}

/* two durations in seconds */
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
		} while (character_index != NONE);
	}
	return result;
}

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
		} while (character_index != NONE);
	}
	return result;
}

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
		} while (character_index != NONE);
	}
	return result;
}

/* These ten lookups search the character and its parents for the first nonempty block, or return NULL.
   A nonzero style choice is one-based. Zero selects default_index. Without a style or if
   the index reaches or exceeds the block count, the actor uses the first element. */
// @retail 0x1e4b50
void *actor_get_character_swarm_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_swarm])
				index = style->block_indices[_style_block_index_swarm] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_swarm].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_swarm].count)
				result = character->style_blocks[_character_style_block_swarm].address + index * k_character_swarm_settings_size;
			else
				result = character->style_blocks[_character_style_block_swarm].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4be0
void *actor_get_character_crouch_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_crouch])
				index = style->block_indices[_style_block_index_crouch] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_crouch].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_crouch].count)
				result = character->style_blocks[_character_style_block_crouch].address + index * k_character_crouch_settings_size;
			else
				result = character->style_blocks[_character_style_block_crouch].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4c70
void *actor_get_character_evasion_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_evasion])
				index = style->block_indices[_style_block_index_evasion] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_evasion].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_evasion].count)
				result = character->style_blocks[_character_style_block_evasion].address + index * k_character_evasion_settings_size;
			else
				result = character->style_blocks[_character_style_block_evasion].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4d10
void *actor_get_character_cover_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_cover])
				index = style->block_indices[_style_block_index_cover] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_cover].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_cover].count)
				result = character->style_blocks[_character_style_block_cover].address + index * k_character_cover_settings_size;
			else
				result = character->style_blocks[_character_style_block_cover].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4db0
void *actor_get_character_tracking_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_tracking])
				index = style->block_indices[_style_block_index_tracking] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_tracking].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_tracking].count)
				result = character->style_blocks[_character_style_block_tracking].address + index * k_character_tracking_settings_size;
			else
				result = character->style_blocks[_character_style_block_tracking].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4e50
void *actor_get_character_search_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_search])
				index = style->block_indices[_style_block_index_search] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_search].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_search].count)
				result = character->style_blocks[_character_style_block_search].address + index * k_character_search_settings_size;
			else
				result = character->style_blocks[_character_style_block_search].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4ef0
void *actor_get_character_retreat_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_retreat])
				index = style->block_indices[_style_block_index_retreat] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_retreat].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_retreat].count)
				result = character->style_blocks[_character_style_block_retreat].address + index * k_character_retreat_settings_size;
			else
				result = character->style_blocks[_character_style_block_retreat].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e4f90
void *actor_get_character_melee_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_melee])
				index = style->block_indices[_style_block_index_melee] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_melee].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_melee].count)
				result = character->style_blocks[_character_style_block_melee].address + index * k_character_melee_settings_size;
			else
				result = character->style_blocks[_character_style_block_melee].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the range of seconds that the wait behavior lasts */
// @retail 0x1e5030
void *actor_get_character_wait_range(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_wait])
				index = style->block_indices[_style_block_index_wait] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_wait].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_wait].count)
				result = character->style_blocks[_character_style_block_wait].address + index * k_character_wait_range_size;
			else
				result = character->style_blocks[_character_style_block_wait].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

// @retail 0x1e50c0
void *actor_get_idle_animation_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = NULL;

	while (character_index != NONE)
	{
		short index = 0;
		s_ai_style *style = (s_ai_style *)actor_get_style(actor_index);
		if (style)
		{
			if (style->block_indices[_style_block_index_idle_animation])
				index = style->block_indices[_style_block_index_idle_animation] - 1;
			else
				index = style->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->style_blocks[_character_style_block_idle_animation].count > 0)
		{
			if (index < character->style_blocks[_character_style_block_idle_animation].count)
				result = character->style_blocks[_character_style_block_idle_animation].address + index * k_character_idle_animation_settings_size;
			else
				result = character->style_blocks[_character_style_block_idle_animation].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the firing patterns of the actor's character for a weapon tag, or NULL */
// @retail 0x1e5300
void *actor_get_character_firing_pattern_settings(long actor_index, long weapon_tag_index)
{
	void *result = NULL;
	long character_index = actor_datum_get(actor_index)->character_index;
	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		short i = 0;
		while (i < character->weapon_extras.count)
		{
			s_character_weapon_extra *entry = &((s_character_weapon_extra *)character->weapon_extras.address)[i];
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

/* the settings of the actor's character for a weapon tag, or NULL */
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

/* the settings of the actor's character for the type of grenade its unit has selected, or NULL */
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

struct s_actor_looking_properties;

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
		} while (character_index != NONE);
	}
	return result;
}

/* The perception settings of the actor's character for its situation: the second entry in a vehicle, the
   third at alert state 4 or more, the fourth at alert state 1 or less, else the first. An entry that the
   block is too short for is passed over. */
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
			result = character->situation_entries.address + _perception_situation_vehicle * k_character_situation_entry_size;
			break;
		}
		if (character->situation_entries.count > _perception_situation_high_alert && actor->alert_state >= k_perception_high_alert_state)
		{
			result = character->situation_entries.address + _perception_situation_high_alert * k_character_situation_entry_size;
			break;
		}
		if (character->situation_entries.count > _perception_situation_low_alert && actor->alert_state <= k_perception_low_alert_state)
		{
			result = character->situation_entries.address + _perception_situation_low_alert * k_character_situation_entry_size;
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

/* the settings of the actor's character for a vehicle, by the tag index of the vehicle's definition, or
   NULL */
// @retail 0x1e5450
s_tag_element *actor_get_character_vehicle_entry(long actor_index, long definition_index)
{
	s_tag_element *result = NULL;
	long character_index = actor_datum_get(actor_index)->character_index;

	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		short i = 0;

		while (i < character->vehicle_entries.count)
		{
			s_tag_element *element = &((s_tag_element *)character->vehicle_entries.address)[i];
			if (element->key == definition_index)
			{
				result = element;
				goto done;
			}
			i++;
		}

		character_index = character->parent_index;
	}

done:
	return result;
}
