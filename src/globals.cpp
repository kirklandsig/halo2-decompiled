#include "transport_and_player_cache.h"
#include "base_definitions.h"
#include "globals.h"
#include "input_record.h"

/* Read-only paths used by the network and map loaders. */
extern wchar_t const g_450ab0[] = L"network_configuration.dat";
extern char const g_4533b0[] = "scenarios\\solo\\00a_introduction\\00a_introduction";
extern char const g_453404[] = "scenarios\\shared\\shared\\single_player_shared";
extern char const g_453434[] = "scenarios\\shared\\shared\\shared";

/* Floating-point constants copied into writable globals at startup. */
extern real const g_43f17c = 6.28318548f;
extern real const g_4408a4 = 0.075f;
extern real const g_4409d4 = -3.402823466e+38f;
extern real const g_44aed4 = 3.402823466e+38f;
extern real const g_45dbb4 = 0.00392156886f;
extern real const g_45dc10 = 4.0f;
extern real const g_45dc54 = 0.0174532924f;
extern real const g_45dc98 = 40.0f;
extern real const g_45dca8 = 0.166666672f;
extern real const g_45dcd4 = 0.52359879f;
extern real const g_45dcdc = 0.261799395f;
extern real const g_45dddc = 3.14159274f;
extern real const g_45df64 = 0.0078125f;
extern real const g_45df78 = 0.0625f;
extern real const g_45e098 = 1.91986215f;
extern real const g_45e628 = 1.22173047f;
extern real const g_45e634 = 8.96470642f;
extern real const g_45e638 = 0.0349065848f;
extern real const g_45e64c = 0.052359879f;
extern real const g_45e650 = 0.959931076f;

s_game_time_globals *g_510c54;
s_record_pool *g_4e0300;
s_game_options_view *g_4e6948;
s_hud_globals_definition *g_510c94;
s_tag_instance *g_4e3b44;
color4f const g_4409e0 = { 1.0f, 1.0f, 1.0f, 1.0f };
color4f const g_4409f0 = { 1.0f, 0.5f, 0.5f, 0.5f };
color4f const g_440a00 = { 1.0f, 0.0f, 0.0f, 0.0f };
color4f const g_440a10 = { 1.0f, 1.0f, 0.0f, 0.0f };
color4f const g_440a20 = { 1.0f, 0.0f, 1.0f, 0.0f };
color4f const g_440a30 = { 1.0f, 0.0f, 0.0f, 1.0f };
color4f const g_440a50 = { 1.0f, 1.0f, 1.0f, 0.0f };
color4f const g_440a70 = { 1.0f, 1.0f, 0.41f, 0.7f };
color4f const g_440a90 = { 1.0f, 1.0f, 0.5f, 0.0f };
real const g_440af4[6] = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f };
transform4x3f const g_440b2c = { 1.0f, { { { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } } }, { 0.0f, 0.0f, 0.0f } };
transform4x3f const g_440b60 = { 1.0f, { { { -1.0f, 0.0f, 0.0f }, { 0.0f, -1.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } } }, { 0.0f, 0.0f, 0.0f } };
point3f *g_468788 = (point3f *)g_440af4;
s_tag_header_globals *g_4e034c;
vector3f *g_4687a4 = (vector3f *)g_440af4;
long g_5044b4;
long g_5044b8;
long g_5044bc;
s_animation_output *g_5044c0;
struct s_biped_type_definition_view;
struct s_vehicle_type_definition_view;
struct s_weapon_type_definition_view;
struct s_equipment_type_definition_view;
struct s_garbage_type_definition_view;
struct s_object_type_definition_view;
struct s_scenery_type_definition;
struct s_machine_type_definition;
struct s_control_type_definition_view;
struct s_light_fixture_type_definition_view;
struct s_crate_type_definition_view;
struct s_sound_emitter_type_definition;
extern s_biped_type_definition_view g_467a78;
extern s_vehicle_type_definition_view g_467b40;
extern s_weapon_type_definition_view g_467cd0;
extern s_equipment_type_definition_view g_467d98;
extern s_garbage_type_definition_view g_467e60;
extern s_object_type_definition_view g_467f28;
extern s_scenery_type_definition g_467ff0;
extern s_machine_type_definition g_468310;
extern s_control_type_definition_view g_4683d8;
extern s_light_fixture_type_definition_view g_4684a0;
extern s_crate_type_definition_view g_468180;
extern s_sound_emitter_type_definition g_4680b8;
struct s_creature_type_definition_view;
extern s_creature_type_definition_view g_468568;
/* the object types' definitions; retail's table has 13 entries (g_468664
   follows it); entry 10 (0x4680b8) is g_sound_emitter_type_definition
   (src/sound_emitter.cpp), and entry 12 is the creature definition
   (src/creature_object_type.cpp) */
