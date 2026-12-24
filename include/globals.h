#include "transport_and_player_cache.h"
/* GLOBALS.H: globals shared by more than one source file (defined in
src/globals.cpp) */

#ifndef GLOBALS_H
#define GLOBALS_H

#include "real_math_types.h"
#include "network_configuration_records.h"
#include "input_gamepads.h"
#include "data_array.h"
#include <stddef.h>
#include <string.h>

/* the game time globals (0x24 bytes); field_2_3 is read by
   firing position code; scale is 1.0 once initialized */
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

/* g_object_headers: the object header data, a data array (data_array.h) whose
   elements (12 bytes each: 8 unknown bytes, then the object pointer) each
   source file views through its own s_object_header */
extern s_record_pool *g_object_headers;

/* the word of flags at 0x10a of an object, read as one-bit fields
   (src/object_base_type.cpp, src/render_lights_shadows_sky.cpp) */
struct s_object_flags_10a
{
	byte unknown000[0x10a];
	word bit0 : 1;
	word bit1 : 1;
	word has_died : 1;
	word : 13;
};

/* a player of the game options (0xe4 bytes). The identity and the configuration
   are copied into the player's record in the game results (195a40) */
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

/* g_current_game_options: the game options. 016a90 reads the state at +8, 03d380 and
   072c70 the mode at +0xc, 146240 the ticks per second at +0xe, the session
   states (058dd0) the ids and positions at +0x10..+0x20 and the flag at
   +0x1120 (also read by 096e90); the script functions (hs_game_evaluators)
   read the difficulty at +0x132 and the flags at +0x130 and +0x134, and
   set the value at +0x11fa and the object index at +0x11fc */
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
	/* the cluster masks game_clusters_update (game_loop.cpp) keeps: the clusters
	   every player sees, those the local players see, and the first with
	   the actors' clusters and the focus cluster's view added */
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

/* the timed message's colour and its two tick counts (+0xcc of the HUD
   globals) */
struct s_hud_timed_message_definition
{
	dword color;
	byte unknown04[0x1c - 0x4];
	short display_ticks;
	short fade_ticks;
};

/* the hud globals definition (g_hud_tag_settings): message timing and colors, the
   motion sensor's range at +0x290 and the string list at +0x3fc */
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

/* the multiplayer globals (g_multiplayer_match_state): the engine index at +0xc14 selects the
   engine object in g_game_engine_table; value24 is read by 0a45d0; the 16 slot
   identifiers at +0x2c are read by the entity definitions of 09a5e0 */
struct s_name18
{
	word c[9];
};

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

struct s_stats
{
	long l[9];
};

/* a multiplayer teleporter (teleporters.cpp): the entrance and exit markers
   (types 7 and 8) found for one key */
struct s_teleporter
{
	long entrance_marker_index;
	long exit_marker_index;
	long recharge_ticks;        /* ticks until the teleporter works again */
	long blocked_message_ticks; /* ticks until the blocked message shows again */
};
typedef char assert_teleporter_size[(sizeof(s_teleporter) == 0x10) ? 1 : -1];

/* a player's entry (0x1c bytes) in the multiplayer globals' scores */
struct s_game_engine_player_points
{
	byte unknown00[4];
	short score;
	byte unknown06[0x1c - 0x6];
};

/* a team's entry (0x12 bytes) in the multiplayer globals' scores */
struct s_game_engine_team_points
{
	byte unknown00[4];
	short score;
	byte unknown06[0x12 - 0x6];
};

/* the multiplayer globals' scores (at +0x304) */
struct s_game_engine_scores
{
	s_game_engine_player_points players[16];
	s_game_engine_team_points teams[8];
	byte unknown250[0x254 - 0x250];
};
typedef char assert_game_engine_player_points_size[(sizeof(s_game_engine_player_points) == 0x1c) ? 1 : -1];
typedef char assert_game_engine_team_points_size[(sizeof(s_game_engine_team_points) == 0x12) ? 1 : -1];
typedef char assert_game_engine_scores_size[(sizeof(s_game_engine_scores) == 0x254) ? 1 : -1];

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
	long statborg_entity_index;              /* the statborg's identifier (game_engine_entity_definitions.cpp) */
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

