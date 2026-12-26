/* AI map state, player records and actor creation. */

#ifndef AI_H
#define AI_H

#include "base_definitions.h"
#include "layout_checks.h"

enum e_ai_importance_kind
{
	_ai_importance_kind_squad = 0,
	_ai_importance_kind_actor = 1
};

// Importance is the time the actor fell asleep or the squad last woke up.
struct s_ai_importance_entry
{
	byte kind;
	long index;
	long importance;
};
CHECK_SIZE(s_ai_importance_entry, 0xc);
CHECK_OFFSET(s_ai_importance_entry, index, 4);
CHECK_OFFSET(s_ai_importance_entry, importance, 8);

enum { k_maximum_ai_importance_entries = 0x100 };

struct s_ai_importance_list
{
	short count;
	short next_entry_index;
	s_ai_importance_entry entries[k_maximum_ai_importance_entries];
};
CHECK_SIZE(s_ai_importance_list, 0xc04);
CHECK_OFFSET(s_ai_importance_list, entries, 4);

struct s_ai_player;
union vector3f;
union point3f;
struct transform4x3f;
struct s_ai_capsule_view;
struct s_record_pool;

void __fastcall ai_players_reset(void);

/* Gives a player a free record in the AI. It does so only in the campaign. */
void __fastcall ai_player_add(long player_index);

short __fastcall ai_player_index_get(long player_index);
s_ai_player *__fastcall ai_player_get(long player_index);

/* Cancels the seat reservation of each player whose unit was deleted. */
void __fastcall ai_players_unit_deleted(long unit_index);

/* Passes the direction and strength of a damage impulse to the actor controlling the unit. */
void __fastcall ai_on_unit_damage_impulse(long unit_index, real shake, vector3f const *direction);

/* Whether the unit is a player's and not hostile to the actor. If it is and notify is set, the actor is
   told to leave its vehicle seat to the player. */
bool __fastcall ai_unit_is_friendly_player(long unit_index, long actor_index, bool notify);

/* Credits damage to the gunner if credit_gunner is set and a gunner is present. Otherwise it credits the driver or,
   without a driver, the unit itself. Returns -1 if the object is missing or is not a unit. */
long __fastcall ai_resolve_damage_source(long object_index, bool credit_gunner);

/* Fills a mask with one bit for each of the count clusters, set where an active actor is. */
bool __fastcall ai_build_actor_cluster_mask(dword *mask, short count);

/* Returns the threat that a line of dialogue with this threat level needs, from the globals tag, or 0 when
   there is none. */
real __fastcall ai_get_threat_threshold(short threat_level);

/* Converts the probability that something happens within a second to the one for a game tick. */
real __fastcall ai_probability_per_tick(real fraction);

/* Returns the controlling parent if it is a vehicle, otherwise the original object. */
long __fastcall ai_resolve_vehicle_parent(long object_index);

/* Allocates everything the AI keeps in the game state. */
void ai_allocate_game_state(void);

/* Switches the AI off at the end of a map: all its pools become invalid and the swarms let go of their
   creatures. */
void ai_dispose_from_old_map(void);

// Make riders from other BSPs dismount from the player's mount.
void __fastcall ai_dismount_other_bsp_riders(long player_index, short bsp_index);

/* Deletes the flocks when a structure BSP is left. */
void ai_clear_structure_flocks(void);

/* Hands out one of the two scratch buffers, or null when both are in use. */
byte *__fastcall ai_scratch_buffer_get(void);

/* Takes a scratch buffer back. After the last one the memory returns to its owners. */
void __fastcall ai_scratch_buffer_release(byte *address);

/* Lists up to 256 sleeping unassigned actors and inactive squads with units for
   garbage_remove_next_ai_entry. */
void __stdcall ai_importance_list_build(long level, s_ai_importance_list *list, long size);

/* The point where the AI looks at an object: the body marker of a biped, vehicle or creature,
   the center of mass of a loose physics object, otherwise the center. */
void __fastcall ai_object_get_position(long object_index, point3f *position);

/* Forwards an effect's request to spawn creatures if the AI is active and character_index defines a swarm. */
void __fastcall ai_spawn_swarm_from_effect(
	long character_index, long delay_ticks, long source_object_index, long node_index, real minimum_speed, real maximum_speed,
	transform4x3f const *matrix);

/* If an enemy blocks a checkpoint, writes its unit index and returns true. */
bool __fastcall ai_has_checkpoint_threat(long *unit_index);

/* Tells whether an enemy threatens a player, so that the other player cannot respawn there in a
   cooperative game. */
bool __fastcall ai_is_respawn_blocked(void);

/* Lets the firing actor track shots that fall short of its target. */
void __stdcall ai_on_projectile_impact(long projectile_index, long target_index);

/* Starts the AI for a map with everything empty and the scenario's squads loaded. In multiplayer it stays off. */
void ai_reset_map_state(void);

// Collect clump members and perceived friends up to maximum_count. Friendly players can exceed that limit.
short __stdcall ai_collect_friendly_fire_capsules(
	long actor_index, short maximum_count, s_ai_capsule_view *capsules);

// Start the character's root behavior, or the swarm root for a swarm controller.
long __stdcall actor_create(long definition_index);

/* Tells whether a shot from origin along direction (its full length) would pass all friends.
   excluded_object does not count. blocking_index, if given, gets the prop reference of the friend in
   the way, or -1. */
bool __fastcall ai_firing_line_is_clear(
	long actor_index, long excluded_object, point3f const *origin, vector3f const *direction,
	long *blocking_index);

/* Updates team, hostility and alliance for each prop known to an active actor. Only props with a tracking
   view get a new target score. */
void __fastcall ai_refresh_prop_teams(void);

extern s_record_pool *g_joint_command_scripts;
extern s_record_pool *g_ai_flock_pool;
extern void *g_ai_assault_state;
extern short g_ai_event_audible_source_cluster;
extern byte *g_visibility_query_buffer;
extern bool g_visibility_query_buffer_borrowed;

#endif
