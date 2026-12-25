/* The global state that many source files share: the clock and the options of the game, the tags of the
   loaded map, the pools of players, objects and actors, and the state of the network, the menus, sound and
   input. Most of it is defined in src/globals.cpp. The structs show only what their readers use, and other
   files often view the same memory through types of their own. */
#include "transport_and_player_cache.h"

#ifndef GLOBALS_H
#define GLOBALS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "network_configuration_records.h"
#include "input_gamepads.h"
#include "data_array.h"
#include <stddef.h>
#include <string.h>

/* The clock of the game. rate is the seconds that a tick lasts, and scale the speed of the game, where 1 is
   normal. leftover_ticks is the part of a tick that is carried to the next frame. The speed fields hold a
   change of speed over time: the seconds since it began, the seconds it takes, and its first and last
   speed. */
struct s_game_time_globals
{
	bool active;
	byte is_paused;
	short ticks_per_second;
	real rate;
	long game_time;
	real scale;
	real leftover_ticks;
	real speed_timer;
	real speed_duration;
	real speed_initial;
	real speed_final;
};

extern s_game_time_globals *g_game_time_globals;

/* Object headers are 12 bytes each, with the object pointer at offset 8.
   Several files define their own views of s_object_header. */
extern s_record_pool *g_object_headers;

/* the word of flags at offset 0x10a of an object */
struct s_object_flags_10a
{
	byte unknown000[0x10a];
	word bit0 : 1;
	word bit1 : 1;
	word has_died : 1;
	word : 13;
};

/* A player in the options of a game. game_results_start copies the identity and the configuration into the
   player's record in the game results. */
struct s_game_options_player
{
	bool active;
	byte unknown01[7];
	byte address[6];
	byte identity[12];
	byte unknown1a[2];
	byte configuration[0x90];
	byte unknownac[0xe4 - 0xac];
};

/* The game in progress: its options, which game_options_apply fills in from offset 8 on, and what goes on
   in it. state is 1 for a campaign, 2 for a multiplayer game and 3 for the main menu. mode is 2 to 5 in a
   game that runs over the network, and 4 on a client that leaves the outcome of events to the host. id_a
   and id_b together are the random id of the game, position_a is the campaign and position_b the map.
   difficulty goes from 0 to 3. focus_type tells whether the game focuses on nothing (0), an object (1) or a
   cluster. */
struct s_game_options_view
{
	byte is_initializing_map;
	byte flag;
	short index;
	byte unknown04[4];
	long state;
	char mode;
	byte unknown0d;
	short ticks_per_second;
	long id_a;
	long id_b;
	byte unknown18[4];
	long position_a;
	long position_b;
	char name[0x100];
	byte unknown124[0x130 - 0x124];
	bool flag130;
	byte unknown131;
	short difficulty;
	bool is_cooperative;
	byte unknown135[0x138 - 0x135];
	long variant_index;
	byte variant_header[0x180 - 0x13c];
	long engine_index;
	struct
	{
		dword bit0 : 1;
		dword bit1 : 1;
		dword grants_combat_trait : 1;
		dword unknown : 9;
		dword has_damage_bonus : 1;
		dword has_damage_resistance : 1;
	} variant_flags;
	byte unknown188[4];
	long score_to_win;
	byte unknown190[0x1b4 - 0x190];
	long living_player_limit;
	long lives_per_round;
	byte unknown1bc[0x22c - 0x1bc];
	union
	{
		byte engine_flags;
		struct
		{
			dword bit0 : 1;
			dword bit1 : 1;
			dword grants_combat_trait : 1;
			dword bit3 : 1;
			dword bit4 : 1;
			dword bit5 : 1;
			dword juggernaut_resists_damage : 1;
			dword unknown : 25;
		} flags22c_bits;
		struct
		{
			word territory_count;
			short territory_neutralization_time;
		};
	};
	union
	{
		long divisor;
		struct { short mode_setting, ball_carrier_damage; };
	};
	short ball_carrier_speed;
	short ball_marker_mode;
	byte unknown238[0x240 - 0x238];
	long team_mode;
	short scale_a;
	short scale_b;
	byte unknown248[0x2dc - 0x248];
	s_game_options_player players[16];
	byte unknown111c[4];
	byte is_running;
	bool is_reverting;
	byte unknown1122[2];
	long revert_ticks_left;
	bool finish_countdown_started;
	bool finish_sound_faded;
	byte unknown112a[2];
	long finish_ticks_left;
	long active_ragdoll_count;
	byte unknown1134[4];
	/* game_clusters_update keeps one bit per cluster for visibility to any player and to local players.
	   Both masks use the camera in the main menu and can include the scripted camera's view.
	   Active clusters include the first mask, clusters with actors and those visible from the focus. */
	dword visible_clusters[16];
	dword locally_visible_clusters[16];
	dword active_clusters[16];
	bool includes_camera_visibility;
	byte unknown11f9;
	short focus_type;
	union
	{
		long focus_object_index;
		short focus_cluster_index;
	};
};
typedef char assert_game_options_view_revert_ticks[((long)&((s_game_options_view *)0)->revert_ticks_left == 0x1124) ? 1 : -1];
typedef char assert_game_options_view_visible_clusters[((long)&((s_game_options_view *)0)->visible_clusters == 0x1138) ? 1 : -1];
typedef char assert_game_options_view_active_clusters[((long)&((s_game_options_view *)0)->active_clusters == 0x11b8) ? 1 : -1];
typedef char assert_game_options_view_flag11f8[((long)&((s_game_options_view *)0)->includes_camera_visibility == 0x11f8) ? 1 : -1];

extern s_game_options_view *g_current_game_options;

/* the color of a timed message, and for how many ticks it is shown and then fades */
struct s_hud_timed_message_definition
{
	dword color;
	byte unknown04[0x1c - 0x4];
	short display_ticks;
	short fade_ticks;
};

/* The HUD globals tag of the current map: the timing and the colors of messages, the range of the motion
   sensor, and the tag with the strings of the HUD. */
struct s_hud_globals_definition
{
	byte unknown00[0x58];
	real fade_time;
	real display_time;
	byte unknown60[0x80 - 0x60];
	real line_spacing;
	byte unknown84[0xa4 - 0x84];
	dword message_color;
	dword alternate_tutorial_color;
	byte unknownac[0xb6 - 0xac];
	byte tutorial_color_flags;
	byte unknownb7[0xcc - 0xb7];
	s_hud_timed_message_definition timed_message;
	byte unknownec[0x290 - 0xec];
	real motion_sensor_range;
	real motion_sensor_minimum_speed;
	byte unknown298[0x3fc - 0x298];
	long string_list;
};

extern s_hud_globals_definition *g_hud_tag_settings;

/* the team that each of the nine bases of a map was given to, or -1 (ctf_goal_get_team) */
struct s_name18
{
	word c[9];
};

/* What the marker of a player shows. While b0 is set, v is the place where the player died, and the two
   counts are the whole time until the respawn and what is left of it. */
struct s_player_info
{
	byte b0;
	byte unknown01[3];
	point3f v;
	word death_marker_duration_ticks;
	word death_marker_remaining_ticks;
	byte marker_state;
	byte unknown15[3];
};

/* the state of the game engine that runs; each engine keeps its own layout in it */
struct s_stats
{
	long l[9];
};

/* a multiplayer teleporter (teleporters.cpp): the entrance marker (type 7) and the exit marker (type 8)
   that share a key */
struct s_teleporter
{
	long entrance_marker_index;
	long exit_marker_index;
	long recharge_ticks;        /* ticks until the teleporter works again */
	long blocked_message_ticks; /* ticks until the blocked message shows again */
};
typedef char assert_teleporter_size[(sizeof(s_teleporter) == 0x10) ? 1 : -1];

