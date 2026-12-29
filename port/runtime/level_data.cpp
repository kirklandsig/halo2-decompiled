/* port/runtime/level_data.cpp: looks through a level's data as it comes from the
   file, before the game uses it.

   The console takes every number in a level as it stands. A level that somebody
   made can have more of something than the game's tables have room for, and a
   damaged one can have any number. Often it is in something that the level never
   uses, and then the console plays the level. So each thing is mended by itself,
   in memory: what is too many is left out, a link that leads nowhere is cut, and
   a list that lies outside the level's memory counts as empty. The comments here
   call this fitting a thing. The log says so once, and the level starts.

   A level goes back to the menu only where the console could not play it either.
   The functions that answer false say why. The player is told.

   A level's data is a list of tags. A tag is a piece of game data such as a weapon or
   a sound, and its group is the kind of data (cache_tag_instances.h). Start at
   port_level_data_fits near the end, then read level_tag_fit, which picks the work for
   each group.

   include/maps/level_limits.h declares the functions at the end. While a level loads,
   src/maps/map_tags_and_load_progress.cpp calls port_level_blocks_fit before it reads
   the level and port_level_data_fits after that. level_parts.cpp does the same
   for the parts that a level is read in. include/saves/game_state_read_back.h calls
   port_level_tell_why for a checkpoint that is lost.
   The file is built as a game file is, so it uses the game's own records. */

#include "level_memory.h"
#include "actor_datum.h"
#include "animation_graph_lookups.h"
#include "character_tag_accessors.h"
#include "first_person_storage.h"
#include "globals.h"
#include "light_beams.h"
#include "model_tag.h"
#include "object_drawing_state.h"
#include "render_lights_shadows_sky.h"
#include "render_model_tag.h"
#include "structure_geometry.h"
#include "tag_groups.h"
#include "vehicle_ground_forces.h"
#include "vehicle_tag_definition.h"
#include "weapon_definition.h"
#include "host_player.h"
#include <string.h>

enum
{
	k_beam_sprite_limit = 256,		/* sprite_strip_draw in src/rendering/render_device.cpp */
	k_sky_node_limit = 32,			/* k_sky_cache_node_limit in src/rendering/render_lights_shadows_sky.cpp */
	k_node_limit = k_animation_node_limit,	/* bones, and the blends of bones behind them */
	k_character_kind_count = k_character_default_team_count,	/* the game has one default team for each kind */
	k_no_limit = 0x7fffffff
};

/* the groups that include/maps/tag_groups.h does not name */
enum
{
	_level_tag_model = 'hlmt',
	_level_tag_render_model = 'mode',
	_level_tag_animation_graph = 'jmad',
	_level_tag_sky = 'sky ',
	_level_tag_globals = 'matg'
};

static char const k_bones_note[] = "this level has a model with more than 255 bones: the rest of them are left out";
static char const k_first_person_note[] = "this level has a weapon or arms with more than 64 bones in first person: the "
	"rest of them are left out";
static char const k_parts_note[] = "this level has a model with more than 16 parts: the rest of them are left out";

/* The numbers of the bones that a bone of a skeleton is tied to. NONE for no parent, no child or no neighbor. */
struct s_bone_links
{
	short *parent;
	short *first_child;
	short *next_sibling;
};

static inline s_bone_links bone_links_get(s_render_model_node *bone)
{
	s_bone_links links = { &bone->parent_node_index, &bone->first_child_node_index, &bone->next_sibling_node_index };
	return links;
}

static inline s_bone_links bone_links_get(s_graph_node *bone)
{
	s_bone_links links = { &bone->parent_index, &bone->first_child_index, &bone->next_sibling_index };
	return links;
}

/* Cuts the links to a child or a neighbor that is not there or that another bone led to before. The game follows these
   links from the first bone (render_model_build_node_matrices, animation_graph_build_node_matrices) and has room for each
   bone once. Bones that it does not reach get a walk of their own. Returns true if a link was cut. */
