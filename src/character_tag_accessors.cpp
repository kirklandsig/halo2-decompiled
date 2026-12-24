// @flags /O2 /Gr
/* The accessors of a character tag (include/character_tag_accessors.h). Each goes through the character and
   the ones it inherits from until it finds what it looks for: a block that is not empty, or in a keyed block
   the element for a weapon, a grenade type or a vehicle. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "actor_character_variants.h"
#include "squads.h"
#include "character_tag_accessors.h"

void *character_grenade_settings_get(long character_index, short grenade_type);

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

/* This and the next nine get an actor's element of one of the variant_blocks: the one that the actor's
   variant picks or, if it picks none, the variant's default. Without a variant, or when the block has no such
   element, it is the first. NULL if neither the character nor any that it inherits from has the block. Here:
   the settings for swarms (block 0). */
// @retail 0x1e4b50
void *actor_get_character_swarm_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[10])
				index = variant->block_indices[10] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[0].count > 0)
		{
			if (index < character->variant_blocks[0].count)
				result = character->variant_blocks[0].address + index * 0x28;
			else
				result = character->variant_blocks[0].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for crouching (block 2) */
// @retail 0x1e4be0
void *actor_get_character_crouch_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[0])
				index = variant->block_indices[0] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[2].count > 0)
		{
			if (index < character->variant_blocks[2].count)
				result = character->variant_blocks[2].address + index * 0x10;
			else
				result = character->variant_blocks[2].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for evasion (block 4) */
// @retail 0x1e4c70
void *actor_get_character_evasion_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[1])
				index = variant->block_indices[1] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[4].count > 0)
		{
			if (index < character->variant_blocks[4].count)
				result = character->variant_blocks[4].address + index * 0x14;
			else
				result = character->variant_blocks[4].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for taking cover (block 5) */
// @retail 0x1e4d10
void *actor_get_character_cover_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[2])
				index = variant->block_indices[2] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[5].count > 0)
		{
			if (index < character->variant_blocks[5].count)
				result = character->variant_blocks[5].address + index * 0x40;
			else
				result = character->variant_blocks[5].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for tracking a target (block 7) */
// @retail 0x1e4db0
void *actor_get_character_tracking_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[3])
				index = variant->block_indices[3] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[7].count > 0)
		{
			if (index < character->variant_blocks[7].count)
				result = character->variant_blocks[7].address + index * 0x14;
			else
				result = character->variant_blocks[7].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for searching (block 8) */
// @retail 0x1e4e50
void *actor_get_character_search_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[4])
				index = variant->block_indices[4] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[8].count > 0)
		{
			if (index < character->variant_blocks[8].count)
				result = character->variant_blocks[8].address + index * 0x24;
			else
				result = character->variant_blocks[8].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for retreat (block 6) */
// @retail 0x1e4ef0
void *actor_get_character_retreat_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[5])
				index = variant->block_indices[5] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[6].count > 0)
		{
			if (index < character->variant_blocks[6].count)
				result = character->variant_blocks[6].address + index * 0x4c;
			else
				result = character->variant_blocks[6].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for melee attacks (block 3) */
// @retail 0x1e4f90
void *actor_get_character_melee_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[6])
				index = variant->block_indices[6] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[3].count > 0)
		{
			if (index < character->variant_blocks[3].count)
				result = character->variant_blocks[3].address + index * 0x40;
			else
				result = character->variant_blocks[3].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the range of seconds that the wait behavior lasts (block 1) */
// @retail 0x1e5030
void *actor_get_character_wait_range(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[7])
				index = variant->block_indices[7] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[1].count > 0)
		{
			if (index < character->variant_blocks[1].count)
				result = character->variant_blocks[1].address + index * 0x8;
			else
				result = character->variant_blocks[1].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the settings for idle animations (block 9) */
// @retail 0x1e50c0
void *actor_get_idle_animation_settings(long actor_index)
{
	long character_index = actor_datum_get(actor_index)->character_index;
	void *result = 0;

	while (character_index != NONE)
	{
		short index = 0;
		s_character_variant *variant = (s_character_variant *)actor_get_character_variant(actor_index);
		if (variant)
		{
			if (variant->block_indices[8])
				index = variant->block_indices[8] - 1;
			else
				index = variant->default_index;
		}

		s_character_definition *character = character_definition_get(character_index);
		if (character->variant_blocks[9].count > 0)
		{
			if (index < character->variant_blocks[9].count)
				result = character->variant_blocks[9].address + index * 0xc;
			else
				result = character->variant_blocks[9].address;
			break;
		}
		character_index = character->parent_index;
	}

	return result;
}

/* the firing patterns of the actor's character for a weapon tag, or NULL */
// @retail 0x1e5300
void *actor_get_character_weapon_extra(long actor_index, long weapon_tag_index)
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

/* the settings of the actor's character for the weapon that the actor holds, or NULL */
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
void *actor_get_character_situation_entry(long actor_index)
{
	s_actor_datum *actor = actor_datum_get(actor_index);
	long character_index = actor->character_index;
	void *result = NULL;
	while (character_index != NONE)
	{
		s_character_definition *character = character_definition_get(character_index);
		if (character->situation_entries.count > 1 && actor->vehicle_index != NONE)
		{
			result = character->situation_entries.address + 1 * k_character_situation_entry_size;
			break;
		}
		if (character->situation_entries.count > 2 && actor->alert_state >= 4)
		{
			result = character->situation_entries.address + 2 * k_character_situation_entry_size;
			break;
		}
		if (character->situation_entries.count > 3 && actor->alert_state <= 1)
		{
			result = character->situation_entries.address + 3 * k_character_situation_entry_size;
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

		while (i < character->object_entries.count)
		{
			s_tag_element *element = &((s_tag_element *)character->object_entries.address)[i];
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