struct s_game_engine_player_points
{
	byte unknown00[4];
	short score;
	byte unknown06[0x1c - 0x6];
};

struct s_game_engine_team_points
{
	byte unknown00[4];
	short score;
	byte unknown06[0x12 - 0x6];
};

/* the scores of the 16 players and the 8 teams */
struct s_game_engine_scores
{
	s_game_engine_player_points players[16];
	s_game_engine_team_points teams[8];
	byte unknown250[0x254 - 0x250];
};
typedef char assert_game_engine_player_points_size[(sizeof(s_game_engine_player_points) == 0x1c) ? 1 : -1];
typedef char assert_game_engine_team_points_size[(sizeof(s_game_engine_team_points) == 0x12) ? 1 : -1];
typedef char assert_game_engine_scores_size[(sizeof(s_game_engine_scores) == 0x254) ? 1 : -1];

/* The state of the multiplayer game. engine_index selects the engine object in g_game_engine_table. wa, wc
   and we have one bit for each team: the teams that can be chosen, those that play and those that take
   part. slots holds the simulation entity of each player. players and connection_statistics have an entry
   for each of the 16 players, of which only the first is declared. */
struct s_mp_globals
{
	byte unknown00[6];
	word teams_in_play;
	word assigned_teams;
	word wa;
	word wc;
	word we;
	s_name18 name;
	byte unknown22[2];
	dword globals_entity_index;
	long statborg_entity_index;              /* the entity that sends the scores to the other machines */
	long slots[16];
	short round_state;
	word current_round;
	byte unknown70[0xe0 - 0x70];
	word round_time;
	byte unknowne2[0xfc - 0xe2];
	s_stats stats;
	byte unknown120[0x304 - 0x120];
	s_game_engine_scores scores;
	s_player_info players[1];
	byte unknown570[0x6dc - 0x570];
	long connection_statistics[4];
	byte unknown6ec[0xafc - 0x6ec];
	s_teleporter teleporters[16];
	long teleporter_count;
	byte unknownc00[4];
	long requested_round_state;
	bool has_finished;
	byte unknownc09[0xc14 - 0xc09];
	long engine_index;
	byte unknownc18[0x84];
};
typedef char assert_mp_globals_scores[(offsetof(s_mp_globals, scores) == 0x304) ? 1 : -1];
typedef char assert_mp_globals_players[(offsetof(s_mp_globals, players) == 0x558) ? 1 : -1];
typedef char assert_mp_globals_teleporters[(offsetof(s_mp_globals, teleporters) == 0xafc) ? 1 : -1];
typedef char assert_mp_globals_engine_index[(offsetof(s_mp_globals, engine_index) == 0xc14) ? 1 : -1];

extern s_mp_globals *g_multiplayer_match_state;

/* the engine object of each multiplayer game type by engine index (engine_peer.h), or null */
class c_engine_peer;
extern c_engine_peer *g_game_engine_table[11];

/* The player that each of the four local users has, or NONE. The header holds the start of
   s_players_globals (player_lifecycle.cpp). */
struct s_index_table
{
	byte local_player_header[0xc];
	long entries[4];
};

extern s_index_table *g_local_player_assignments;

/* Gets the next local user that has a player, starting with the first for NONE, or NONE after the last. It
   is the inline copy of players_next_active_local_player, for the places where the original's code has it
   inline. */