template <typename t_bone>
static bool skeleton_cut_links_down(t_bone *bones, long count)
{
	bool met[k_node_limit] = {};
	short waiting[k_node_limit];
	bool is_cut = false;

	for (long first = 0; first < count; first++)
	{
		long waiting_count = 0;

		if (met[first])
			continue;
		met[first] = true;
		waiting[waiting_count++] = (short)first;
		for (long i = 0; i < waiting_count; i++)
		{
			s_bone_links links = bone_links_get(&bones[waiting[i]]);
			short *next[2] = { links.next_sibling, links.first_child };

			for (long j = 0; j < (long)NUMBEROF(next); j++)
			{
				short bone = *next[j];

				if (bone == NONE)
					continue;
				if (bone < 0 || bone >= count || met[bone])
				{
					*next[j] = NONE;
					is_cut = true;
					continue;
				}
				met[bone] = true;
				waiting[waiting_count++] = bone;
			}
		}
	}
	return is_cut;
}

/* Repair the paths up the skeleton and return true if any parent changed.
   The first bone has no parent. It becomes the parent of each bone with a missing parent and of one bone
   in each cycle among the remaining bones. The game follows these links as it mixes animations. */
template <typename t_bone>
static bool skeleton_mend_parents(t_bone *bones, long count)
{
	bool is_changed = false;

	for (long i = 0; i < count; i++)
	{
		short *parent = bone_links_get(&bones[i]).parent;
		short wanted = *parent;

		if (!i)
			wanted = NONE;
		else if (wanted < 0 || wanted >= count)
			wanted = 0;
		is_changed |= wanted != *parent;
		*parent = wanted;
	}
	for (long i = 1; i < count; i++)
	{
		long steps = 0;

		/* A parent with a lower number has been looked at. */
		for (long above = *bone_links_get(&bones[i]).parent; above >= i && steps <= count; steps++)
			above = *bone_links_get(&bones[above]).parent;
		if (steps > count)
		{
			*bone_links_get(&bones[i]).parent = 0;
			is_changed = true;
		}
	}
	return is_changed;
}

/* Links each bone to its children and neighbors anew, by the parents. Each parent has to be there, as skeleton_mend_parents
   leaves it. */
template <typename t_bone>
static void skeleton_link_by_parents(t_bone *bones, long count)
{
	for (long i = 0; i < count; i++)
	{
		s_bone_links links = bone_links_get(&bones[i]);

		*links.first_child = *links.next_sibling = NONE;
	}
	for (long i = count - 1; i > 0; i--)
	{
		s_bone_links links = bone_links_get(&bones[i]);
		short *first_child = bone_links_get(&bones[*links.parent]).first_child;

		*links.next_sibling = *first_child;
		*first_child = (short)i;
	}
}

/* Fits a skeleton to one of the game's tables and mends the links between its bones. A bone that is left out can have led
   to neighbors that stay, so a shortened skeleton gets new links. */
template <typename t_bone>
static void skeleton_fit(s_level_memory const *memory, t_bone *bones, long *count, long limit, char const *note)
{
	bool is_shorter = *count > limit;

	memory->list_fit(bones, count, limit, note);

	bool is_cut = !is_shorter && skeleton_cut_links_down(bones, *count);
	bool is_parent_changed = skeleton_mend_parents(bones, *count);

	if (is_shorter)
		skeleton_link_by_parents(bones, *count);
	else if (is_cut || is_parent_changed)
		port_game_note("this level has a model whose bones lead nowhere or back to one another: those links are cut");
}

/* Fits the blends of a model that is drawn. A blend is a mixture of up to four bones by weight. Each level of detail has a
   list of them. A model with k_render_model_has_region_nodes_flag is put together in a table of 255, where the blends
   follow the bones. The others get as much memory as they ask for. */
static void render_model_fit_blends(s_level_memory const *memory, s_render_model_tag_view *model)
{
	static s_model_blend_list no_blends;
	long limit = model->flags & k_render_model_has_region_nodes_flag ? k_node_limit - model->node_count : k_no_limit;

	for (long detail_level = 0; detail_level < k_render_model_level_count; detail_level++)
	{
		s_model_blend_list *list = &model->blend_groups[model->level_blend_groups[detail_level]];

		if (!memory->has(list, 1, sizeof(*list)))
		{
			model->blend_groups = &no_blends;
			memset(model->level_blend_groups, 0, sizeof(model->level_blend_groups));
			break;
		}
		memory->list_fit(list->blends, &list->blend_count, limit,
			"this level has a model with more than 255 bones and blends of bones: the rest of the blends are left out");
	}
}

/* Returns true if each look of a part names pieces that the model has, one for each level of detail. In the code a
   part of a model is a region, a look is a permutation and a piece is a section. */
