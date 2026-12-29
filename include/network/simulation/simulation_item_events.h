/* The data of events about weapons, projectiles, the Assault bomb and betrayals, as their senders and
   simulation_item_events.cpp share it, and the definition object of each entity type and event in that file.
   simulation_definitions_register enters these objects in the table by which the simulation finds the definition for a
   type number. Their classes are in item_and_device_entities.h and event_definitions.h, except c_device_touch_event,
   which is defined in simulation_item_events.cpp. */

#ifndef SIMULATION_ITEM_EVENTS_H
#define SIMULATION_ITEM_EVENTS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include <string.h>

/* What a detonation plays on the other machines. A combined detonation is the single blast of several shots stuck to
   one biped, with an effect of its own. Only the material effect carries a material index and surface normal. */
enum e_projectile_effect_flags
{
	k_detonation_effect_flag = 1,
	k_combined_detonation_effect_flag = 2,
	k_material_effect_flag = 4,
	k_detonation_sound_flag = 8
};

// A betrayed player asks the host to remove the betrayer. Both player indices are slots without their salts,
// the high bits that tell successive players in one slot apart.
struct s_boot_request
{
	long player_to_remove;
	long requesting_player;
};
CHECK_SIZE(s_boot_request, 8);

/* The host sends the bomb's position and the effect to play, 0 for detonation or 1 for return.
   Each machine selects its own effect tag. The bitstream reads the same bytes as an unsigned
   kind and three coordinates in s_weapon_effect_payload. */
struct s_bomb_effect_event
{
	long kind;
	point3f position;
	s_bomb_effect_event()
	{
		memset(&position, 0, sizeof(position));
	}
};
CHECK_OFFSET(s_bomb_effect_event, position, 4);
CHECK_SIZE(s_bomb_effect_event, 0x10);

/* A client asks to pick up a weapon. The event itself names the two entities, first the unit and then the weapon, so
   this record has neither. The host checks the revision and both inventory slots against the unit's own before allowing
   it. The revision is the unit's inventory version, which advances when its weapons change. */
struct s_weapon_pickup_payload
{
	union
	{
		long weapon_set;
		struct
		{
			short weapon_set_revision;
			char primary_weapon_slot; /* Each hand names an inventory slot from 0 to 3, or NONE. */
			char secondary_weapon_slot;
		};
	};
	/* A _give_weapon_ value from unit_object_type.h. All values 0 to 7 decode. The host accepts only 3 and 4, which add
	   or replace the primary weapon, and 5 and 6, which add or replace the offhand weapon. */
	long pickup_mode;
};
CHECK_OFFSET(s_weapon_pickup_payload, pickup_mode, 4);

/* Dropping and putting away both identify the weapon by hand, slot and definition. The event itself names the unit. */
struct s_weapon_drop_payload
{
	short hand; /* 0 for the main hand, 1 for the offhand */
	short inventory_slot_index; /* 0 to 3, checked against the current hand */
	long definition_index;
};

class c_item_type;
class c_projectile_type;
class c_projectile_attached_event;
class c_projectile_effect_event;
class c_projectile_impact_effect_event;
class c_weapon_type;
class c_weapon_fire_event;
class c_weapon_pickup_event;
class c_weapon_put_away_event;
class c_weapon_drop_event;
class c_weapon_effect_event;
class c_projectile_object_impact_effect_event;
class c_weapon_reload_event;
class c_device_type;
class c_game_engine_event;
class c_game_engine_request_boot_player_event;
class c_device_touch_event;

extern c_item_type g_simulation_entity_item;
extern c_projectile_type g_simulation_entity_projectile;
extern c_projectile_attached_event g_simulation_event_projectile_attached;
extern c_projectile_effect_event g_simulation_event_projectile_effect;
extern c_projectile_impact_effect_event g_simulation_event_projectile_impact_effect;
extern c_weapon_type g_simulation_entity_weapon;
extern c_weapon_fire_event g_simulation_event_weapon_fire;
extern c_weapon_pickup_event g_simulation_event_weapon_pickup;
extern c_weapon_put_away_event g_simulation_event_weapon_put_away;
extern c_weapon_drop_event g_simulation_event_weapon_drop;
extern c_weapon_effect_event g_simulation_event_weapon_effect;
extern c_projectile_object_impact_effect_event g_simulation_event_projectile_object_impact_effect;
extern c_weapon_reload_event g_simulation_event_weapon_reload;
extern c_device_type g_simulation_entity_device;
extern c_game_engine_event g_simulation_event_game_engine;
extern c_game_engine_request_boot_player_event g_simulation_event_boot_player_request;
extern c_device_touch_event g_simulation_event_device_touch;

#endif
