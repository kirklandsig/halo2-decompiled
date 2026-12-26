// @flags /O2 /Gr
// Crates are loose objects that move under physics.

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "object_placement_data.h"
#include "havok_components.h"
#include "crates.h"
#include "object_model_transforms.h"
#include "model_tag.h"
#include "havok_phantom_forces.h"
#include "machine_object_type.h"
#include "object_base_type.h"
#include "physics_model_body_assembly.h"

enum
{
	_tag_code_crate = 'bloc',
	k_scenario_crates_block_offset = 0x328,
	k_scenario_crates_palette_offset = 0x330,
	k_crate_tint_color_count = 4,
	k_crate_low_body_level = 1,
	k_crate_first_mid_body_level = 2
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

// The scenario placement ends after the four tint colors. Creation receives the expanded placement.
struct s_scenario_crate_view
{
	byte unknown00[0x38];
	long tint_mask;
	dword tint_colors[k_crate_tint_color_count];
};
CHECK_SIZE(s_scenario_crate_view, 0x4c);

struct s_crate_definition_view
{
	byte unknown00[0x38];
	long model_index;
	byte unknown3c[0xbc - 0x3c];
	dword creation_flags;
};

// The bound transforms include the physics model used to build the bodies.
struct s_crate_model_info_view
{
	byte unknown00[0x48];
	s_shape_block_table *physics_model;
	byte unknown4c[8];
};

#define CRATE_TAG_GET(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

// A crate needs a bound physics model with at least one body. Either the tag or the body levels
// can exclude the crate from damage collision queries.
// @retail 0x11bbf0
bool __stdcall crate_create(long object_index, s_object_placement_data const *placement, long failed)
{
	s_crate_object_view *crate = (s_crate_object_view *)OBJECT_DATUM_AT(object_index);
	// Keep the first store through a separate pointer for the original compiler.
	dword *crate_flags_ptr = &crate->crate_flags;
	bool result = false;
	*crate_flags_ptr = 0;
	if (placement->tag_index != NONE)
	{
		s_crate_definition_view const *definition =
			CRATE_TAG_GET(s_crate_definition_view, placement->tag_index);
		if (definition->creation_flags & k_crate_definition_skip_damage_collision_flag)
			crate->crate_flags |= k_crate_skip_damage_collision_flag;
		if (definition->model_index != NONE)
		{
			s_model_tag_view const *model = CRATE_TAG_GET(s_model_tag_view, definition->model_index);
			if (model->physics_model_index != NONE)
			{
				s_shape_block_table const *physics_model =
					CRATE_TAG_GET(s_shape_block_table, model->physics_model_index);
				// Only levels 1 and 2 qualify for this exclusion.
				bool has_other_body_level = false;
				for (long i = 0; i < physics_model->body_count; i++)
				{
					short body_level = physics_model->rigid_bodies[i].level;
					if (body_level != k_crate_low_body_level && body_level != k_crate_first_mid_body_level)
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
	s_crate_object_view *crate = (s_crate_object_view *)OBJECT_DATUM_AT(object_index);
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
   callback with machines. */
struct s_crate_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *unknown10[7];
	bool (__stdcall *create)(long, s_object_placement_data const *, long);
	void *unknown30[4];
	bool (__stdcall *update)(long);
	void *late_update;
	void *test_cluster_visibility;
	bool (__stdcall *query_function_value)(long, long, long, long);
	void *unknown50[13];
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

s_crate_type_definition_view g_object_type_crate =
{
	"crate", _tag_code_crate, sizeof(s_crate_object_view),
	k_scenario_crates_block_offset, k_scenario_crates_palette_offset, sizeof(s_scenario_crate_view),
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