/* the engine objects, indexed by g_multiplayer_match_state->engine_index (engine_peer.h) */
class c_engine_peer;
extern c_engine_peer *g_game_engine_table[11];

/* g_local_player_assignments: a table of indices (entries at +0xc) */
struct s_index_table
{
	byte local_player_header[0xc];
	long entries[4];
};

extern s_index_table *g_local_player_assignments;

/* the next active local player after index (the first for NONE), as
   players_next_active_local_player finds it; a copy for the callers retail inlines it into
   (players_next_active_local_player itself stays out of line: retail calls it from 0x1391ed,
   0x219ed0 and 0x240820) */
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

/* g_checkpoint_sequence_globals: a sequence the scripts step through (hs_game_evaluators starts
   its stages and reads it; 03d380 and 225f80 reset it): the current stage,
   the time it started at +8, and two fields cleared on each new stage.
   unknown10 (0x4701fc, NONE in retail's data) is an index whose address
   0x226190 passes to several queries. That address escaping makes retail
   treat the whole struct as aliased: the stage setters of
   hs_game_evaluators (0x2a9c30, 0x2a9c90, 0x2a9cd0, 0x2ac3a0) should match
   once 0x226190 is decompiled (all four matched in a test build that took
   the address). */
struct s_sequence_globals
{
	long stage;
	long retry_delay_ticks;
	long start_time;
	short safe_check_count;
	long blocking_object_index;
};

extern s_sequence_globals g_checkpoint_sequence_globals;

/* globals shared between the game state lifecycle callbacks (batch 24-1) and
   the game state code (03d380) */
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

/* g_object_looping_sound_globals: the object looping sounds state (0x244 bytes, allocated by
   1887d0; defined in game_state_module_callbacks.cpp) */
/* a sound and one of its permutations, as two indices */
struct s_sound_permutation_reference
{
	char pitch_range_index;
	char permutation_index;
};

/* a slot (0x10 bytes); the impulse sounds of 0x18bf90 use the same slots:
   their tag index, start time and object */
struct s_looping_sound_slot
{
	long datum_index;
	long end_time;
	long source_index;
	s_sound_permutation_reference permutation;
	bool active;
	byte unknown0f;
};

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

/* g_movie_player_state: the Bink state (movie_player.cpp); the memory callbacks are
   registered by video_playback_setup (155ea0) */
struct s_bink_globals
{
	byte initialized;
	byte has_vblank_override;
	byte needs_frame_decode;
	byte can_skip;
	byte finished;
	byte unknown05[3];
	dword flags;
	void *movie;
	short width;
	short height;
	dword copy_flags;
	struct D3DTexture *texture;
	byte texture_header[0x14];	/* the D3DTexture header 0x23e340 fills */
	byte unknown30[0x3c - 0x30];
	byte material[0xd4 - 0x3c];
	byte *permanent_memory;
	long permanent_memory_used;
	long permanent_memory_size;
};

extern s_bink_globals g_movie_player_state;
#define g_bink_movie (g_movie_player_state.movie)

/* g_decal_vertex_cache (decals) and g_firing_position_owners: tables of callbacks at the start, then the
   allocator that built them */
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

/* g_tag_instances: the tag instances (16 bytes each: the data pointer is at +8);
   batches 2-5 (animation tag data) and an earlier bitmap batch view the same
   data pointer with different types */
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

/* a default point and vector, shared by the camera and animation code
   (a vector in 2-7, a point in 2-3: three reals either way) */
extern point3f *g_real_math_origin3d;

/* g_globals_tag: the globals holding a tag header at +0xc0 (only used when the
   pointer at +0xc0 is set; the one at +0xc4 is read in that case), used by
   the animation (2-1) and sound (2-2) code */
struct s_tag_header
{
	byte unknown00[4];
	dword datum_index;
};

struct s_table_a;
struct s_table_b;

struct s_damage_table;

struct s_tag_header_globals
{
	byte unknown00[0xc0];
	s_tag_header *header;
	s_tag_header *header_alt;
	byte unknownc8[0xd4 - 0xc8];
	s_damage_table *damage_table;
	byte unknownd8[0x16c - 0xd8];
	long index;
	void *a_valid;
	s_table_a *a;
	void *b_valid;
	s_table_b *b;
};

extern s_tag_header_globals *g_globals_tag;