static bool render_model_has_pieces(s_render_model_tag_view const *model, s_render_model_region_sections const *part)
{
	for (long i = 0; i < part->permutation_count; i++)
	{
		for (long detail_level = 0; detail_level < k_render_model_level_count; detail_level++)
		{
			short piece = part->permutations[i].section_indices[detail_level];

			if (piece < 0 || piece >= model->section_count)
				return false;
		}
	}
	return true;
}

/* Fits the parts of a model that is drawn. A part whose looks are not there, or name a piece that is not there, has none
   and is not drawn. */
static void render_model_fit_parts(s_level_memory const *memory, s_render_model_tag_view *model)
{
	memory->list_fit(model->regions, &model->region_count, k_model_region_limit, k_parts_note);
	memory->list_keep_inside(model->sections, &model->section_count);
	for (long i = 0; i < model->region_count; i++)
	{
		s_render_model_region_sections *part = &model->regions[i];

		memory->list_keep_inside(part->permutations, &part->permutation_count);
		if (!render_model_has_pieces(model, part))
		{
			port_game_note(k_not_there_note);
			part->permutation_count = 0;
		}
	}
}

/* Fits the parts, bones and blends of a model that is drawn. */
static void render_model_fit(s_level_memory const *memory, s_render_model_tag_view *model)
{
	render_model_fit_parts(memory, model);
	skeleton_fit(memory, model->nodes, &model->node_count, k_node_limit, k_bones_note);
	render_model_fit_blends(memory, model);
}

/* Fits the parts and bones of an object's model. If the model has more bones than the table holds, it also loses its
   physics. Its bodies can hang on the bones left out. If more is drawn than the object has room for,
   object_new_from_placement makes the room. */
static void model_fit(s_level_memory const *memory, s_model_tag_view *model)
{
	if (model->render_model_index != NONE && !memory->find(model->render_model_index, _level_tag_render_model))
	{
		port_game_note(k_not_there_note);
		model->render_model_index = NONE;
	}
	if (model->node_count > k_node_limit)
		model->physics_model_index = NONE;
	memory->list_fit(model->region_mappings, &model->region_count, k_model_region_limit, k_parts_note);
	for (long i = 0; i < model->region_count; i++)
		memory->list_keep_inside(model->region_mappings[i].permutations, &model->region_mappings[i].permutation_count);
	memory->list_fit(model->nodes, &model->node_count, k_node_limit, k_bones_note);
	for (long i = 0; i < model->node_count; i++)
	{
		short *parent = &model->nodes[i].parent_node_index;

		if (*parent < 0 || *parent >= model->node_count)
			*parent = NONE;
	}
}

/* Fits the bones of the model that stands for the sky. The game keeps their places in a table of 32. */
static void sky_fit(s_level_memory const *memory, s_sky_model_view const *sky)
{
	s_render_model_tag_view *model = memory->data_find<s_render_model_tag_view>(sky->render_model_index, _level_tag_render_model);

	if (model && model->node_count > k_sky_node_limit)
		skeleton_fit(memory, model->nodes, &model->node_count, k_sky_node_limit,
			"this level has a sky with more than 32 bones: the rest of them are left out");
}

/* Fits the markers of a model. A marker that names a bone behind the last one is tied to the first bone instead. In
   first person the game puts the hands on the weapon by markers (first_person_arms_attach_to_weapon). */
static void render_model_fit_markers(s_level_memory const *memory, s_render_model_tag_view *model)
{
	memory->list_keep_inside(model->marker_groups, &model->marker_group_count);
	for (long i = 0; i < model->marker_group_count; i++)
	{
		s_render_model_marker_group *group = &model->marker_groups[i];

		memory->list_keep_inside(group->markers, &group->marker_count);
		for (long j = 0; j < group->marker_count; j++)
		{
			if (group->markers[j].node_index >= model->node_count)
				group->markers[j].node_index = 0;
		}
	}
}

/* Fits the bones of a weapon or of arms as they are drawn in first person. The game has places for 64. */
static void first_person_model_fit(s_level_memory const *memory, long model_index)
{
	s_render_model_tag_view *model = memory->data_find<s_render_model_tag_view>(model_index, _level_tag_render_model);

	if (!model)
		return;
	if (model->node_count > MAXIMUM_FIRST_PERSON_NODES)
		skeleton_fit(memory, model->nodes, &model->node_count, MAXIMUM_FIRST_PERSON_NODES, k_first_person_note);
	render_model_fit_markers(memory, model);
}

