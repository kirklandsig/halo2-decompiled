// The built-in settings in g_network_configuration govern sessions, matchmaking, simulation,
// bandwidth control and voice chat. The online file network_configuration.dat can replace them.
// Most times are in milliseconds and most bandwidths are in bits per second.
#include "simulation_types.h"
#include "base_definitions.h"
#include "network_configuration_records.h"
#include <string.h>

// @flags /O2 /arch:SSE /Gr

s_network_configuration g_network_configuration;

void network_configuration_set_event_defaults();
void network_configuration_set_entity_creation_defaults();
void network_configuration_set_entity_update_defaults();
void network_configuration_set_observer_defaults();
void network_configuration_set_simulation_defaults();

// Sets the default priorities and timeouts of the 26 kinds of simulation events.
// Kinds 16 to 25 have a fixed priority. For the others, the event handler receives a distance
// limit and supplies a fraction between the minimum and maximum priorities.
// @retail 0x66db0
void network_configuration_set_event_defaults()
{
	g_network_configuration.simulation_event_settings[_simulation_event_player_boot].fixed_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_player_boot].send_timeout = 10000;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_pickup].fixed_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_pickup].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_entry].fixed_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_entry].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_grenade_release].fixed_priority = 0.6f;
	g_network_configuration.simulation_event_settings[_simulation_event_grenade_release].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_melee_damage].fixed_priority = 0.6f;
	g_network_configuration.simulation_event_settings[_simulation_event_melee_damage].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_device_touch].fixed_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_device_touch].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_flip].fixed_priority = 0.6f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_flip].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_trick].fixed_priority = 0.35f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_trick].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_put_away].fixed_priority = 0.7f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_put_away].send_timeout = -1;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_drop].fixed_priority = 0.7f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_drop].send_timeout = -1;
	g_network_configuration.simulation_event_settings[_simulation_event_melee_start].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_melee_start].minimum_priority = 0.5f;
	g_network_configuration.simulation_event_settings[_simulation_event_melee_start].maximum_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_melee_start].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].minimum_priority = 0.5f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].maximum_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_exit].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_grenade_start].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_grenade_start].minimum_priority = 0.5f;
	g_network_configuration.simulation_event_settings[_simulation_event_grenade_start].maximum_priority = 0.75f;
	g_network_configuration.simulation_event_settings[_simulation_event_grenade_start].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_fire].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_fire].minimum_priority = 0.35f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_fire].maximum_priority = 0.7f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_fire].send_timeout = 1500;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_reload].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_reload].minimum_priority = 0.3f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_reload].maximum_priority = 0.7f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_reload].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_effect].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_effect].minimum_priority = 0.2f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_effect].maximum_priority = 0.7f;
	g_network_configuration.simulation_event_settings[_simulation_event_weapon_effect].send_timeout = 1000;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_board].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_board].minimum_priority = 0.2f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_board].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_vehicle_board].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_attached].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_attached].minimum_priority = 0.2f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_attached].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_attached].send_timeout = -1;
	g_network_configuration.simulation_event_settings[_simulation_event_damage_aftermath].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_damage_aftermath].minimum_priority = 0.25f;
	g_network_configuration.simulation_event_settings[_simulation_event_damage_aftermath].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_damage_aftermath].send_timeout = 3000;
	g_network_configuration.simulation_event_settings[_simulation_event_game_engine].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_game_engine].minimum_priority = 0.15f;
	g_network_configuration.simulation_event_settings[_simulation_event_game_engine].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_game_engine].send_timeout = 3000;
	g_network_configuration.simulation_event_settings[_simulation_event_pickup].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_pickup].minimum_priority = 0.15f;
	g_network_configuration.simulation_event_settings[_simulation_event_pickup].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_pickup].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_section_damage].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_section_damage].minimum_priority = 0.1f;
	g_network_configuration.simulation_event_settings[_simulation_event_section_damage].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_section_damage].send_timeout = 3000;
	g_network_configuration.simulation_event_settings[_simulation_event_surface_damage].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_surface_damage].minimum_priority = 0.1f;
	g_network_configuration.simulation_event_settings[_simulation_event_surface_damage].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_surface_damage].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_effect].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_effect].minimum_priority = 0.1f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_effect].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_effect].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_impact].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_impact].minimum_priority = 0.1f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_impact].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_impact].send_timeout = 5000;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_object_impact].maximum_distance = 100.0f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_object_impact].minimum_priority = 0.1f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_object_impact].maximum_priority = 0.73f;
	g_network_configuration.simulation_event_settings[_simulation_event_projectile_object_impact].send_timeout = 5000;
}