/* the globals' material table (+0x150 count, +0x154 elements of 0xb4 bytes) */
inline byte *global_material_get(short index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < *(long *)((byte *)g_globals_tag + 0x150))
		result = *(byte **)((byte *)g_globals_tag + 0x154) + index * 0xb4;
	return result;
}

/* g_real_math_zero_vector3d: a default vector, read by the camera (2-10) and animation code */
extern vector3f *g_real_math_zero_vector3d;

/* the animation sampling state, shared by the samplers and the codecs' channel
   decoders (src/animation_channel_decoders.cpp, src/animation_keyframe_decoders.cpp; the
   data layouts are in animation_channel_decoders.h): g_animation_rotation_channel_index, g_animation_translation_channel_index and g_animation_scale_channel_index
   index the current rotation, translation and scale channel, and the
   decoders write the node to *g_animation_decode_output */
struct s_animation_data;
struct s_animation_output;
extern long g_animation_rotation_channel_index;
extern long g_animation_translation_channel_index;
extern long g_animation_scale_channel_index;
extern s_animation_output *g_animation_decode_output;

/* the object type definitions, indexed by object type (108a90, 108fd0) */
struct s_object_type_definition;
extern s_object_type_definition *g_object_type_definition_table[13];

/* the game state allocator: game_state_globals (game_state_memory.h) is at 0x4e6080 */

/* the default axis (a vector) and the pi constant of the vector math
   (11cc90, 11d180) */
extern vector3f *g_real_math_forward3d;
extern vector3f *g_real_math_left3d;
extern vector3f *g_real_math_up3d;
extern c_data_allocator *g_memory_noop_allocator;
extern real g_vector_half_turn_radians;

/* data arrays (data_array.h): g_online_tasks (0b49a0), g_actors (clumps, 26b230;
   slot owners, 1a8080), g_clumps and g_props (clumps, 26b230), g_prop_references
   (26bda0), g_player_records (the players; 0699a0, 072c70, 096e90) and the arrays of
   03d380 */
extern s_record_pool *g_online_tasks;
/* g_player_records: the players (elements of 0x21c bytes) */
extern s_record_pool *g_player_records;

/* g_network_heap_allocator: the allocator interface (slots 0, 1, 5, 10 and 13 are used; get_info
   returns whether the block was found) and the count of live blocks, shared by
   081f80, 08ad30, 08b110, 096e90 and 097d80 */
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

/* g_network_heap_allocator is read as a member of a global aggregate: retail's allocator reads in 0x97d80 let its count,
   whose address went to a virtual call, share a frame slot with a later loop's spill, which a load
   through a plain pointer global prevents. The aggregate's other members are not recovered yet (its
   neighbours g_network_heap_size, the heap size, and g_network_heap_memory, the heap memory, are set up with it by 0x81780). */
struct s_network_heap_globals
{
	s_allocator_globals *allocator;
};

extern s_network_heap_globals g_network_heap;
#define g_network_heap_allocator (g_network_heap.allocator)

/* the pairs of structure bsp and bit that map to the breakable surface slots
   (183ee0, 09a5e0) */
struct s_slot_pair
{
	long a;
	long b;
};

/* g_breakable_surface_slot_tables: the slot tables that map entries to those slots (183c60, 183ee0),
   the identifiers in the slots of the multiplayer globals' slot table
   (g_breakable_surface_entity_ids: 09a5e0, 183c60) and the structure bsp and bit of each slot
   index (g_breakable_surface_slot_sources) */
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
#define g_breakable_surface_entity_ids (g_breakable_surface_slot_tables.slot_identifiers)
#define g_breakable_surface_slot_sources (g_breakable_surface_slot_tables.slot_pairs)

/* g_havok_memory_allocator: another allocator (1efac0) */
extern c_allocator *g_havok_memory_allocator;

/* a real zero, read by 16ae0 and 1efac0 */
extern real g_math_real_zero;

/* g_actors: a datum array (clumps, 26b230; slot owners, 1a8080) */
extern s_record_pool *g_actors;

/* g_clumps: a datum array (clump objects; 26b230, 26bda0) */
extern s_record_pool *g_clumps;

/* g_scenario: the globals with the entry table at +0x10c (1eb8a0, 19c1d0) and
   the palette sources at +0x214 (0158f0) */