/* Fits what the player who holds a weapon sees of it: for each kind of character a model and its animations, which move the
   arms too. */
static void weapon_fit(s_level_memory const *memory, s_weapon_definition *weapon)
{
	memory->list_keep_inside(weapon->player_animations, &weapon->player_animation_count);
	for (long i = 0; i < weapon->player_animation_count; i++)
	{
		s_weapon_player_animation const *seen = &weapon->player_animations[i];
		s_graph_tag *graph = memory->data_find<s_graph_tag>(seen->animation_graph_index, _level_tag_animation_graph);

		first_person_model_fit(memory, seen->render_model_index);
		if (graph && graph->node_count > MAXIMUM_FIRST_PERSON_NODES)
			skeleton_fit(memory, graph->nodes, &graph->node_count, MAXIMUM_FIRST_PERSON_NODES, k_first_person_note);
	}
}

/* The arms that a kind of character has in first person, an entry of s_tag_header_globals::player_representations. It is a
   view of s_first_person_representation in src/cameras/first_person_users.cpp. */
struct s_character_arms
{
	byte unknown00[4];
	long model_index;
	byte unknown08[0xbc - 8];
};
CHECK_SIZE(s_character_arms, 0xbc);

/* Fits the arms of each kind of character, which the game's common settings name. */
static void arms_fit(s_level_memory const *memory, s_tag_header_globals *globals)
{
	s_character_arms const *arms = (s_character_arms const *)globals->player_representations;

	memory->list_keep_inside(arms, &globals->player_representation_count);
	for (long i = 0; i < globals->player_representation_count; i++)
		first_person_model_fit(memory, arms[i].model_index);
}

/* Fits the points on which a vehicle hovers and its wheels and other ground contacts. */
static void vehicle_fit(s_level_memory const *memory, s_vehicle_physics_definition *physics)
{
	memory->list_fit(physics->hover_points, &physics->hover_point_count, k_vehicle_hover_point_capacity,
		"this level has a vehicle that hovers on more than 16 points: the rest of them are left out");
	memory->list_fit(physics->friction_points, &physics->contact_count, k_vehicle_contact_capacity,
		"this level has a vehicle with more than 16 wheels: the rest of them have no hold on the ground");
}

/* Fits the strips of sprites that a beam of light is made of. A strip with a place for each sprite keeps the first
   places. */
static void beam_fit(s_level_memory const *memory, s_light_beam_definition_view *beam)
{
	s_light_beam_group *strips = (s_light_beam_group *)beam->groups.address;

	memory->list_keep_inside(strips, &beam->groups.count);
	for (long i = 0; i < beam->groups.count; i++)
	{
		bool has_places = strips[i].positions.count == strips[i].point_count;

		level_shorten(&strips[i].point_count, k_beam_sprite_limit,
			"this level has a beam of light with more than 256 sprites: it is drawn with 256");
		if (has_places)
			strips[i].positions.count = strips[i].point_count;
	}
}

/* Changes a character's kind to the first one if the game does not have its kind. The kind picks the behavior from the
   game's tables. Empty settings take the place of those that lie outside the memory. A character without settings of its
   own takes those of its parent, so nothing is changed. */
static void character_fit(s_level_memory const *memory, s_character_definition *character)
{
	static s_actor_creation_definition plain;
	s_actor_creation_definition *settings = (s_actor_creation_definition *)character->general_settings.address;

	if (character->general_settings.count <= 0)
		return;
	settings = memory->record_or_empty(settings, &plain);
	character->general_settings.address = (byte *)settings;
	if (settings->type < 0 || settings->type >= k_character_kind_count)
	{
		port_game_note("this level has a character of a kind that the game does not have: it behaves like one of the first kind");
		settings->type = 0;
	}
}

/* Fits the data of one tag. Groups that are not named here are not looked at. Returns false only for a vehicle that lies
   outside the memory: the console reads every vehicle as a level starts (map_construct_physics_shapes).
   An empty record takes the place of a model, a drawn model, an animation graph or a beam that lies outside.
   What else lies outside stays as it is. */