// Sets the default weights and distances that rank the creation of each of the 17 kinds of entity. Kinds 0
// to 5 and 7 have a fixed priority.
// @retail 0x67090
void network_configuration_set_entity_creation_defaults()
{
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].fixed_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].minimum_creation_priority = 0.5f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].maximum_creation_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].minimum_creation_priority = 0.5f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].maximum_creation_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].minimum_creation_priority = 0.4f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].maximum_creation_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].minimum_creation_priority = 0.35f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].maximum_creation_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].minimum_creation_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].maximum_creation_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].minimum_creation_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].maximum_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].minimum_creation_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].maximum_creation_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].minimum_creation_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].maximum_creation_priority = 0.65f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].minimum_creation_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].maximum_creation_priority = 0.65f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].creation_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].minimum_creation_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].maximum_creation_priority = 0.65f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].creation_maximum_distance = 100.0f;
}

// Sets the default distances, periods and weights that rank the updates of each kind of entity.
// @retail 0x67200
void network_configuration_set_entity_update_defaults()
{
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_slayer_globals].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_ctf_globals].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_oddball_globals].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_king_globals].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_territories_globals].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_juggernaut_globals].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].minimum_early_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].minimum_due_priority = 0.35f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_statborg].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].minimum_early_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].minimum_due_priority = 0.35f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_game_engine_player].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].maximum_update_time = 800;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].maximum_early_priority = 0.55f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].minimum_early_priority = 0.32f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].maximum_due_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].minimum_due_priority = 0.55f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].stale_update_priority = 0.83f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].observer_unit_priority = 0.9f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].death_update_priority = 0.9f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_unit].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].maximum_update_time = 800;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].maximum_early_priority = 0.55f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].minimum_early_priority = 0.25f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].maximum_due_priority = 0.7f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].minimum_due_priority = 0.55f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].stale_update_priority = 0.83f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].driven_vehicle_bonus = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_vehicle].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].maximum_update_time = 500;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].maximum_early_priority = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].minimum_early_priority = 0.3f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].maximum_due_priority = 0.73f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].minimum_due_priority = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].stale_update_priority = 0.82f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_projectile].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].low_relevance_threshold = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].minimum_update_time = 200;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].maximum_early_priority = 0.23f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].minimum_early_priority = 0.13f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].minimum_due_priority = 0.23f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_device].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].low_relevance_threshold = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].minimum_update_time = 200;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].maximum_early_priority = 0.23f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].minimum_early_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].maximum_due_priority = 0.72f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].stale_update_priority = 0.82f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_weapon].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].low_relevance_threshold = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].minimum_update_time = 200;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].maximum_early_priority = 0.23f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].minimum_early_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].minimum_due_priority = 0.3f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].stale_update_priority = 0.82f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_item].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].low_relevance_threshold = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].minimum_update_time = 200;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].maximum_early_priority = 0.23f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].minimum_early_priority = 0.1f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].maximum_due_priority = 0.67f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].minimum_due_priority = 0.3f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].stale_update_priority = 0.82f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_generic].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].maximum_due_priority = 0.63f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_turret].update_maximum_distance = 100.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].high_relevance_threshold = 1.0f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].low_relevance_threshold = 0.6f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].minimum_update_time = 0;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].maximum_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].maximum_early_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].minimum_early_priority = 0.05f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].stale_update_time = 1000;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].maximum_due_priority = 0.63f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].minimum_due_priority = 0.2f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].stale_update_priority = 0.8f;
	g_network_configuration.simulation_entity_settings[_simulation_entity_breakable_surface_group].update_maximum_distance = 100.0f;
}