struct s_unknown_entry;
struct s_palette_source;

/* the entries of the marker table at +0x11c (2420a0), 32 bytes each */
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

struct s_palette_source_globals
{
	byte unknown00[0x12];
	byte flags;
	byte unknown13[0x10c - 0x13];
	s_unknown_entry *entries;
	byte unknown110[0x118 - 0x110];
	long marker_count;
	s_marker_entry *marker_entries;
	byte unknown120[0x214 - 0x120];
	s_palette_source *sources;
};

extern s_palette_source_globals *g_scenario;

/* g_loaded_level_section: the match globals. The entries at +0x10 are read by 1ee340; the
   count and match entries at +0x22c are read by 0bfd20. */
struct s_tag_block_entry
{
	byte unknown00[8];
	short bsp_material_index;
	byte unknown0a[6];
	short tag_material_index;
	byte unknown12[2];
};

struct s_match_entry
{
	dword key;
	short subkey;
	byte object_type;
	byte placement_source;
	byte unknown08[0x54];
};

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

/* g_render_clip_distances: the depth range (0350e0, 023540); initialised from 0x467014 by 0167a0 */
struct s_range
{
	real lo;
	real hi;
};

extern s_range g_render_clip_distances;

/* g_camera_observer_cameras: the local players (170d70, 03d380) */
struct s_player_state
{
	point3f position;
	byte location[0x50 - 0xc];
	real radius;
	byte unknown54[0xa0 - 0x54];
};

struct s_camera_observer_state_view
{
	byte unknown00[0xb8];
	s_player_state state;
	byte unknown158[0x358 - 0x158];
};

extern s_camera_observer_state_view g_camera_observer_cameras[4];

/* input-device state, shared by 196d20 (the entries) and 1969d0.
   g_game_results_player_records (0xa74 bytes) holds 16 entries of 0xa4 bytes from +0x30.
   1969d0 reads them from 0x511034 (g_game_results_player_records + 0x34) with its own layout
   (s_input_device_view, which runs past the entry into the next one),
   through input_device(). */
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

/* g_game_results_counters: the input counters, 0x4040 bytes. The record of one tick
   (game_results_record_and_updates.cpp) copies it whole. g_game_results_medal_counters and g_game_results_category_counters are the
   counters at +0x5a and +0x9c of its first group; g_game_results_versus_counters is the pair block
   and g_game_results_team_counters the per-controller block. */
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

#define g_game_results_medal_counters (&g_game_results_counters.groups[0][0x2d])
#define g_game_results_category_counters (&g_game_results_counters.groups[0][0x4e])
#define g_game_results_versus_counters (&g_game_results_counters.pairs[0][0][0])
struct s_input_device_globals
{
	byte match_header[0x30];
	s_input_entry_state entries[16];
	byte unknowna70[4];
};
typedef char assert_input_device_globals_size[(sizeof(s_input_device_globals) == 0xa74) ? 1 : -1];

/* g_game_results_player_records and input_device() are in include/game_results_object.h */

/* g_simulation_entity_priority_table: the creation weights of the object types, 0x4c bytes per entry (turret and vehicle entity definitions) */
#define g_simulation_entity_priority_table (g_network_configuration.creation_weights)

/* 0x217bc0 clears all 0x1bc bytes, records the four controller connection
   flags at 0x51ebcc and enables input at 0x51ebd0. */
extern byte g_input_gamepad_globals[0x1bc];
#if GAME_BUILD
/* the time of the last input: 0x217bc0 clears it with the record, so it must be a part of it. The checker's build keeps
   it apart, as the joined form costs 0x185be0 its match. */
#define g_input_gamepad_change_grace_start_time (*(dword *)(g_input_gamepad_globals + 0x1b0))
/* Ten fields of the window manager at 0x54d598 (window_channels.h), which the game also reads and writes by their own
   addresses: as separate globals they would be second copies that the manager never sees. The checker's build keeps
   them apart, as folding them in moves its data and costs matches. */