s_object_type_definition *g_468630[13] =
{
	(s_object_type_definition *)&g_467a78,
	(s_object_type_definition *)&g_467b40,
	(s_object_type_definition *)&g_467cd0,
	(s_object_type_definition *)&g_467d98,
	(s_object_type_definition *)&g_467e60,
	(s_object_type_definition *)&g_467f28,
	(s_object_type_definition *)&g_467ff0,
	(s_object_type_definition *)&g_468310,
	(s_object_type_definition *)&g_4683d8,
	(s_object_type_definition *)&g_4684a0,
	(s_object_type_definition *)&g_4680b8,
	(s_object_type_definition *)&g_468180,
	(s_object_type_definition *)&g_468568
};
vector3f *g_4687a8 = (vector3f *)&g_440b2c.forward;
vector3f *g_4687ac = (vector3f *)&g_440b2c.left;
vector3f *g_4687b0 = (vector3f *)&g_440b2c.up;
extern const void *g_479864;
c_data_allocator *g_46875c = (c_data_allocator *)&g_479864;
s_record_pool *g_4cf78c;
s_record_pool *g_4e8c24;
s_mp_globals *g_4e9ae8;
/* the engines, by engine index: start-up (0x378500) copies them from the engines' pointers */
class c_game_engine;
extern c_game_engine *g_470a5c, *g_475af0, *g_475af4, *g_475af8, *g_46dd58, *g_475afc;
c_engine_peer *g_55e4d0[11];

struct c_engine_table_initializer
{
	c_engine_table_initializer()
	{
		g_55e4d0[1] = (c_engine_peer *)g_470a5c;
		g_55e4d0[2] = (c_engine_peer *)g_475af0;
		g_55e4d0[3] = (c_engine_peer *)g_475af4;
		g_55e4d0[4] = (c_engine_peer *)g_475af8;
		g_55e4d0[7] = (c_engine_peer *)g_46dd58;
		g_55e4d0[8] = (c_engine_peer *)g_475afc;
		g_55e4d0[9] = (c_engine_peer *)g_470a5c;
		g_55e4d0[10] = NULL;
	}
};
static c_engine_table_initializer initialize_engine_table;
s_index_table *g_4e8c20;
s_network_heap_globals g_network_heap;
real g_45dbd8;
s_record_pool *g_4f55f0;
s_record_pool *g_502420;
s_palette_source_globals *g_4e0350;
s_match_globals *g_4e0348;
s_range g_485ad4;
s_camera_observer_state_view g_4e9bd4[4];
/* the game results object as one global; the names of its pieces are macros (include/game_results_object.h); g_511000 is
   its `input` field in the game build and its own symbol in the check build */
s_game_results g_game_results;
#if !GAME_BUILD // a field of the game's results in the whole game (game_results_object.h)
s_input_device_globals g_511000;
#endif
s_sound_globals *g_51ebd4;
short g_4686c4 = NONE;
s_physical_memory_globals g_global_f9ae07;
byte g_510548;
long g_51054c;
byte g_4cf770;
s_simulation_world *g_4cf77c;
s_havok_body_observer_list *g_4cf780;
s_sequence_globals g_4701ec = {0, 0, 0, 0, NONE};
byte *g_4e8c34;
long *g_510c70;
s_record_pool *g_4ed28c;
s_record_pool *g_4ea950;
s_record_pool *g_4ee4e4;
s_record_pool *g_4ee4e8;
s_bink_globals g_4e9188;
s_decal_vertex_cache_view *g_509448;
s_firing_position_owner_table *g_557c6c;
c_data_allocator *g_510c2c;
s_record_pool *g_4e0338;
s_record_pool *g_4e0320;


s_record_pool *g_502414;
#undef g_54e8e0
s_player_slots_storage g_54e8e0;
s_random_globals *g_4e7408;
s_device_group_globals g_4e0328;
short g_46fbe4 = -1;
short g_46fbe8 = -2;
short g_46fbec = -3;
long g_46f34c = NONE;
s_reference g_470fa0 = {NONE, NONE};
long g_46f348 = NONE;
dword g_4ee4ec;
dword g_557c40[5];
s_ai_globals *g_4f55d0;
s_record_pool *g_502408;
s_record_pool *g_51e9d8;
c_havok_fixed_memory *g_47989c;
s_record_pool *g_51e9b8;
long *g_51e9a0;
bool g_47f058;
long g_47ff38 = NONE;

s_record_pool *g_502418;
s_record_pool *g_50241c;

#if GAME_BUILD // the checker's build has this constant in src/stubs/lane_a.cpp, which the whole game leaves out
extern long const g_444ae0 = 0;
#endif