// Distance and aim affect how much an update matters to a player. These defaults also set
// the limits for connection quality levels and the retry counts and timeouts for joining players.
// @retail 0x678d0
void network_configuration_set_simulation_defaults()
{
	g_network_configuration.first_zoom_facing_cosine = 0.994f;
	g_network_configuration.first_zoom_relevance = 0.95f;
	g_network_configuration.second_zoom_facing_cosine = 0.999f;
	g_network_configuration.second_zoom_relevance = 1.0f;
	g_network_configuration.control_relevance_distance = 100.0f;
	g_network_configuration.fast_update_relevance = 1.0f;
	g_network_configuration.slow_update_relevance = 0.6f;
	g_network_configuration.minimum_control_update_time = 0;
	g_network_configuration.maximum_control_update_time = 1000;
	g_network_configuration.full_relevance_radius = 1.0f;
	g_network_configuration.full_relevance_cosine = 0.99f;
	g_network_configuration.minimum_facing_cosine = 0.5f;
	g_network_configuration.nearby_relevance_radius = 5.0f;
	g_network_configuration.quality_level_count = 6;
	g_network_configuration.best_delay_time = 60;
	g_network_configuration.worst_delay_time = 800;
	g_network_configuration.best_packet_rate = 20;
	g_network_configuration.worst_packet_rate = 2;
	g_network_configuration.best_receive_rate = 30;
	g_network_configuration.worst_receive_rate = 6;
	g_network_configuration.best_loss_percent = 0;
	g_network_configuration.worst_loss_percent = 20;
	g_network_configuration.results_update_time = 10000;
	g_network_configuration.control_expiry_time = 2.0f;
	g_network_configuration.maximum_join_buffer_count = 8;
	g_network_configuration.simulation_join_time = 60000;
	g_network_configuration.state_send_attempt_count = 3;
	g_network_configuration.state_send_retry_time = 2000;
	g_network_configuration.maximum_failed_join_count = 5;
	g_network_configuration.client_recovery_time = 180000;
	network_configuration_set_event_defaults();
	network_configuration_set_entity_creation_defaults();
	network_configuration_set_entity_update_defaults();
}