class c_window_manager;
extern c_window_manager g_window_manager;
// View a field at its offset from the start of the window manager.
#define WINDOW_MANAGER_FIELD(type, address) (*(type *)((byte *)&g_window_manager + ((address) - 0x54d598)))
#define g_window_manager_requires_online_play WINDOW_MANAGER_FIELD(bool, 0x54d5a0)
#define g_window_manager_shell_mode WINDOW_MANAGER_FIELD(char, 0x54d5a8)
#define g_window_manager_near_depth WINDOW_MANAGER_FIELD(real, 0x54d5ac)
#define g_window_manager_reference_depth WINDOW_MANAGER_FIELD(real, 0x54d5b0)
#define g_window_manager_far_depth WINDOW_MANAGER_FIELD(real, 0x54d5b4)
#define g_window_manager_time_ms WINDOW_MANAGER_FIELD(dword, 0x54d5b8)
#define g_profile_edit_state WINDOW_MANAGER_FIELD(s_profile_edit, 0x54e5d0)
#define g_campaign_resume_requested WINDOW_MANAGER_FIELD(bool, 0x54e7cc)
#define g_main_menu_campaign_chosen WINDOW_MANAGER_FIELD(bool, 0x54e7cd)
#define g_main_menu_content_error_pending WINDOW_MANAGER_FIELD(bool, 0x54e7f8)
#endif
#define g_input_gamepad_connected (g_input_gamepad_globals + 0x1b4)
#define g_input_gamepad_initialized (g_input_gamepad_globals[0x1b8])

/* g_sound_globals_definition: the sound permutation tables (219110: the sets, chances, entries
   and bit data) and the entries at +0x4c (03d380) */
struct s_permutation_set
{
	byte unknown00[8];
	short first_index;
	short count;
};

struct s_permutation_chance
{
	byte unknown00[2];
	word chance;
	byte unknown04[12];
};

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

/* the current palette source index (0158f0, 03d380) */
extern short g_scenario_loaded_structure;

/* the physical memory map (0x4e6420, physical_memory_stages.cpp): a stack of
   stages, each with the lowest allowed address and the current top of its
   heap. Allocations take memory from the top (0xb3d30 and 0x2ae1d0). */
#include "launch_stack_storage.h"

/* the time source: when g_network_time_is_fixed is set, g_network_time_fixed_value is the current time
   (otherwise GetTickCount is used); read by 058dd0 and 08b110 */
extern byte g_network_time_is_fixed;
extern long g_network_time_fixed_value;

/* the allocator the data arrays of 106 and 116 are built through, the cloth data array (1169f0) and the prop state data array (25d690) */
extern c_data_allocator *g_game_state_allocator;
extern s_record_pool *g_cloths;
extern s_record_pool *g_object_widgets;


extern s_record_pool *g_prop_trackings;

/* the 16 player slots of 0xc70 bytes (058cb0, 1900a5, and the vibration
   setting in input_gamepads): the head holds the flags and the settings, and the
   range from +0x470 is a second base that 1900a5 reads the flags byte of */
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

/* the menu event the controllers send (0x147dbe) */
struct s_controller_event
{
	long type;
	long controller;
	long value;
	short amount;
};

/* One object in retail, 0x3208 bytes from 0x54e8e0: player_slots_initialize clears it whole. */
struct s_player_slots_storage
{
	s_player_slot slots[4];
	s_controller_event events[4];   /* 0x551aa0 */
	bool reconnect[4];              /* 0x551ae0 */
	bool menu_input_blocked;               /* 0x551ae4 */
};
typedef char player_slots_storage_size[sizeof(s_player_slots_storage) == 0x3208 ? 1 : -1];

/* The record keeps the name of its start, by which the port's tools and the checker find it; in the code
   the name still means the slots. A file that defines the record has to #undef the name first. */
extern s_player_slots_storage g_player_slots;
#define g_player_slots (g_player_slots.slots)
#define g_player_slots_pending_events (((s_player_slots_storage *)g_player_slots)->events)
#define g_controller_unplugged_flags (((s_player_slots_storage *)g_player_slots)->reconnect)
#define g_player_slots_menu_input_blocked (((s_player_slots_storage *)g_player_slots)->menu_input_blocked)

/* g_random_seeds: the random seeds (146240). The game, the scripts
   (hs_game_evaluators) and the slot handlers draw from the first, the
   deterministic seed; the second is seeded from the time. */
struct s_random_globals
{
	dword deterministic_seed;
	dword seed;
};

