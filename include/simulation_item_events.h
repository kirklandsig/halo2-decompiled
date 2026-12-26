/* Simulation item events. */

#ifndef SIMULATION_ITEM_EVENTS_H
#define SIMULATION_ITEM_EVENTS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_material_effect_flag = 4 };

// The host checks the revision and both inventory slots before allowing a pickup.
struct s_weapon_pickup_payload
{
	union
	{
		long weapon_set;
		struct
		{
			short weapon_set_revision;
			char primary_weapon_slot;
			char secondary_weapon_slot;
		};
	};
	long pickup_mode;
};
CHECK_OFFSET(s_weapon_pickup_payload, pickup_mode, 4);

// Dropping and putting away both identify the weapon by hand, slot and definition.
struct s_weapon_drop_payload
{
	short hand;
	short inventory_slot_index;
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