// Sets the network observer's default channel timeouts, bandwidth probes and rate limits.
// @retail 0x67a40
void network_configuration_set_observer_defaults()
{
	g_network_configuration.observer.address_attempt_count = 1;
	g_network_configuration.observer.address_lookup_time = 0;
	g_network_configuration.observer.connect_attempt_count = 3;
	g_network_configuration.observer.initial_connect_time = 0;
	g_network_configuration.observer.first_connect_retry_time = 500;
	g_network_configuration.observer.second_connect_retry_time = 500;
	g_network_configuration.observer.reconnect_attempt_count = 4;
	g_network_configuration.observer.initial_reconnect_time = 500;
	g_network_configuration.observer.first_reconnect_retry_time = 500;
	g_network_configuration.observer.second_reconnect_retry_time = 1000;
	g_network_configuration.observer.third_reconnect_retry_time = 2000;
	g_network_configuration.observer.closed_channel_retry_time = 15000;
	g_network_configuration.observer.host_send_idle_time = 1000;
	g_network_configuration.observer.recent_send_time = 2000;
	g_network_configuration.observer.reliable_send_recency_time = 500;
	g_network_configuration.observer.acknowledgement_wait_time = 2000;
	g_network_configuration.observer.sustained_send_time = 4000;
	g_network_configuration.observer.blocked_channel_wait_time = 1000;
	g_network_configuration.observer.unused_channel_wait_time = 5000;
	g_network_configuration.observer.receive_silence_time = 10000;
	g_network_configuration.observer.reliable_window_threshold = 0.5f;
	g_network_configuration.observer.minimum_pacing_time = 1.0f;
	g_network_configuration.observer.maximum_pacing_time = 30.0f;
	g_network_configuration.observer.packet_rate_count = 7;
	g_network_configuration.observer.full_frame_rate_scale = 1.0f;
	g_network_configuration.observer.two_thirds_rate_scale = 0.6666667f;
	g_network_configuration.observer.half_frame_rate_scale = 0.5f;
	g_network_configuration.observer.third_frame_rate_scale = 0.33333334f;
	g_network_configuration.observer.quarter_frame_rate_scale = 0.25f;
	g_network_configuration.observer.fifth_frame_rate_scale = 0.2f;
	g_network_configuration.observer.tenth_frame_rate_scale = 0.1f;
	g_network_configuration.observer.minimum_burst_bytes = 200;
	g_network_configuration.observer.active_callback_voice_share = 0.25f;
	g_network_configuration.observer.inactive_callback_voice_share = 0.5f;
	g_network_configuration.observer.standalone_voice_share = 0.75f;
	g_network_configuration.observer.voice_packet_rate = 12.0f;
	g_network_configuration.observer.value1594 = 2000;
	g_network_configuration.observer.traffic_window_time = 2000;
	g_network_configuration.observer.outcome_sample_count = 30;
	g_network_configuration.observer.maximum_sample_span_time = 4000;
	g_network_configuration.observer.late_message_fraction = 0.5f;
	g_network_configuration.observer.standard_payload_bytes = 64;
	g_network_configuration.observer.callback_payload_bytes = 96;
	g_network_configuration.observer.target_frame_fraction = 0.33333334f;
	g_network_configuration.observer.minimum_observer_bandwidth = 10240;
	g_network_configuration.observer.budget_update_time = 1000;
	g_network_configuration.observer.congested_channel_fraction = 0.5f;
	g_network_configuration.observer.congested_check_count = 3;
	g_network_configuration.observer.congestion_reduction_step = 40;
	g_network_configuration.observer.budget_reduction_wait_time = 5000;
	g_network_configuration.observer.uncongested_check_count = 15;
	g_network_configuration.observer.maximum_check_count = 100;
	g_network_configuration.observer.initial_budget_reserve = 50;
	g_network_configuration.observer.minimum_shared_budget = 50;
	g_network_configuration.observer.budget_growth_margin = 15;
	g_network_configuration.observer.budget_growth_step = 8;
	g_network_configuration.observer.reads_rates_at_limit = 1;
	g_network_configuration.observer.probe_round_time = 2000;
	g_network_configuration.observer.minimum_channel_budget = 4096;
	g_network_configuration.observer.maximum_probe_budget = 71680;
	g_network_configuration.observer.startup_window_time = 1000;
	g_network_configuration.observer.initial_channel_budget = 30720;
	g_network_configuration.observer.unmeasured_budget_cap = 122880;
	g_network_configuration.observer.measured_budget_cap = 512000;
	g_network_configuration.observer.startup_channel_floor = 8192;
	g_network_configuration.observer.value1608 = 40;
	g_network_configuration.observer.initial_delay_floor_time = 320;
	g_network_configuration.observer.delay_smoothing_shift = 3;
	g_network_configuration.observer.loss_window_count = 32;
	g_network_configuration.observer.backoff_loss_fraction = 0.1f;
	g_network_configuration.observer.backoff_delay_multiplier = 4;
	g_network_configuration.observer.backoff_budget_scale = 0.8f;
	g_network_configuration.observer.loss_penalty_increment = 10;
	g_network_configuration.observer.loss_penalty_threshold = 21;
	g_network_configuration.observer.maximum_probe_increment = 3072;
	g_network_configuration.observer.probe_growth_fraction = 0.2f;
	g_network_configuration.observer.maximum_channel_reduction = 5120;
	g_network_configuration.observer.channel_reduction_fraction = 0.3f;
	g_network_configuration.observer.bandwidth_cycle_time = 5000;
	g_network_configuration.observer.probe_readiness_time = 1500;
	g_network_configuration.observer.rate_measurement_time = 1500;
	g_network_configuration.observer.bandwidth_smoothing_shift = 3;
	g_network_configuration.observer.busiest_channel_margin = 6144;
	g_network_configuration.observer.shared_reduction_wait_time = 20000;
	g_network_configuration.observer.qualifying_receive_rate = 30720;
	g_network_configuration.observer.qualifying_channel_fraction = 0.75f;
	g_network_configuration.observer.measurement_hold_time = 60000;
	g_network_configuration.observer.maximum_probe_count = 6;
	g_network_configuration.observer.probe_channel_fraction = 0.5f;
	g_network_configuration.observer.maximum_probe_priority = 20.0f;
	g_network_configuration.observer.probe_priority_gain = 0;
	g_network_configuration.observer.probe_budget_penalty = 0.000390625f;
	g_network_configuration.observer.default_probe_tolerance_time = 160;
	g_network_configuration.observer.callback_probe_tolerance_time = 40;
	g_network_configuration.observer.callback_reduction_tolerance_time = 120;
	g_network_configuration.observer.reduction_failure_count = 3;
	g_network_configuration.observer.baseline_failure_count = 10;
	g_network_configuration.observer.baseline_delay_step_time = 10;
	g_network_configuration.observer.constrained_cycle_count = 3;
	g_network_configuration.observer.probe_reset_wait_time = 8000;
}