extern s_random_globals *g_random_seeds;

/* g_random_unit_vector_table: 1026 random unit vectors (146240) */
extern vector3f g_random_unit_vector_table[1026];

/* g_machine_portal_open_bits: a 0x40 byte bit set of the match nodes (210db0, 20fe20) */
struct s_machine_portal_mask
{
	byte unknown00[0x40];
};

extern s_machine_portal_mask *g_machine_portal_open_bits;

/* g_device_groups: the device groups (1061c0, hs_game_evaluators), 12 byte
   elements */
struct s_device_group_globals
{
	s_record_pool *groups;
	bool initialized;
};

extern s_device_group_globals g_device_groups;

/* the actor slot handlers' shared values (slot_handler.h): the results the
   evaluate callbacks return (g_actor_behavior_result_none -1, finished; g_actor_behavior_result_continue -2, continue),
   the unset reference some notify callbacks reset slot fields to (a pair of
   shorts, unset while negative), what enables a slot type (g_actor_behavior_decision_stamp,
   g_actor_behavior_state_mask and the bits of g_actor_behavior_allowed_types), and the data array of 0xbc byte
   elements the handlers keep indices into */
struct s_reference
{
	short entry_index;
	short block_or_type;
};

extern short g_actor_behavior_result_none;
extern short g_actor_behavior_result_continue;
extern s_reference g_firing_position_none;
extern long g_actor_behavior_decision_stamp;
extern dword g_actor_behavior_state_mask;
extern dword g_actor_behavior_allowed_types[5];
extern long g_actor_behavior_running_stamp;
/* 0x440070: twelve zero bytes (the empty XNADDR/XNKID the network code compares against) */
extern byte g_network_empty_identifier[12];
extern short g_actor_behavior_result_abort;
extern s_record_pool *g_command_scripts;
extern s_record_pool *g_squads;
extern s_record_pool *g_joint_states;

/* g_ai_shared_state: the ai globals (0x374 bytes in the game state; ai.cpp builds
   them, the script functions of hs_game_evaluators.cpp set the flags) */
struct s_ai_index_pair
{
	long unknown0;
	long unknown4;

	/* both to NONE, as one fill of the pair */
	void clear()
	{
		memset(this, NONE, sizeof(*this));
	}
};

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

/* what the ai tracks of each local player (2 entries of 0x1c bytes in the
   game state; ai.cpp; actor_behavior_vehicle_enter.cpp reads the vehicle
   seat at +8) */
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

/* data arrays ai_allocate_game_state (ai.cpp) builds: the dynamic firing points
   (g_ai_dynamic_firing_points; ai_joint_behaviors.cpp reads a joint index at +4 of each) and
   g_vocalization_records (vocalization_selection.cpp's nodes) */
extern s_record_pool *g_ai_dynamic_firing_points;
extern s_record_pool *g_vocalization_records;

/* g_memory_virtual_allocator: an allocator data arrays are built through (the QoS pool of
   network_session_codecs.cpp, the online tasks of online_tasks.cpp, the havok
   components of havok_components.cpp; the default source of the loop
   allocators, loop_allocator.cpp) */
extern c_data_allocator *g_memory_virtual_allocator;

/* g_havok_scratch_pool: Havok's fixed buffer in the ai's scratch buffers
   (havok_memory_pools.h); the ai pauses it while it borrows them */
class c_havok_fixed_memory;
extern c_havok_fixed_memory *g_havok_scratch_pool;

/* the havok components (havok_components.cpp): a data array of 0x200
   elements of 0xa0 bytes (breakable_surface_state.cpp reads them as its manager
   entries), the count of objects that have one (g_havok_object_count, in the game
   state) and the flag that selects which limit applies to new ones
   (g_havok_components_enabled, set by game_state_module_callbacks.cpp's callbacks) */
extern s_record_pool *g_havok_components;
extern long *g_havok_object_count;
extern bool g_havok_components_enabled;

/* g_game_language: the language the game's text is in, NONE until first asked
   (network_session_host_and_peers.cpp, matchmaking_hopper_list.cpp; string_format_and_virtual_memory.cpp converts
   XGetLanguage's value) */
extern long g_game_language;

/* shared with the network and simulation code (simulation_world_and_updates.cpp,
   online_tasks.cpp, session_local_users.cpp) */
