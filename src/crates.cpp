// @flags /O2 /Gr
/* The crate object type: loose objects that the physics moves. Holds the callbacks that create and update a
   crate, and the record of the type. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "crates.h"
#include "object_model_transforms.h"
#include "havok_phantom_forces.h"
#include "machine_object_type.h"
#include "object_base_type.h"
#include "physics_model_body_assembly.h"

enum
{
	_tag_code_crate = 'bloc',
	k_scenario_crates_block_offset = 0x328,
	k_scenario_crates_palette_offset = 0x330,
	k_scenario_crate_placement_size = 0x4c
};

#define k_crate_definition_skip_damage_collision_flag 1
#define k_crate_skip_damage_collision_flag 2

struct s_crate_object_view
{
	byte unknown000[0xb4];
	long havok_component_index;
	byte unknown0b8[4];
	long last_active_time;
	struct
	{
		word : 8;
		word is_at_rest : 1;
		word : 3;
		word has_phantom_forces : 1;
		word : 3;
	} state;
	byte unknown0c2[0x12c - 0xc2];
	dword crate_flags;
};

struct s_crate_header_view
{
	byte unknown00[8];
	s_crate_object_view *object;
};

struct s_crate_placement_view
{
	long definition_index;
};

struct s_crate_definition_view
{
	byte unknown00[0x38];
	long model_index;
	byte unknown3c[0xbc - 0x3c];
	dword creation_flags;
};

struct s_crate_model_view
{
	byte unknown00[0x24];
	long physics_model_index;
};

struct s_crate_model_info_view
{
	byte unknown00[0x48];
	s_shape_block_table *physics_model;
	byte unknown4c[8];
};

/* s_crate_model_info_view exposes the physics model in the result of object_model_bind_transforms. */
struct s_physics_node_matrices;

#define CRATE_GET(index) (((s_crate_header_view *)g_object_headers->data)[(index) & 0xffff].object)
#define CRATE_TAG_GET(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

// Marks the crate to skip damage collision queries if the definition asks for it or its physics
// model has no rigid bodies with levels outside 1 and 2. Creation succeeds only if
// object_model_bind_transforms succeeds and the bound physics model has at least one rigid body.
// @retail 0x11bbf0
bool __stdcall crate_create(long object_index, s_crate_placement_view const *placement, long unused)
{
	s_crate_object_view *crate = CRATE_GET(object_index);
	dword *crate_flags_ptr = &crate->crate_flags;
	bool result = false;
	*crate_flags_ptr = 0;
	if (placement->definition_index != NONE)
	{
		s_crate_definition_view const *definition =
			CRATE_TAG_GET(s_crate_definition_view, placement->definition_index);
		if (definition->creation_flags & k_crate_definition_skip_damage_collision_flag)
			crate->crate_flags |= k_crate_skip_damage_collision_flag;
		if (definition->model_index != NONE)
		{
			s_crate_model_view const *model = CRATE_TAG_GET(s_crate_model_view, definition->model_index);
			if (model->physics_model_index != NONE)
			{
				s_shape_block_table const *physics_model =
					CRATE_TAG_GET(s_shape_block_table, model->physics_model_index);
				bool has_other_body_level = false;
				for (long i = 0; i < physics_model->body_count; i++)
				{
					short body_level = physics_model->rigid_bodies[i].level;
					if (body_level != 1 && body_level != 2)
						has_other_body_level = true;
				}
				if (!has_other_body_level)
					crate->crate_flags |= k_crate_skip_damage_collision_flag;
			}
		}
	}
	s_crate_model_info_view info;
	if (object_model_bind_transforms((s_physics_node_matrices *)&info, object_index) && info.physics_model->body_count > 0)
		result = true;
	return result;
}

// Applies the forces of phantoms to a crate and notes the time while it is not at rest. True if it did
// either.
// @retail 0x11bce0
bool __stdcall crate_update(long object_index)
{
	s_crate_object_view *crate = CRATE_GET(object_index);
	bool result = false;
	if (TEST_FIELD_BIT(crate->state.has_phantom_forces) && crate->havok_component_index != NONE)
	{
		havok_component_apply_phantom_forces(havok_component_get(crate->havok_component_index), 1.0f);
		result = true;
	}
	if (!crate->state.is_at_rest)
	{
		crate->last_active_time = g_game_time_globals->game_time;
		result = true;
	}
	return result;
}

/* The crate type record lists the base object before the crate. Crates share the function query
   callback at +0x4c with machines. */
struct s_crate_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *unknown10[7];
	bool (__stdcall *create)(long, s_crate_placement_view const *, long);
	void *unknown30[4];
	bool (__stdcall *update)(long);
	void *unknown44;
	void *unknown48;
	bool (__stdcall *handler4c)(long, long, long, long);
	void *unknown50[13];
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

s_crate_type_definition_view g_object_type_crate =
{
	"crate", _tag_code_crate, sizeof(s_crate_object_view),
	k_scenario_crates_block_offset, k_scenario_crates_palette_offset, k_scenario_crate_placement_size,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	crate_create,
	{ NULL, NULL, NULL, NULL },
	crate_update,
	NULL,
	NULL,
	machine_query_function_value,
	{ NULL },
	{ &g_object_type_base, &g_object_type_crate }
};