// Converts to an integer using the processor's current rounding mode.
__forceinline long real_round_to_long(real value)
{
	long result;

	__asm
	{
		fld value
		fistp result
	}
	return result;
}

// The observer uses these bandwidth thresholds to limit direct voice recipients.
// Zero or one recipient requires no minimum. Larger counts require the base plus 12288 bits
// per second for each recipient after the first.
__forceinline void network_configuration_levels_initialize(s_network_configuration_levels *levels, long base)
{
	levels->base = base;
	for (long i = 0; i <= 16; i++)
	{
		if (i <= 1)
		{
			levels->values[i] = 0;
		}
		else
		{
			levels->values[i] = levels->base + (i - 1) * real_round_to_long(12288.0f);
		}
	}
}

// Settings without an explicit default keep the zero value from the initial clear.
// @retail 0x66330
void network_configuration_set_defaults()
{
	s_network_configuration *configuration = &g_network_configuration;
	long i;
	long j;

	memset(configuration, 0, sizeof(*configuration));

	configuration->sample_trim_fraction = 0.25f;
	configuration->minimum_sample_count = 2;
	configuration->bandwidth_reserve = 20480;
	configuration->minimum_bandwidth_estimate = 51200;
	configuration->minimum_measurement_time = 300000;
	configuration->maximum_over_threshold_fraction = 0.5f;
	configuration->probe_grace_count = 5;
	configuration->probe_growth_margin = 65536;
	configuration->estimate_growth_step = 32768;
	configuration->host_bandwidth_weight = 1.0172526e-05f;
	configuration->host_latency_scale = 0.0125f;
	configuration->host_latency_exponent = 2.0f;

	/* Through four players the per-player rates stay constant. Starting at five, the higher
	   rates apply to every player after the first. */
	for (i = 0; i <= 16; i++)
	{
		long value40;
		long value84;

		if (i <= 1)
		{
			value40 = 0;
			value84 = 0;
		}
		else
		{
			long step40;
			long step84;

			if (i < 4)
			{
				step40 = 8192;
				step84 = 40960;
			}
			else
			{
				real t = (i - 4) * 0.083333336f;
				step40 = real_round_to_long(t * 9216.0f + 8192.0f);
				step84 = real_round_to_long(t * 30720.0f + 40960.0f);
			}
			value40 = (i - 1) * step40 + 15360;
			value84 = (i - 1) * step84 + 61440;
		}
		configuration->player_bandwidth_thresholds[i] = value40;
		configuration->host_bandwidth_caps[i] = value84;
	}
	configuration->minimum_host_player_count = 8;
	configuration->minimum_host_upload = 131072;
	configuration->minimum_host_download = 131072;
	configuration->host_bandwidth_margin = 10240;
	configuration->search_upload_threshold = 262144;
	configuration->search_download_threshold = 262144;
	configuration->minimum_relay_upload = 131072;
	configuration->minimum_relay_download = 131072;

	network_configuration_levels_initialize(&configuration->levels[1], 35840);
	network_configuration_levels_initialize(&configuration->levels[0], 25600);

	configuration->party_departure_time = 10000;
	configuration->party_transfer_time = 10000;
	configuration->join_reservation_time = 3000;
	configuration->join_target_retry_time = 100;
	configuration->join_cancel_retry_time = 100;
	configuration->join_probe_bandwidth = 65536;
	configuration->match_transfer_time = 10000;
	configuration->extra_gather_time = 60000;
	configuration->base_search_time = 240000;
	configuration->extra_search_time = 60000;
	configuration->pending_request_count = 6;
	configuration->admission_wait_time = 8;
	configuration->match_departure_time = 10000;
	configuration->is_strict_nat_restricted = false;
	configuration->strict_nat_search_count = 5;
	configuration->maximum_search_result_count = 150;
	configuration->value1bc = 3;
	configuration->initial_search_score = 200;
	configuration->final_search_score = 100;
	configuration->rewarded_level_gap = 4;
	configuration->equal_level_bonus = 100;
	configuration->level_bonus_baseline = 25;
	configuration->exact_fit_bonus = 50;
	configuration->maximum_scored_session_time = 180;
	configuration->session_age_weight = 2.0;
	configuration->host_upgrade_bonus = 100;
	configuration->latency_scores[0] = 100;
	configuration->latency_scores[1] = 80;
	configuration->latency_scores[2] = 50;
	configuration->latency_scores[3] = 0;
	configuration->latency_scores[4] = -100;
	configuration->latency_scores[5] = -200;
	configuration->latency_scores[6] = -200;
	configuration->latency_scores[7] = -200;
	configuration->latency_scores[8] = -200;
	configuration->latency_scores[9] = -200;

	/* Matchmaking awards 100 points for a language match in languages 1, 6 and 7.
	   A mismatch costs 100 points if either language is in that group and 50 otherwise. */
	bool flags[9];
	memset(flags, 0, sizeof(flags));
	flags[1] = true;
	flags[6] = true;
	flags[7] = true;
	memset(configuration->language_scores, 0, sizeof(configuration->language_scores));
	for (i = 0; i < 9; i++)
	{
		for (j = 0; j < 9; j++)
		{
			long value;

			if (flags[i])
			{
				value = j == i ? 100 : -100;
			}
			else if (j == i)
			{
				value = 0;
			}
			else
			{
				value = flags[j] ? -100 : -50;
			}
			configuration->language_scores[i][j] = value;
			configuration->language_scores[j][i] = value;
		}
	}

	configuration->partial_results_wait_time = 5000;
	configuration->search_probe_bandwidth = 65536;
	configuration->search_probe_expiry_time = 20000;
	configuration->missing_player_wait_time = 10000;
	configuration->maximum_wait_bonus = 100;
	configuration->request_wait_weight = 5;
	configuration->party_team_bonus = 100;
	configuration->rating_gap_penalty = 50;
	configuration->round_registration_time = 300;

	/* These tables score wins and losses against one opponent. The index is the player's level minus the
	   opponent's, plus 127. */
	memset(configuration->win_points, 0, sizeof(configuration->win_points));
	for (i = 0; i < 120; i++)
	{
		configuration->win_points[i] = 180;
	}
	configuration->win_points[120] = 170;
	configuration->win_points[121] = 160;
	configuration->win_points[122] = 150;
	configuration->win_points[123] = 140;
	configuration->win_points[124] = 130;
	configuration->win_points[125] = 120;
	configuration->win_points[126] = 110;
	configuration->win_points[127] = 100;
	configuration->win_points[128] = 90;
	configuration->win_points[129] = 80;
	configuration->win_points[130] = 70;
	configuration->win_points[131] = 60;
	configuration->win_points[132] = 50;
	configuration->win_points[133] = 40;
	configuration->win_points[134] = 30;
	for (i = 135; i < 255; i++)
	{
		configuration->win_points[i] = 20;
	}
	for (i = 0; i < 120; i++)
	{
		configuration->loss_points[i] = -20;
	}
	configuration->loss_points[120] = -30;
	configuration->loss_points[121] = -40;
	configuration->loss_points[122] = -50;
	configuration->loss_points[123] = -60;
	configuration->loss_points[124] = -70;
	configuration->loss_points[125] = -80;
	configuration->loss_points[126] = -90;
	configuration->loss_points[127] = -100;
	configuration->loss_points[128] = -110;
	configuration->loss_points[129] = -120;
	configuration->loss_points[130] = -130;
	configuration->loss_points[131] = -140;
	configuration->loss_points[132] = -150;
	configuration->loss_points[133] = -160;
	configuration->loss_points[134] = -170;
	for (i = 135; i < 255; i++)
	{
		configuration->loss_points[i] = -180;
	}

	/* Levels 50 through 127 share the maximum rating as their threshold.
	   At that rating matchmaking_rating_get_level skips straight to level 127. */
	configuration->level_thresholds[0] = 0;
	configuration->level_thresholds[1] = 100;
	configuration->level_thresholds[2] = 200;
	configuration->level_thresholds[3] = 400;
	configuration->level_thresholds[4] = 600;
	configuration->level_thresholds[5] = 900;
	configuration->level_thresholds[6] = 1200;
	configuration->level_thresholds[7] = 1600;
	{
		long value = 2000;
		for (i = 8; i <= 39; i++)
		{
			configuration->level_thresholds[i] = value;
			value += 500;
		}
	}
	{
		long curve_value = configuration->level_thresholds[39];
		curve_value += 600;
		configuration->level_thresholds[40] = curve_value;
		curve_value += 800;
		configuration->level_thresholds[41] = curve_value;
		curve_value += 1100;
		configuration->level_thresholds[42] = curve_value;
		curve_value += 1500;
		configuration->level_thresholds[43] = curve_value;
		curve_value += 2000;
		configuration->level_thresholds[44] = curve_value;
		curve_value += 2600;
		configuration->level_thresholds[45] = curve_value;
		curve_value += 3300;
		configuration->level_thresholds[46] = curve_value;
		curve_value += 4100;
		configuration->level_thresholds[47] = curve_value;
		curve_value += 5000;
		configuration->level_thresholds[48] = curve_value;
		curve_value += 6000;
		configuration->level_thresholds[49] = curve_value;
	}
	for (i = 50; i < 128; i++)
	{
		configuration->level_thresholds[i] = k_maximum_rating_points;
	}

	/* The player's level scales the points for each opponent. Low levels lose a smaller
	   percentage of the loss points and high levels earn a smaller percentage of the win points. */
	configuration->loss_percentages[0] = 0;
	configuration->loss_percentages[1] = 5;
	configuration->loss_percentages[2] = 10;
	configuration->loss_percentages[3] = 20;
	configuration->loss_percentages[4] = 35;
	configuration->loss_percentages[5] = 45;
	configuration->loss_percentages[6] = 55;
	configuration->loss_percentages[7] = 60;
	configuration->loss_percentages[8] = 65;
	configuration->loss_percentages[9] = 70;
	configuration->loss_percentages[10] = 75;
	configuration->loss_percentages[11] = 80;
	configuration->loss_percentages[12] = 85;
	configuration->loss_percentages[13] = 90;
	configuration->loss_percentages[14] = 95;
	memset(&configuration->loss_percentages[15], 100, 113);
	memset(&configuration->win_percentages[0], 100, 41);
	configuration->win_percentages[41] = 95;
	configuration->win_percentages[42] = 90;
	configuration->win_percentages[43] = 85;
	configuration->win_percentages[44] = 80;
	configuration->win_percentages[45] = 70;
	configuration->win_percentages[46] = 65;
	configuration->win_percentages[47] = 60;
	configuration->win_percentages[48] = 55;
	configuration->win_percentages[49] = 50;
	configuration->win_percentages[50] = 50;
	memset(&configuration->win_percentages[51], 0, 77);

	memset(configuration->win_adjustments, 0, sizeof(configuration->win_adjustments));
	memset(configuration->loss_adjustments, 0, sizeof(configuration->loss_adjustments));

	configuration->statistics_reread_time = 5000;
	configuration->maximum_rating_change = 200;
	configuration->minimum_rating_change = -200;
	configuration->member_properties_update_time = 2000;
	configuration->player_add_retry_time = 2000;
	configuration->player_remove_retry_time = 2000;
	configuration->player_properties_update_time = 2000;
	configuration->listing_creation_retry_time = 10000;
	configuration->match_listing_update_time = 15000;
	configuration->probe_reply_update_time = 100;
	configuration->match_reply_bandwidth = 32768;
	configuration->party_reply_bandwidth = 32768;
	configuration->gameplay_reply_bandwidth = 16384;

	network_configuration_set_simulation_defaults();

	configuration->irrelevant_event_expiry_time = 20000;
	configuration->motion_only_priority = 0.5f;
	configuration->control_staleness_time = 1000;
	configuration->stale_control_priority = 0.84f;
	configuration->due_control_base = 0.62f;
	configuration->due_control_scale = 0.25f;
	configuration->early_control_base = 0.32f;
	configuration->early_control_scale = 0.3f;

	network_configuration_set_observer_defaults();

	configuration->join_request_retry_time = 1000;
	configuration->join_channel_wait_time = 8000;
	configuration->join_state_wait_time = 8000;
	configuration->join_abort_retry_time = 200;
	configuration->join_abort_wait_time = 1000;
	configuration->member_properties_grace_time = 6000;
	configuration->leave_request_wait_time = 1500;
	configuration->leave_request_retry_time = 500;
	configuration->host_proposal_wait_time = 3000;
	configuration->successor_search_time = 10000;
	configuration->host_commit_wait_time = 10000;
	configuration->host_transition_time = 12000;
	configuration->former_host_notification_time = 5000;
	configuration->host_election_time = 45000;
	configuration->election_peer_wait_time = 4000;
	configuration->election_stability_time = 6000;
	configuration->election_resend_time = 1000;
	configuration->clock_sync_refresh_time = 120000;
	configuration->clock_sync_retry_time = 5000;
	configuration->connection_retry_time = 500;
	configuration->connection_retry_count = 3;
	configuration->handshake_wait_time = 2000;
	configuration->establishment_wait_time = 6000;
	configuration->value16a4 = 5000;
	configuration->sequence_clock_rate = 20;
	configuration->stale_ack_tolerance = 64;
	configuration->loss_sequence_gap = 3;
	configuration->extra_message_retention_time = 5000;
	configuration->rtt_average_shift = 3;
	configuration->rtt_deviation_shift = 2;
	configuration->rtt_deviation_multiplier = 4;
	configuration->minimum_timeout_margin_time = 80;
	configuration->minimum_retransmission_time = 150;
	configuration->initial_minimum_reply_time = 9999;
	configuration->initial_average_reply_time = 150;
	configuration->initial_reply_deviation_time = 1000;
	configuration->initial_retransmission_time = 200;
	configuration->backoff_increase_time = 100;
	configuration->maximum_backoff_time = 700;
	configuration->backoff_decrease_time = 200;
	configuration->late_message_rtt_multiplier = 3.0f;
	configuration->late_message_padding_time = 400;
	configuration->value16f0 = 10000;
	configuration->radio_silence_time = 0.75f;
	configuration->maximum_radio_talk_time = 10.0f;
	configuration->can_restrict_voice_routing = false;
	configuration->value1700 = 350;
	configuration->value1704 = 600000;
	configuration->flag1708 = false;
	configuration->betrayal_decay_time = 600000;
	configuration->boot_count_decay_time = 3600000;
	configuration->betrayal_score_threshold = 2.9999f;
	configuration->maximum_prior_boot_count = 2;
	configuration->betrayal_assist_weight = 0.5f;
	configuration->distributed_heap_size = 1048576;
	configuration->single_connection_heap_size = 65536;
	configuration->team_cache_expiry_time = 600;
	configuration->clan_member_refresh_time = 600;
}

// The online file callback resets the global configuration regardless of the file argument.
// @retail 0x662e0
PRIVATE bool __stdcall network_configuration_initialize_defaults(s_online_file *file)
{
	network_configuration_set_defaults();
	return true;
}

/* The online file uses g_network_configuration itself as its data buffer. */
extern wchar_t const g_network_configuration_filename[];
s_online_file_definition g_network_configuration_file_definition =
{
	0,
	g_network_configuration_filename,
	0x23,
	0,
	network_configuration_initialize_defaults,
	0,
	0
};

s_online_file g_network_configuration_online_file =
{
	&g_network_configuration_file_definition,
	0,
	{ 0, 0, 0 },
	1,
	0,
	NONE,
	NONE,
	NONE,
	0,
	NONE,
	&g_network_configuration,
	sizeof(g_network_configuration),
	0
};