static bool level_tag_fit(s_level_memory const *memory, s_cache_tag_instance *tag)
{
	static s_model_tag_view no_model;
	static s_render_model_tag_view nothing_drawn;
	static s_graph_tag no_animations;
	static s_light_beam_definition_view no_beam;

	switch (tag->group_tag)
	{
	case _level_tag_model:
		no_model.render_model_index = no_model.collision_model_index = no_model.animation_graph_index = NONE;
		no_model.physics_model_index = no_model.dialogue_tag_index = NONE;
		model_fit(memory, memory->tag_data_or_empty(tag, &no_model));
		break;
	case _level_tag_render_model:
		render_model_fit(memory, memory->tag_data_or_empty(tag, &nothing_drawn));
		break;
	case _level_tag_animation_graph:
	{
		s_graph_tag *graph = memory->tag_data_or_empty(tag, &no_animations);

		skeleton_fit(memory, graph->nodes, &graph->node_count, k_node_limit, k_bones_note);
		break;
	}
	case _level_tag_sky:
		if (memory->has(tag->address, 1, sizeof(s_sky_model_view)))
			sky_fit(memory, (s_sky_model_view const *)tag->address);
		break;
	case _level_tag_globals:
		if (memory->has(tag->address, 1, sizeof(s_tag_header_globals)))
			arms_fit(memory, (s_tag_header_globals *)tag->address);
		break;
	case _tag_code_weapon:
		if (memory->has(tag->address, 1, sizeof(s_weapon_definition)))
			weapon_fit(memory, (s_weapon_definition *)tag->address);
		break;
	case _tag_code_sprite_beam:
		beam_fit(memory, memory->tag_data_or_empty(tag, &no_beam));
		break;
	case _tag_code_character:
		if (memory->has(tag->address, 1, sizeof(s_character_definition)))
			character_fit(memory, (s_character_definition *)tag->address);
		break;
	case _tag_code_vehicle:
		if (!memory->has(tag->address, 1, sizeof(s_vehicle_tag_definition)))
			return false;
		vehicle_fit(memory, &((s_vehicle_tag_definition *)tag->address)->physics);
		break;
	}
	return true;
}

/* Returns true if the file has no scenario or if both the scenario and the game's common settings lie in memory.
   The game starts reading those two records only when the file names a scenario. */
static bool level_beginning_is_there(s_level_memory const *memory, s_cache_tags_header const *tags)
{
	dword scenario = (dword)(tags->scenario_index & k_tag_index_mask);
	dword globals = (dword)(tags->globals_index & k_tag_index_mask);
	dword count = (dword)tags->instance_count;

	return tags->scenario_index == NONE || (scenario < count && globals < count &&
		memory->has(tags->instances[scenario].address, 1, sizeof(s_loaded_scenario)) &&
		memory->has(tags->instances[globals].address, 1, sizeof(s_tag_header_globals)));
}

/* Tells the player why the game goes back to the menu. Writes to standard error and shows a message when enabled.
   Always returns false, so that a check can end with it. */
bool __fastcall port_level_tell_why(char const *why)
{
	port_host_player_say("port runtime: the game goes back to the menu: ", why);
	return false;
}

/* Returns true if the two blocks of a level's data fit side by side into the memory that the level asks for. The start of
   the level's file gives the sizes. The console reads the blocks anyway: over what lies behind the memory, over each other,
   or so little that the list of the tags is missing. */
bool __fastcall port_level_blocks_fit(s_cache_header const *header)
{
	dword size = (dword)header->tag_memory_size;
	dword first = header->tag_data_size;

	return (header->tag_memory_size > 0 && first >= sizeof(s_cache_tags_header) && first <= size &&
		second_block_size(header) <= size - first) || port_level_tell_why(k_damaged_words);
}

/* Returns true if the game can use the loaded data. Fits the data to the game's tables.
   The list of tags has to be in memory. The console goes through the whole list as soon as a level loads
   (texture_cache_load_shared_data). It skips empty entries but can crash if an entry names an unknown group.
   That is not checked here.
   If the file names a scenario, the game needs both the scenario and the common settings in memory to start it.
   A file without a scenario can load without either record. */
bool __fastcall port_level_data_fits(s_cache_tags_header const *tags, void const *memory, dword size)
{
	s_level_memory const level_memory = { (dword)memory, size, tags->instances, tags->instance_count };

	if (!level_memory.has(tags->instances, tags->instance_count, sizeof(*tags->instances)) ||
		!level_beginning_is_there(&level_memory, tags))
		return port_level_tell_why(k_damaged_words);
	for (long i = 0; i < tags->instance_count; i++)
	{
		if (tags->instances[i].datum_index != NONE && !level_tag_fit(&level_memory, &tags->instances[i]))
			return port_level_tell_why(k_damaged_words);
	}
	return true;
}
