/* The simulation registers items, projectiles, weapons and devices along with events for handling
   weapons, using devices, reporting hits and enforcing game rules. */

#ifndef SIMULATION_ITEM_EVENTS_H
#define SIMULATION_ITEM_EVENTS_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include <string.h>

/* Only the material effect carries a material index and surface normal. */
enum e_projectile_effect_flags
{
	k_detonation_effect_flag = 1,
	k_combined_detonation_effect_flag = 2,
	k_material_effect_flag = 4,
	k_detonation_sound_flag = 8
};

// Both player indices travel without their salts.
struct s_boot_request
{
	long player_to_remove;
	long requesting_player;
};
CHECK_SIZE(s_boot_request, 8);

/* The host sends the bomb's position and effect kind. Each machine selects its own effect tag.
   The bitstream reads the same bytes as an unsigned kind and three coordinates in s_weapon_effect_payload. */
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

/* The host checks the revision and both inventory slots before allowing a pickup. */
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
	long pickup_mode; /* All values 0 to 7 decode. The host accepts only 3 to 6. */
};
CHECK_OFFSET(s_weapon_pickup_payload, pickup_mode, 4);

/* Dropping and putting away both identify the weapon by hand, slot and definition. */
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