extern byte g_simulation_halt_requested; /* defined in game_state_module_callbacks.cpp */
extern byte g_simulation_halted; /* defined in game_state_module_callbacks.cpp */
typedef void (__stdcall *game_module_proc)(dword);
extern game_module_proc g_game_state_module_callback_table[30]; /* the game module table (game_state_module_callbacks.cpp) */

/* the transport globals (0x4d8b18, src/transport.cpp): whether the transport
   is initialized and started, the link state, and the transition functions
   the network modules register (startup, shutdown, reset, with a context) */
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

/* the game speed (153870 allocates it, 153950 runs it, the script functions
   of hs_game_evaluators set it): g_camera_effects_globals is a time dilation (the first 0x2c
   bytes) and 4 per player camera shake slots, g_rumble_state the 4 matching tables
   (2229d0) and g_screen_fade_color the point the effect looks at; g_screen_fade_uses_scenario_color chooses
   between the point and the view points */
struct s_speed_shake
{
	real scale;
	vector3f vector;
};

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

struct s_speed_bounds
{
	real duration;
	real kick_parameters[3];
	real lower;
	real upper;
};

struct s_speed_values
{
	real value[7];
};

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

struct s_speed_table
{
	s_speed_table_entry entries[4];
	real shake_left_motor;
	real shake_right_motor;
	real shake_scale;
};

extern s_game_speed *g_camera_effects_globals;
extern s_speed_table *g_rumble_state;
extern point3f g_screen_fade_color;
extern byte g_screen_fade_uses_scenario_color;

/* g_player_control_globals: the view globals (185ab0): the flags, then 4 entries */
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

/* a view's facing angles */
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

/* the points of the first (g_color_rgb_white) and second view (g_color_rgb_black) */
extern point3f *g_color_rgb_white;
extern point3f *g_color_rgb_black;

/* the peer list's state (0x4ee4c4, session_lobby.cpp) */
struct s_peer_list_globals
{
	bool active;
	/* the session id and membership value the players' properties were last
	   refreshed for (session_lobby.cpp) */
	bool has_cached_membership;
	byte session_id[8];
	byte unknown0a[2];
	long membership_value;
	/* the presence state last published, its minutes and when it began
	   (session_lobby.cpp) */
	long presence_state;
	short presence_minutes;
	short unknown16;
	dword presence_start_time;
	bool leave_was_chosen;
	bool session_booted; /* set when a session the states drop had been booted (session_states.cpp) */
	byte unknown1e[0x20 - 0x1e];
};

extern s_peer_list_globals g_session_lobby_state;
/* the flag at 0x4ee4e0 is a member of the peer list's state, which is
   cleared as a whole, so its stores may alias other memory */
#define g_session_lobby_leave_was_chosen (g_session_lobby_state.leave_was_chosen)

/* g_color_argb_white: the global colours, white first (defined in tag_function.cpp;
   read by the tag function evaluators and the text drawing state) */
extern color4f const *g_color_argb_white;

/* g_text_draw_state: the text drawing state (text_layout.cpp): font, colours,
   shadow, justification and tab stops (0x64 bytes) */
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
	/* moves the vertices of each character, with its parameter (0x24cedf) */
	bool (__stdcall *vertex_proc)(real *vertices, long parameter);
	long vertex_proc_parameter;
	short tab_stop_count;
	short tab_stops[16];
	short first_line_indent;
	short hanging_indent;
	short unknown62;
};

extern s_draw_string_globals g_text_draw_state;

/* g_level_baked_lighting: the structure bsp globals (defined in scenery.cpp): the count at
   +0x80 and the array at +0x84, whose elements scenery.cpp (the locations)
   and resource_requests.cpp (the geometry blocks) each view their own way */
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

/* g_game_engine_local_state: the local players' engine state (0xc8 bytes, defined in
   game_engine_shared_rules.cpp): per local user a count of ticks, a quarter second
   each (161b60), the local players and their per-player talking-frame counts */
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

/* g_voice_routing: the routes of the voice packets (network_voice.cpp), with the
   voice settings of the players at 0x527108; settings.unknownc8 and
   settings.unknown108 are per player the masks of the players muted and
   heard (read by game_engine_scoreboard.cpp) */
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

#endif