static inline long local_player_next_inline(long index)
{
	long result = NONE;

	if (index == NONE)
	{
		index = 0;
	}
	else
	{
		index++;
	}

	for (long i = index; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

/* The checkpoint that scripts asked for and that waits for a safe moment. stage is 0 when there is none;
   checkpoint_sequence_update tells what the other stages do. safe_check_count counts the checks in a row
   that found the moment safe. blocking_object_index is the object that held back the last check, or
   NONE. */
struct s_sequence_globals
{
	long stage;
	long retry_delay_ticks;
	long start_time;
	short safe_check_count;
	long blocking_object_index;
};

extern s_sequence_globals g_checkpoint_sequence_globals;

struct s_simulation_world;
struct s_havok_body_observer_list;
extern byte g_simulation_initialized;
extern s_simulation_world *g_simulation_shared_game;
extern s_havok_body_observer_list *g_simulation_session_tracker;
extern byte *g_camera_scripting_enabled;
extern long *g_camera_observer_saved_clusters;
extern s_record_pool *g_object_looping_sounds;
extern s_record_pool *g_decals;
extern s_record_pool *g_level_multiplayer_handles;
extern s_record_pool *g_level_campaign_handles;

/* a permutation of a sound: the pitch range, and the permutation in it */
struct s_sound_permutation_reference
{
	char pitch_range_index;
	char permutation_index;
};

/* An impulse sound that plays on an object and moves its animation (sound_impulse_update_unit_animations).
   datum_index is the tag of the sound, end_time the tick at which it started, and source_index the
   object. */
struct s_looping_sound_slot
{
	long datum_index;
	long end_time;
	long source_index;
	s_sound_permutation_reference permutation;
	bool active;
	byte unknown0f;
};

/* The state of the looping sounds, a part of the saved game. indices has two entries for each of the four
   listeners: the looping sound of the background and the tag of the sound environment. scales has a number
   from 0 to 65535 for each portal of a machine, which sound_portal_get_obstruction reads. */
struct s_looping_sound_globals
{
	long indices[8];
	long latest_sound_end_time;
	long ducking_end_time;
	word scales[0x80];
	s_looping_sound_slot slots[16];
	real gains[4];
	long filter_frequency;
	real filter_gain;
	bool allows_cutscene_loops;
	bool skip_environment_refresh;
	byte unknown242[2];
};

extern s_looping_sound_globals *g_object_looping_sound_globals;

/* The movie that is played (movie_player.cpp). The permanent memory is one block that the movie decoder and
   the texture of the frames share. */
struct s_bink_globals
{
	byte initialized;
	byte has_vblank_override;
	byte needs_frame_decode;
	byte can_skip;
	byte finished;
	byte unknown05[3];
	dword flags;
	/* Points to the open movie, or is null when none is playing */
	void *movie;
	short width;
	short height;
	dword copy_flags;
	struct D3DTexture *texture;
	byte texture_header[0x14];	/* the header of the texture, which bink_create_frame_texture fills in */
	byte unknown30[0x3c - 0x30];
	byte material[0xd4 - 0x3c];
	byte *permanent_memory;
	long permanent_memory_used;
	long permanent_memory_size;
};

extern s_bink_globals g_movie_player_state;

/* The cache of the decal vertices, an s_physical_object (physical_memory.h), and the hash table that finds
   the actor that owns a firing position. Only the allocator of each is shown and the callbacks, which are
   set again after a saved game is loaded. */
struct s_decal_vertex_cache_view
{
	byte unknown00[0x20];
	void (__stdcall *on_block_evict)(long);
	long (__stdcall *busy_proc)(long);
	byte unknown28[0x6c - 0x28];
	c_data_allocator *allocator;
};

struct s_firing_position_owner_table
{
	byte unknown00[0x2c];
	long (__stdcall *hash_proc)(long key);
	bool (__stdcall *compare_proc)(long a, long b);
	c_data_allocator *allocator;
};

extern s_decal_vertex_cache_view *g_decal_vertex_cache;
extern s_firing_position_owner_table *g_firing_position_owners;

/* The tags of the loaded map, by tag index. The pointer to the data of a tag is read through the type that
   belongs to the tag. */
struct s_bitmap_tag;
struct s_animation_tag_data;
struct s_sound_tag_data;
struct s_palette_tag_data;
struct s_tag_flags;
struct s_tag_instance
{
	byte group_and_index[8];
	union
	{
		s_tag_flags *flags;
		s_animation_tag_data *data;
		s_bitmap_tag *group;
		s_palette_tag_data *palette;
		s_sound_tag_data *sound;
		byte *bytes;
	};
	byte unknown0c[4];
};

extern s_tag_instance *g_tag_instances;

/* the point (0, 0, 0) */
extern point3f *g_real_math_origin3d;

struct s_tag_header
{
	byte unknown00[4];
	dword datum_index;
};

struct s_damage_table;
struct s_view_path_tag;
struct s_player_control_settings;
struct s_zoom_globals;
struct s_unit_action_grenade_throw;
struct s_table_a;
struct s_table_b;
struct s_ai_globals_definition;
struct s_unit_action_grenade;

/* The map's globals tag holds settings shared by all scenarios. index identifies the multiplayer globals.
   Readers check header before using header_alt for sound settings. The level catalog checks a_valid
   before using a and b_valid before using b. */
struct s_tag_header_globals
{
	byte unknown00[0xc0 - 0x0];
	union { s_tag_header *header; long sound_globals_count; };
	union { s_tag_header *header_alt; byte *sound_globals; };
	long ai_globals_count;
	s_ai_globals_definition *ai_globals;
	byte unknownd0[4];
	s_damage_table *damage_table;
	byte unknownd8[0xec - 0xd8];
	s_view_path_tag *camera_tracks;
	byte unknownf0[0xf4 - 0xf0];
	union { byte *player_control; s_player_control_settings *player_control_settings; };
	byte unknownf8[0x100 - 0xf8];
	union { void *grenade_types_present; long grenade_type_count; };
	union { byte *grenade_types; s_unit_action_grenade *action_grenades; };
	long interface_count;
	byte *interface_settings;
	byte unknown110[0x134 - 0x110];
	union { byte *player_information; s_zoom_globals *zoom_settings; s_unit_action_grenade_throw *grenade_throw_settings; };
	byte unknown138[0x144 - 0x138];
	byte *falling_damage;
	byte unknown148[0x150 - 0x148];
	long material_count;
	byte *materials;
	byte unknown158[0x16c - 0x158];
	long index;
	void *a_valid;
	s_table_a *a;
	void *b_valid;
	s_table_b *b;
	byte unknown180[0x184 - 0x180];
	long lighting_parameters_index;
};
typedef char assert_tag_header_globals_sound_globals_count[(offsetof(s_tag_header_globals, sound_globals_count) == 0xc0) ? 1 : -1];
typedef char assert_tag_header_globals_sound_globals[(offsetof(s_tag_header_globals, sound_globals) == 0xc4) ? 1 : -1];
typedef char assert_tag_header_globals_ai_globals_count[(offsetof(s_tag_header_globals, ai_globals_count) == 0xc8) ? 1 : -1];
typedef char assert_tag_header_globals_ai_globals[(offsetof(s_tag_header_globals, ai_globals) == 0xcc) ? 1 : -1];
typedef char assert_tag_header_globals_grenade_type_count[(offsetof(s_tag_header_globals, grenade_type_count) == 0x100) ? 1 : -1];
typedef char assert_tag_header_globals_action_grenades[(offsetof(s_tag_header_globals, action_grenades) == 0x104) ? 1 : -1];
typedef char assert_tag_header_globals_size[(sizeof(s_tag_header_globals) == 0x188) ? 1 : -1];
typedef char assert_tag_header_globals_header[(offsetof(s_tag_header_globals, header) == 0xc0) ? 1 : -1];
typedef char assert_tag_header_globals_header_alt[(offsetof(s_tag_header_globals, header_alt) == 0xc4) ? 1 : -1];
typedef char assert_tag_header_globals_damage_table[(offsetof(s_tag_header_globals, damage_table) == 0xd4) ? 1 : -1];
typedef char assert_tag_header_globals_camera_tracks[(offsetof(s_tag_header_globals, camera_tracks) == 0xec) ? 1 : -1];
typedef char assert_tag_header_globals_player_control[(offsetof(s_tag_header_globals, player_control) == 0xf4) ? 1 : -1];
typedef char assert_tag_header_globals_player_control_settings[(offsetof(s_tag_header_globals, player_control_settings) == 0xf4) ? 1 : -1];
typedef char assert_tag_header_globals_grenade_types_present[(offsetof(s_tag_header_globals, grenade_types_present) == 0x100) ? 1 : -1];
typedef char assert_tag_header_globals_grenade_types[(offsetof(s_tag_header_globals, grenade_types) == 0x104) ? 1 : -1];
typedef char assert_tag_header_globals_interface_count[(offsetof(s_tag_header_globals, interface_count) == 0x108) ? 1 : -1];
typedef char assert_tag_header_globals_interface_settings[(offsetof(s_tag_header_globals, interface_settings) == 0x10c) ? 1 : -1];
typedef char assert_tag_header_globals_player_information[(offsetof(s_tag_header_globals, player_information) == 0x134) ? 1 : -1];
typedef char assert_tag_header_globals_zoom_settings[(offsetof(s_tag_header_globals, zoom_settings) == 0x134) ? 1 : -1];
typedef char assert_tag_header_globals_grenade_throw_settings[(offsetof(s_tag_header_globals, grenade_throw_settings) == 0x134) ? 1 : -1];
typedef char assert_tag_header_globals_falling_damage[(offsetof(s_tag_header_globals, falling_damage) == 0x144) ? 1 : -1];
typedef char assert_tag_header_globals_material_count[(offsetof(s_tag_header_globals, material_count) == 0x150) ? 1 : -1];
typedef char assert_tag_header_globals_materials[(offsetof(s_tag_header_globals, materials) == 0x154) ? 1 : -1];
typedef char assert_tag_header_globals_index[(offsetof(s_tag_header_globals, index) == 0x16c) ? 1 : -1];
typedef char assert_tag_header_globals_a_valid[(offsetof(s_tag_header_globals, a_valid) == 0x170) ? 1 : -1];
typedef char assert_tag_header_globals_a[(offsetof(s_tag_header_globals, a) == 0x174) ? 1 : -1];
typedef char assert_tag_header_globals_b_valid[(offsetof(s_tag_header_globals, b_valid) == 0x178) ? 1 : -1];
typedef char assert_tag_header_globals_b[(offsetof(s_tag_header_globals, b) == 0x17c) ? 1 : -1];
typedef char assert_tag_header_globals_lighting_parameters_index[(offsetof(s_tag_header_globals, lighting_parameters_index) == 0x184) ? 1 : -1];


extern s_tag_header_globals *g_globals_tag;

/* gets a material of the globals tag, or null; each has 0xb4 bytes, and their count is at offset 0x150 */
inline byte *global_material_get(short index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < g_globals_tag->material_count)
		result = g_globals_tag->materials + index * 0xb4;
	return result;
}

/* the vector (0, 0, 0) */
extern vector3f *g_real_math_zero_vector3d;

/* What the animation samplers share with the decoders of the codecs' channels
   (animation_channel_decoders.h). The three indices count the rotation, translation and scale channels
   decoded so far, which gives the next one to read. The decoders write the node to
   *g_animation_decode_output. */
struct s_animation_data;
struct s_animation_output;
extern long g_animation_rotation_channel_index;
extern long g_animation_translation_channel_index;
extern long g_animation_scale_channel_index;
extern s_animation_output *g_animation_decode_output;

/* the definition of each object type, by type */
struct s_object_type_definition;
extern s_object_type_definition *g_object_type_definition_table[13];


/* the unit vectors along the axes: forward is x, left is y and up is z */
extern vector3f *g_real_math_forward3d;
extern vector3f *g_real_math_left3d;
extern vector3f *g_real_math_up3d;
/* allocates nothing; for pools that are built in memory that exists already */
extern c_data_allocator *g_memory_noop_allocator;
/* pi, half a turn in radians */
extern real g_vector_half_turn_radians;

extern s_record_pool *g_online_tasks;
/* the players, 0x21c bytes each */
extern s_record_pool *g_player_records;

/* The interface of the allocators of the network code and of Havok. get_info returns whether the block is
   one of the allocator's. When allocate finds no room, network_heap_allocate calls compact and tries
   again. */
class c_allocator
{
public:
	virtual void release(void *block, long size) {}
	virtual bool get_info(void *block, void *info) { return false; }
	virtual void slot2() {}
	virtual void slot3() {}
	virtual void slot4() {}
	virtual void *allocate(long size, long a, long b) { return 0; }
	virtual void slot6() {}
	virtual void slot7() {}
	virtual void slot8() {}
	virtual void slot9() {}
	virtual void compact(long size) {}
	virtual void slot11() {}
	virtual void slot12() {}
	virtual void dispose(long flags) {}
};

/* an allocator and the number of its live blocks */
struct s_allocator_globals
{
	c_allocator *allocator;
	long count;
	byte unknown08;

	~s_allocator_globals()
	{
		if (allocator)
		{
			allocator->dispose(1);
			allocator = 0;
		}
	}
};

/* The heap of the network code, which network_memory_initialize builds in the block at
   g_network_heap_memory. The pointer is a member of a struct to match the original's code. */
struct s_network_heap_globals
{
	s_allocator_globals *allocator;
};

extern s_network_heap_globals g_network_heap;

/* what a network slot of a breakable surface stands for: the instance of the structure's geometry (a), NONE
   for the structure itself, and the number of the surface in it (b) */
struct s_slot_pair
{
	long a;
	long b;
};

/* The network slots of the breakable surfaces (breakable_surface_groups.cpp), 256 in eight groups of 32.
   entry_slots gives the slot of each surface of the structure, and owner_entry_slots that of each surface
   of an instance, 0xff for none. slot_identifiers holds the simulation entity of each group, or NONE.
   slot_pairs leads back from a slot to its surface. */
struct s_slot_table_globals
{
	long assigned_entry_count;
	long active_slot_count;
	byte entry_slots[0x100];
	byte owner_entry_slots[0x400][8];
	long slot_identifiers[8];
	s_slot_pair slot_pairs[0x100];
};

extern s_slot_table_globals g_breakable_surface_slot_tables;

/* Havok uses this allocator for shapes, bodies and other physics data. */
extern c_allocator *g_havok_memory_allocator;

extern real g_math_real_zero;

extern s_record_pool *g_actors;

/* the clumps: groups of actors that share what they know */
extern s_record_pool *g_clumps;

struct s_unknown_entry;
struct s_palette_source;

/* A marker of the scenario, such as the place of a flag or one end of a teleporter. key_a is its type, and
   all three keys are what marker_find_matching looks for. The flags tell in which kinds of flag game it is
   used: bit 0 with an item for each team, 1 with a single defending team, 2 with a neutral item. */
struct s_marker_entry
{
	point3f position;
	byte facing_angle[4];
	short key_a;
	short key_b;
	short key_c;
	word flags;
	byte unknown18[8];
};

/* The scenario tag of the loaded map. entries are its trigger volumes. sources has an element for each
   structure bsp, and g_scenario_loaded_structure is the index of the loaded one. */
struct s_unknown_entry;
struct s_scenario_netgame_equipment;
struct s_squad_tree_group_definition;
struct s_squad_placement_definition;
struct s_squad_tree_squad_definition;
struct s_firing_zone_area_table;
struct s_candidate_block;
struct s_candidate_positions_block;
struct s_hs_script;
struct s_hs_global;
struct s_cutscene_title_definition;
struct s_palette_source;
struct s_squad_definition_entry;
struct s_tag_reference;

struct s_palette_source_globals
{
	byte unknown00[0x10 - 0x0];
	short type;
	byte flags;
	byte unknown13[0x1c - 0x13];
	real north_angle;
	byte unknown20[0x4c - 0x20];
	byte *object_names;
	byte unknown50[0x7c - 0x50];
	byte *vehicle_palette;
	byte unknown80[0x98 - 0x80];
	long weapon_palette_count;
	byte *weapon_palette;
	byte unknowna0[0xf8 - 0xa0];
	long starting_profile_count;
	byte *starting_profiles;
	byte unknown100[0x10c - 0x100];
	union { s_unknown_entry *entries; byte *trigger_volumes; };
	byte unknown110[0x118 - 0x110];
	long marker_count;
	s_marker_entry *marker_entries;
	long equipment_count;
	union { byte *equipment_data; s_scenario_netgame_equipment *equipment; };
	byte unknown128[0x130 - 0x128];
	long relocation_count;
	byte *relocations;
	byte unknown138[0x150 - 0x138];
	long style_count;
	byte *styles;
	long group_count;
	union { byte *squad_groups; s_squad_tree_group_definition *groups; };
	long squad_count;
	union { byte *squad_data; s_squad_placement_definition *squads; s_squad_tree_squad_definition *squad_tree; };
	long zone_count;
	union { byte *zones; s_firing_zone_area_table *firing_zones; s_candidate_block *candidate_zones; s_candidate_positions_block *position_zones; };
	byte unknown170[0x178 - 0x170];
	long character_count;
	byte *characters;
	byte unknown180[0x198 - 0x180];
	long script_string_size;
	char *script_strings;
	byte unknown1a0[0x1b8 - 0x1a0];
	long script_count;
	union { s_hs_script *scripts; byte *script_data; };
	long global_count;
	union { byte *global_data; s_hs_global *globals; };
	byte unknown1c8[0x1e4 - 0x1c8];
	byte *cutscene_flags;
	byte unknown1e8[0x1f4 - 0x1e8];
	s_cutscene_title_definition *cutscene_titles;
	byte unknown1f8[0x204 - 0x1f8];
	long title_strings_index;
	byte unknown208[0x210 - 0x208];
	long structure_count;
	union { s_palette_source *sources; byte *structures; };
	byte unknown218[0x240 - 0x218];
	long order_count;
	union { byte *order_data; s_squad_definition_entry *orders; };
	byte unknown248[0x35c - 0x248];
	long subtitle_strings_index;
	byte unknown360[0x378 - 0x360];
	long reference_count;
	union { s_tag_reference const *references; long *reference_words; };
	byte unknown380[0x3d0 - 0x380];
	long filter_count;
	byte *filters;
};
typedef char assert_palette_source_globals_size[(sizeof(s_palette_source_globals) == 0x3d8) ? 1 : -1];
typedef char assert_palette_source_globals_type[(offsetof(s_palette_source_globals, type) == 0x10) ? 1 : -1];
typedef char assert_palette_source_globals_flags[(offsetof(s_palette_source_globals, flags) == 0x12) ? 1 : -1];
typedef char assert_palette_source_globals_north_angle[(offsetof(s_palette_source_globals, north_angle) == 0x1c) ? 1 : -1];
typedef char assert_palette_source_globals_object_names[(offsetof(s_palette_source_globals, object_names) == 0x4c) ? 1 : -1];
typedef char assert_palette_source_globals_vehicle_palette[(offsetof(s_palette_source_globals, vehicle_palette) == 0x7c) ? 1 : -1];
typedef char assert_palette_source_globals_weapon_palette_count[(offsetof(s_palette_source_globals, weapon_palette_count) == 0x98) ? 1 : -1];
typedef char assert_palette_source_globals_weapon_palette[(offsetof(s_palette_source_globals, weapon_palette) == 0x9c) ? 1 : -1];
typedef char assert_palette_source_globals_starting_profile_count[(offsetof(s_palette_source_globals, starting_profile_count) == 0xf8) ? 1 : -1];
typedef char assert_palette_source_globals_starting_profiles[(offsetof(s_palette_source_globals, starting_profiles) == 0xfc) ? 1 : -1];
typedef char assert_palette_source_globals_entries[(offsetof(s_palette_source_globals, entries) == 0x10c) ? 1 : -1];
typedef char assert_palette_source_globals_trigger_volumes[(offsetof(s_palette_source_globals, trigger_volumes) == 0x10c) ? 1 : -1];
typedef char assert_palette_source_globals_marker_count[(offsetof(s_palette_source_globals, marker_count) == 0x118) ? 1 : -1];
typedef char assert_palette_source_globals_marker_entries[(offsetof(s_palette_source_globals, marker_entries) == 0x11c) ? 1 : -1];
typedef char assert_palette_source_globals_equipment_count[(offsetof(s_palette_source_globals, equipment_count) == 0x120) ? 1 : -1];
typedef char assert_palette_source_globals_equipment_data[(offsetof(s_palette_source_globals, equipment_data) == 0x124) ? 1 : -1];
typedef char assert_palette_source_globals_equipment[(offsetof(s_palette_source_globals, equipment) == 0x124) ? 1 : -1];
typedef char assert_palette_source_globals_relocation_count[(offsetof(s_palette_source_globals, relocation_count) == 0x130) ? 1 : -1];
typedef char assert_palette_source_globals_relocations[(offsetof(s_palette_source_globals, relocations) == 0x134) ? 1 : -1];
typedef char assert_palette_source_globals_style_count[(offsetof(s_palette_source_globals, style_count) == 0x150) ? 1 : -1];
typedef char assert_palette_source_globals_styles[(offsetof(s_palette_source_globals, styles) == 0x154) ? 1 : -1];
typedef char assert_palette_source_globals_group_count[(offsetof(s_palette_source_globals, group_count) == 0x158) ? 1 : -1];
typedef char assert_palette_source_globals_squad_groups[(offsetof(s_palette_source_globals, squad_groups) == 0x15c) ? 1 : -1];
typedef char assert_palette_source_globals_groups[(offsetof(s_palette_source_globals, groups) == 0x15c) ? 1 : -1];
typedef char assert_palette_source_globals_squad_count[(offsetof(s_palette_source_globals, squad_count) == 0x160) ? 1 : -1];
typedef char assert_palette_source_globals_squad_data[(offsetof(s_palette_source_globals, squad_data) == 0x164) ? 1 : -1];
typedef char assert_palette_source_globals_squads[(offsetof(s_palette_source_globals, squads) == 0x164) ? 1 : -1];
typedef char assert_palette_source_globals_squad_tree[(offsetof(s_palette_source_globals, squad_tree) == 0x164) ? 1 : -1];
typedef char assert_palette_source_globals_zone_count[(offsetof(s_palette_source_globals, zone_count) == 0x168) ? 1 : -1];
typedef char assert_palette_source_globals_zones[(offsetof(s_palette_source_globals, zones) == 0x16c) ? 1 : -1];
typedef char assert_palette_source_globals_firing_zones[(offsetof(s_palette_source_globals, firing_zones) == 0x16c) ? 1 : -1];
typedef char assert_palette_source_globals_candidate_zones[(offsetof(s_palette_source_globals, candidate_zones) == 0x16c) ? 1 : -1];
typedef char assert_palette_source_globals_position_zones[(offsetof(s_palette_source_globals, position_zones) == 0x16c) ? 1 : -1];
typedef char assert_palette_source_globals_character_count[(offsetof(s_palette_source_globals, character_count) == 0x178) ? 1 : -1];
typedef char assert_palette_source_globals_characters[(offsetof(s_palette_source_globals, characters) == 0x17c) ? 1 : -1];
typedef char assert_palette_source_globals_script_string_size[(offsetof(s_palette_source_globals, script_string_size) == 0x198) ? 1 : -1];
typedef char assert_palette_source_globals_script_strings[(offsetof(s_palette_source_globals, script_strings) == 0x19c) ? 1 : -1];
typedef char assert_palette_source_globals_script_count[(offsetof(s_palette_source_globals, script_count) == 0x1b8) ? 1 : -1];
typedef char assert_palette_source_globals_scripts[(offsetof(s_palette_source_globals, scripts) == 0x1bc) ? 1 : -1];
typedef char assert_palette_source_globals_script_data[(offsetof(s_palette_source_globals, script_data) == 0x1bc) ? 1 : -1];
typedef char assert_palette_source_globals_global_count[(offsetof(s_palette_source_globals, global_count) == 0x1c0) ? 1 : -1];
typedef char assert_palette_source_globals_global_data[(offsetof(s_palette_source_globals, global_data) == 0x1c4) ? 1 : -1];
typedef char assert_palette_source_globals_globals[(offsetof(s_palette_source_globals, globals) == 0x1c4) ? 1 : -1];
typedef char assert_palette_source_globals_cutscene_flags[(offsetof(s_palette_source_globals, cutscene_flags) == 0x1e4) ? 1 : -1];
typedef char assert_palette_source_globals_cutscene_titles[(offsetof(s_palette_source_globals, cutscene_titles) == 0x1f4) ? 1 : -1];
typedef char assert_palette_source_globals_title_strings_index[(offsetof(s_palette_source_globals, title_strings_index) == 0x204) ? 1 : -1];
typedef char assert_palette_source_globals_structure_count[(offsetof(s_palette_source_globals, structure_count) == 0x210) ? 1 : -1];
typedef char assert_palette_source_globals_sources[(offsetof(s_palette_source_globals, sources) == 0x214) ? 1 : -1];
typedef char assert_palette_source_globals_structures[(offsetof(s_palette_source_globals, structures) == 0x214) ? 1 : -1];
typedef char assert_palette_source_globals_order_count[(offsetof(s_palette_source_globals, order_count) == 0x240) ? 1 : -1];
typedef char assert_palette_source_globals_order_data[(offsetof(s_palette_source_globals, order_data) == 0x244) ? 1 : -1];
typedef char assert_palette_source_globals_orders[(offsetof(s_palette_source_globals, orders) == 0x244) ? 1 : -1];
typedef char assert_palette_source_globals_subtitle_strings_index[(offsetof(s_palette_source_globals, subtitle_strings_index) == 0x35c) ? 1 : -1];
typedef char assert_palette_source_globals_reference_count[(offsetof(s_palette_source_globals, reference_count) == 0x378) ? 1 : -1];
typedef char assert_palette_source_globals_references[(offsetof(s_palette_source_globals, references) == 0x37c) ? 1 : -1];
typedef char assert_palette_source_globals_reference_words[(offsetof(s_palette_source_globals, reference_words) == 0x37c) ? 1 : -1];
typedef char assert_palette_source_globals_filter_count[(offsetof(s_palette_source_globals, filter_count) == 0x3d0) ? 1 : -1];
typedef char assert_palette_source_globals_filters[(offsetof(s_palette_source_globals, filters) == 0x3d4) ? 1 : -1];


extern s_palette_source_globals *g_scenario;

/* A surface material, given as an index into the materials of the globals tag. The index lies at one place
   in the structure bsp and at another in the other tags (havok_surface_get_material_index). */
struct s_tag_block_entry
{
	byte unknown00[8];
	short bsp_material_index;
	byte unknown0a[6];
	short tag_material_index;
	byte unknown12[2];
};

/* The baked lighting of a placed object, which object_match_baked_lighting finds by the object's placement.
   The subkey counts only for placement source 0. */
struct s_match_entry
{
	dword key;
	short subkey;
	byte object_type;
	byte placement_source;
	byte unknown08[0x54];
};

/* The tag of the structure bsp that is loaded now, or null: the materials of its surfaces, the number of
   its clusters and the baked lighting of its objects. */
struct s_match_globals
{
	byte unknown00[0x10];
	s_tag_block_entry *entries;
	byte unknown14[0x9c - 0x14];
	long list_count;
	byte unknowna0[0x22c - 0xa0];
	long count;
	s_match_entry *match_entries;
};

extern s_match_globals *g_loaded_level_section;

/* the distances of the near and the far plane from the camera */
struct s_range
{
	real lo;
	real hi;
};

extern s_range g_render_clip_distances;

/* where the camera of a local user is, with the location of that point in the map */
struct s_player_state
{
	point3f position;
	byte location[0x50 - 0xc];
	real radius;
	byte unknown54[0xa0 - 0x54];
};

/* the camera of a local user; s_camera_observer_motion (camera_observer_motion.cpp) shows more of it */
struct s_camera_observer_state_view
{
	byte unknown00[0xb8];
	s_player_state state;
	byte unknown158[0x358 - 0x158];
};

extern s_camera_observer_state_view g_camera_observer_cameras[4];

/* These types with the s_input prefix hold game results for 16 players. In game_results_object.h,
   input_device() returns an s_input_device_view starting four bytes into a player record.
   The view extends four bytes past the end of that record. */
struct s_input_vector
{
	dword v[4];
};

struct s_input_entry_state
{
	byte unknown00[4];
	byte active;
	byte unknown05[0x4f];
	s_input_vector vector;
	byte unknown64[0x2c];
	char team_index;
	byte unknown91[0xb];
	short matchmaking_level;
	byte unknown9e[6];
};

struct s_input_counter
{
	word value : 15;
	word flag : 1;
};

struct s_input_device_view
{
	byte active;
	byte unknown01;
	byte participant_identity[0xe];
	byte data[0x7c];
	char slot;
	byte unknown8d[0x13];
	char button;
	byte unknownA1;
	short axis;
};

/* Every counted statistic of the game results. groups has 0x1b5 counters for each player: 45 statistics,
   the medals from 0x2d on, and from 0x4e on 8 for each category of damage. pairs counts how often each
   player killed and was killed by each other one, and counters has the 45 statistics of each team. */
struct s_input_counters
{
	union
	{
		s_input_counter all[0x2020];
		struct
		{
			s_input_counter groups[16][0x1b5];
			s_input_counter pairs[16][16][2];
			s_input_counter counters[16][0x2d];
		};
	};
};

struct s_input_device_globals
{
	byte match_header[0x30];
	s_input_entry_state entries[16];
	byte unknowna70[4];
};
typedef char assert_input_device_globals_size[(sizeof(s_input_device_globals) == 0xa74) ? 1 : -1];

/* input_gamepad_state_initialize clears the four gamepads' settings and applies their defaults.
   It records which gamepads are connected at offsets 0x1b4 through 0x1b7 and sets byte 0x1b8. */
extern byte g_input_gamepad_globals[0x1bc];
#if GAME_BUILD
/* In the PC version this time is a part of the record, because input_gamepad_state_initialize clears both
   at once. The matching build keeps it apart, as the original's code for player_control_read_gamepad needs
   it so. */
#define g_input_gamepad_change_grace_start_time (*(dword *)(g_input_gamepad_globals + 0x1b0))
/* Five fields of the window manager (window_channels.h) that the game also reads and writes by their own
   addresses. In the PC version they lead into the manager, because separate globals would be second copies
   that it never sees. The matching build keeps them apart, because joining them moves the manager's data
   and changes code. */
class c_window_manager;
extern c_window_manager g_window_manager;
// A field, given by its address in the original, where the window manager starts at 0x54d598.
#define WINDOW_MANAGER_FIELD(type, address) (*(type *)((byte *)&g_window_manager + ((address) - 0x54d598)))
#define g_window_manager_shell_mode WINDOW_MANAGER_FIELD(char, 0x54d5a8)
#define g_window_manager_near_depth WINDOW_MANAGER_FIELD(real, 0x54d5ac)
#define g_window_manager_reference_depth WINDOW_MANAGER_FIELD(real, 0x54d5b0)
#define g_window_manager_far_depth WINDOW_MANAGER_FIELD(real, 0x54d5b4)
#define g_window_manager_time_ms WINDOW_MANAGER_FIELD(dword, 0x54d5b8)
#endif

/* a pitch range of a sound: its first permutation and their count */
struct s_permutation_set
{
	byte unknown00[8];
	short first_index;
	short count;
};

/* sound_choose_unused_permutation divides chance by 65535 to get the probability of skipping this
   permutation. In mirror mode it replaces probabilities of at least 0.5 with their complements. */
struct s_permutation_chance
{
	byte unknown00[2];
	word chance;
	byte unknown04[12];
};

/* The sound globals tag of the map. sets are the pitch ranges and chances the permutations. bits holds,
   packed, which permutations were used already. entries has 0x1c bytes for each sound promotion. */
struct s_sound_globals
{
	byte unknown00[0x24];
	s_permutation_set *sets;
	byte unknown28[4];
	s_permutation_chance *chances;
	byte unknown30[4];
	byte *class_definitions;
	byte unknown38[4];
	byte *bits;
	byte unknown40[0x4c - 0x40];
	byte *entries;
};

extern s_sound_globals *g_sound_globals_definition;

/* the index of the loaded structure bsp in the scenario, or NONE */
extern short g_scenario_loaded_structure;

/* The physical memory (physical_memory_stages.h) is a stack of stages, each with its lowest address and its
   current top. Memory is taken from the top downward. */
#include "launch_stack_storage.h"

/* While g_network_time_is_fixed is set, the network code uses g_network_time_fixed_value as the current
   time in milliseconds, and else the system's clock. */
extern byte g_network_time_is_fixed;
extern long g_network_time_fixed_value;

/* the allocator that places pools inside the game state, and the pools of the cloths and of the widgets
   (antennas, cloths and liquids) of objects */
extern c_data_allocator *g_game_state_allocator;
extern s_record_pool *g_cloths;
extern s_record_pool *g_object_widgets;


extern s_record_pool *g_prop_trackings;

/* The start of a local player's slot, as other files read it; s_player_slot_view (player_slots.h) is the
   whole. The second base starts at 0x470, where the slot keeps its online user. */
struct s_player_slot_head
{
	dword flag0 : 1;
	dword flag1 : 1;
	dword flag2 : 1;
	dword flag3 : 1;
	dword signed_in : 1;
	dword is_live_user : 1;
	dword flag6 : 1;
	dword flag7 : 1;
	byte session_user_index[0x114 - 0x4];
	struct
	{
		dword unknown0 : 1;
		dword vibration_disabled : 1;
	} settings;
	byte unknown118[0x470 - 0x118];
};

struct s_player_slot_flags
{
	byte unknown00[8];
	byte flags;
};

struct s_player_slot : s_player_slot_head, s_player_slot_flags
{
	byte unknown479[0xc70 - 0x479];
};

/* an event that a controller sends to the menus (window_manager_dispatch_controller_event) */
struct s_controller_event
{
	long type;
	long controller;
	long value;
	short amount;
};

/* The slots and what belongs to them. player_slots_initialize clears all of it at once. */
struct s_player_slots_storage
{
	s_player_slot slots[4];
	s_controller_event events[4];   /* events that wait to be sent, one at each update */
	bool reconnect[4];              /* set for a controller that the player must be asked to plug in again */
	bool menu_input_blocked;
};
typedef char player_slots_storage_size[sizeof(s_player_slots_storage) == 0x3208 ? 1 : -1];

/* In the code g_player_slots means the four slots and not the whole record. A file that defines the record
   has to #undef the name first. */
extern s_player_slots_storage g_player_slots;
#define g_player_slots (g_player_slots.slots)

/* The seeds of the random numbers. The game, its scripts and the behaviors of actors draw from
   deterministic_seed, which must stay the same on every machine. seed starts from the time and mostly
   serves sounds and effects. */
struct s_random_globals
{
	dword deterministic_seed;
	dword seed;
};

extern s_random_globals *g_random_seeds;

/* the unit vectors that random_unit_vector chooses from */
extern vector3f g_random_unit_vector_table[1026];

/* one bit for each of up to 512 portals that machines control, set while the portal is open */
struct s_machine_portal_mask
{
	byte unknown00[0x40];
};

extern s_machine_portal_mask *g_machine_portal_open_bits;

/* the pool of device groups (devices.cpp), 12 bytes each, whose values devices share */
struct s_device_group_globals
{
	s_record_pool *groups;
	bool initialized;
};

extern s_device_group_globals g_device_groups;

/* a firing position, given by two indices, which are NONE in g_firing_position_none */
struct s_reference
{
	short entry_index;
	short block_or_type;
};

/* What the behaviors of actors share (slot_handler.h). The results are what a behavior returns: none (-1)
   when it has ended or nothing was chosen, continue (-2) while it goes on, and abort (-3) when the group it
   belongs to should end too. While an actor decides, a behavior may run if it is not marked with the
   decision stamp, allows every state in g_actor_behavior_state_mask, and has its bit in
   g_actor_behavior_allowed_types. The running stamp marks the behaviors that an actor runs. */
extern short g_actor_behavior_result_none;
extern short g_actor_behavior_result_continue;
extern s_reference g_firing_position_none;
extern long g_actor_behavior_decision_stamp;
extern dword g_actor_behavior_state_mask;
extern dword g_actor_behavior_allowed_types[5];
extern long g_actor_behavior_running_stamp;
/* zeros; the network code compares an identifier with them to see whether it is absent */
extern byte g_network_empty_identifier[12];
extern short g_actor_behavior_result_abort;
extern s_record_pool *g_command_scripts;
extern s_record_pool *g_squads;
extern s_record_pool *g_joint_states;

struct s_ai_index_pair
{
	long unknown0;
	long unknown4;

	/* sets both to NONE, in one fill */
	void clear()
	{
		memset(this, NONE, sizeof(*this));
	}
};

/* The state of the AI, 0x374 bytes in the game state (ai.cpp). Scripts set some of its flags. */
struct s_ai_globals
{
	bool enabled;
	bool active;
	bool was_enabled;
	byte unknown03[0x14 - 0x3];
	long first_unassigned_actor_index;
	byte unknown18[0x20 - 0x18];
	bool vocalizations_enabled;
	byte unknown21;
	short vocalization_silence_ticks;
	s_ai_index_pair unknown24;
	s_ai_index_pair unknown2c;
	s_ai_index_pair unknown34;
	byte unknown3c[0x340 - 0x3c];
	bool grenades_enabled;
	byte unknown341[0x364 - 0x341];
	long last_spawned_index;
	byte unknown368[4];
	long last_player_shot_time;
	long next_prop_reclaim_time;
};

extern s_ai_globals *g_ai_shared_state;

/* unit_index identifies the vehicle whose seat the AI reserves for the player. The timer starts at
   ten seconds when the player exits or five when an actor yields the seat. It counts down only
   while the player is away from the vehicle. */
struct s_ai_player
{
	long player_index;
	long unit_index;
	short reserved_seat_index;
	short seat_reservation_ticks;
	long last_shot_time;
	byte unknown10[0x1c - 0x10];
};

#define MAXIMUM_AI_PLAYERS 2

extern s_ai_player *g_ai_player_records;

/* the sets of firing points that are made while the game runs (dynamic_firing_points.cpp), and the
   vocalizations of the actors */
extern s_record_pool *g_ai_dynamic_firing_points;
extern s_record_pool *g_vocalization_records;

/* an allocator that is backed by virtual memory; many pools outside the game state use it */
extern c_data_allocator *g_memory_virtual_allocator;

/* The memory that Havok gets in the scratch buffers of the AI when its own runs out (havok_memory_pools.h).
   It is null while the AI uses the buffers itself. */
class c_havok_fixed_memory;
extern c_havok_fixed_memory *g_havok_scratch_pool;

/* The Havok components (havok_components.cpp), which join objects to their physics bodies, up to 512, and
   the number of objects that have one, a part of the saved game. g_havok_components_enabled is false while
   there is no bsp or the game is saved or loaded; the limit is then checked with the number of objects. */
extern s_record_pool *g_havok_components;
extern long *g_havok_object_count;
extern bool g_havok_components_enabled;

/* the language of the game's text, or NONE until it is first asked for (main_map_resources.cpp) */
extern long g_game_language;

/* The first is set when an update could not be queued or applied, so that the next frame halts the
   simulation. The second is set once it is halted. */
extern byte g_simulation_halt_requested;
extern byte g_simulation_halted;

/* The functions called around a save or a load of the game state (game_state_modules.cpp): entries 5 to 9
   before a load and entries 10 to 29 after it. */
typedef void (__stdcall *game_module_proc)(dword);
extern game_module_proc g_game_state_module_callback_table[30];

/* The state of the transport layer (transport.cpp), with the functions that the network modules register
   for its startup, shutdown and reset. Each is called with the context it was registered with. */
typedef void (__stdcall *transport_transition_function)(void *context);
struct s_transport_globals
{
	bool initialized;
	bool started;
	bool link_up;
	byte unknown03;
	long transition_function_count;
	transport_transition_function initialization_callbacks[8];
	transport_transition_function shutdown_functions[8];
	transport_transition_function reset_functions[8];
	void *contexts[8];
};
extern s_transport_globals g_transport_globals;
struct s_network_session_state_view;

/* The effects that change what a player sees and feels: the fade of the screen, the flash of color, the
   kick and the shake of the camera, and the rumble (camera_effects.cpp, gamepad_rumble.cpp). s_game_speed
   and the types with the s_speed prefix store these effects. */
struct s_speed_shake
{
	real scale;
	vector3f vector;
};

/* a flash of the screen; shake is its color, with alpha in scale and red, green and blue in vector */
struct s_speed_request
{
	short type;
	short priority;
	real duration;
	short curve;
	byte unknown0a[2];
	real amount;
	s_speed_shake shake;
};

/* A kick of the camera. The parameters are the curve of its fade, its angle, and its distance along the
   direction of the kick; lower and upper are the bounds of the random offset to the side. */
struct s_speed_bounds
{
	real duration;
	real kick_parameters[3];
	real lower;
	real upper;
};

/* A shake of the camera: its duration in seconds, the curve of its fade, its distance, its angle, the curve
   of its wave, the period of the wave in seconds, and the share of the wave in the strength. */
struct s_speed_values
{
	real value[7];
};

/* The effects of one local player. decay is the strength of the damage indicators above, left, below and
   right, which go dark in a quarter of a second. */
struct s_speed_slot
{
	vector3f forward;
	vector3f vector;
	s_speed_request request;
	s_speed_bounds bounds;
	s_speed_values shake_settings;
	real rumble_and_shake[4];
	short shake_fade_ticks;
	short flash_ticks;
	short kick_ticks;
	short shake_ticks;
	byte decay[4];
	union
	{
		byte flags;
		struct
		{
			byte has_new_flash : 1;
			byte has_new_kick : 1;
			byte has_new_shake : 1;
		};
	};
	byte damage_direction_intensity;
	byte unknown8a[0x98 - 0x8a];
	real shake_priority;
	real kick_priority;
};

/* The fade of the whole screen and the shake that scripts start. duration is in ticks, NONE when there is
   no fade. reverse is set for a fade to the color, and not for one back from it. */
struct s_game_speed
{
	long start_time;
	short duration;
	bool reverse;
	byte unknown07;
	point3f point;
	real angles[3];
	long shake_strength;
	short remaining_fade_ticks;
	short fade_duration_ticks;
	union
	{
		dword flags;
		struct
		{
			dword is_shake_active : 1;
			dword is_fading_out : 1;
			dword : 30;
		};
	};
	long time2c;
	s_speed_slot slots[4];
};

/* a rumble effect that plays: the tag (a) and the effect in it (b), both NONE when the entry is free */
struct s_speed_table_item
{
	long a;
	long b;
	real scale;
};

struct s_speed_table_entry
{
	s_speed_table_item items[8];
	real timers[8];
	real base_left_motor;
	real base_right_motor;
};

/* the rumble of each local player, and the motor levels of the shake that all of them feel */
struct s_speed_table
{
	s_speed_table_entry entries[4];
	real shake_left_motor;
	real shake_right_motor;
	real shake_scale;
};

extern s_game_speed *g_camera_effects_globals;
extern s_speed_table *g_rumble_state;
/* The color of the screen fade. While g_screen_fade_uses_scenario_color is set, the fade is white or black
   instead, by a flag of the scenario. */
extern point3f g_screen_fade_color;
extern byte g_screen_fade_uses_scenario_color;

/* what a player can do, one bit each, as scripts ask for it and block it */
struct s_player_control_flags
{
	dword has_requested_interaction : 1;
	dword has_requested_jump : 1;
	dword has_confirmed : 1;
	dword has_cancelled : 1;
	dword has_trigger_input : 1;
	dword has_requested_grenade : 1;
	dword has_requested_melee : 1;
	dword has_requested_weapon_switch : 1;
	dword has_requested_grenade_switch : 1;
	dword has_requested_zoom : 1;
	dword has_looked_up : 1;
	dword has_looked_down : 1;
	dword has_turned_left : 1;
	dword has_turned_right : 1;
	dword bit14 : 1;
	dword bit15 : 1;
	dword bit16 : 1;
	dword bit17 : 1;
	dword has_pressed_start : 1;
	dword has_pressed_back : 1;
	dword has_toggled_flashlight : 1;
	dword forces_upward_look : 1;
	dword forces_downward_look : 1;
	dword was_stick_pushed_up : 1;
	dword was_stick_pushed_down : 1;
	dword : 7;
};

/* the direction that a view faces */
struct s_view_angles
{
	real yaw;
	real pitch;
};

struct s_player_control_view
{
	byte unknown00[0x10];
	union
	{
		struct
		{
			real yaw;
			real pitch;
		};
		s_view_angles angles;
	};
	byte unknown18[0x2e - 0x18];
	short index;
	byte unknown30[0x89 - 0x30];
	bool flag;
	byte unknown8a[0x94 - 0x8a];
};

/* The control state of the local players (player_control_view.cpp). action_mask notes what the players do,
   for scripts to ask about, and suppression_mask blocks it. An interaction, a confirm or a cancel in
   input_lock_mask stays blocked until its button is let go. */
struct s_player_control_globals_view
{
	byte flag;
	byte unknown01[3];
	union
	{
		dword action_mask;
		s_player_control_flags action_flags;
	};
	union
	{
		dword suppression_mask;
		s_player_control_flags suppression_flags;
	};
	union
	{
		dword input_lock_mask;
		s_player_control_flags bitsc;
	};
	dword look_restrictions;
	s_player_control_view entries[4];
};

extern s_player_control_globals_view *g_player_control_globals;

/* white and black, as three reals for red, green and blue */
extern point3f *g_color_rgb_white;
extern point3f *g_color_rgb_black;

/* the open session search, the session last seen, and the presence that was published (session_lobby.cpp) */
struct s_peer_list_globals
{
	bool active;
	/* the session id and the membership value that the players' properties were last refreshed for */
	bool has_cached_membership;
	byte session_id[8];
	byte unknown0a[2];
	long membership_value;
	/* the presence state that was published last, its minutes, and when it began */
	long presence_state;
	short presence_minutes;
	short unknown16;
	dword presence_start_time;
	/* Choosing to leave suppresses the lost session dialog until the lobby state is cleared. */
	bool leave_was_chosen;
	bool session_booted; /* set when a session is left that had been booted (session_states.cpp) */
	byte unknown1e[0x20 - 0x1e];
};

extern s_peer_list_globals g_session_lobby_state;

/* opaque white */
extern color4f const *g_color_argb_white;

/* how the text drawing code draws the next text (text_layout.cpp) */
struct s_draw_string_globals
{
	long font;
	dword flags; /* bit 0: wrap lines only where breaking is allowed */
	long style;
	long justification;
	color4f color;
	bool shadow;
	byte unknown21[3];
	color4f drop_shadow_tint;
	/* moves the four vertices of each character; it gets the parameter below (hud_prompt_on_quad_draw) */
	bool (__stdcall *vertex_proc)(real *vertices, long parameter);
	long vertex_proc_parameter;
	short tab_stop_count;
	short tab_stops[16];
	short first_line_indent;
	short hanging_indent;
	short unknown62;
};

extern s_draw_string_globals g_text_draw_state;

/* The lightmap tag of the loaded structure bsp, or null when it has none. Each file reads the elements of
   its array through a type of its own. */
struct s_bsp_locations;
struct s_lightmap_resources_view;
struct s_structure_bsp_globals
{
	byte unknown00[0x80];
	long count;
	union
	{
		s_bsp_locations *locations;
		s_lightmap_resources_view *bsp;
	};
};

extern s_structure_bsp_globals *g_level_baked_lighting;

/* the status message that a local user sees: its type (index), and its definition in the multiplayer
   globals or NONE */
struct s_local_engine_player
{
	long index;
	union
	{
		byte unknown04[8];
		struct
		{
			long value04;
			long notice_definition_index;
		};
	};
};

/* What the multiplayer game keeps for each local user. timers counts the ticks that the scoreboard has been
   opening, up to a quarter of a second, and back down as it closes. talking_frames counts for how many
   ticks in a row each player has been heard talking. */
struct s_local_engine_state
{
	byte timers[4];
	byte scoreboard_state[0x18 - 4];
	s_local_engine_player players[4];
	short talking_frames[4][16];
};

typedef char assert_talking_frames_offset[(offsetof(s_local_engine_state, talking_frames) == 0x48) ? 1 : -1];
typedef char assert_local_engine_state_size[(sizeof(s_local_engine_state) == 0xc8) ? 1 : -1];

extern s_local_engine_state g_game_engine_local_state;

/* Who hears whom (network_voice.cpp); each mask has one bit for a player. By listener, the speaker and the
   headset masks have the talkers heard through each of the two. By talker, the proximity, radio and dead
   masks have the players that the voice goes to: those nearby, those reached by radio, and the other dead
   for a dead player. */
struct s_voice_player_settings
{
	bool initialized;
	byte unknown01[3];
	long proximity_masks[16];
	long radio_recipient_masks[16];
	long dead_recipient_masks[16];
	long routed_talker_mask;
	long speaker_talker_masks[16];
	long headset_talker_masks[16];
	long last_radio_time[16];
	long distance_volume;
	long directional_volume;
	bool uses_linear_gain;
	byte unknown191[3];
	long talk_start_time[16];
	long last_talk_time[16];
};

struct s_voice_routing
{
	bool enabled;
	byte unknown01[3];
	s_voice_player_settings settings;
};

extern s_voice_routing g_voice_routing;

extern s_record_pool *g_prop_references;
extern s_record_pool *g_props;

extern char const g_map_introduction_path_literal[];
extern char const g_map_campaign_shared_path_literal[];
extern char const g_map_shared_path_literal[];
extern real const g_real_math_two_pi;
extern real const g_visibility_byte_fraction_scale;
extern real const g_placement_default_leaf_radius;
extern real const g_math_degrees_to_radians;
extern real const g_placement_default_search_radius;
extern real const g_particle_immediate_impact_fraction;
extern real const g_player_look_pitch_threshold;
extern real const g_unit_animation_weight_scale;
extern real const g_havok_mass_ratio_floor;
extern real const g_view_fallback_horizontal_fov;
extern real const g_character_flight_rest_threshold;

#endif
