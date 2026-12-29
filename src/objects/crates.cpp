// @flags /O2 /Gr
// The crate object type and its callbacks for creating and updating crates, loose objects that move under physics.

#include "base_definitions.h"
#include "globals.h"
#include "object_datum.h"
#include "object_placement_data.h"
#include "physlib_components.h"
#include "crates.h"
#include "object_model_transforms.h"
#include "model_tag.h"
#include "physlib_phantom_forces.h"
#include "machine_object_type.h"
#include "object_base_type.h"
#include "physics_model_body_assembly.h"

enum
{
	_tag_code_crate = 'bloc',
	k_crate_tint_color_count = 4
};

// Damage traces pass by a crate with the second flag, in crate_flags. The first, in creation_flags of the
// crate's definition, asks for it.
#define k_crate_definition_skip_damage_collision_flag 1
#define k_crate_skip_damage_collision_flag 2

// The fields of a crate that this file uses. Up to crate_flags they are those of s_object_common_datum (object_datum.h).
struct s_crate_object_view
{
	byte unknown000[0xb4];
	long physlib_component_index;
	byte unknown0b8[4];
	long last_active_time;
	struct
	{
		word : 8;
		word is_at_rest : 1;
		word : 3;
		word has_phantom_or_replacement_bodies : 1;
		word : 3;
	} state;
	byte unknown0c2[0x12c - 0xc2];
	dword crate_flags;
};

// One crate placement in the scenario. Only its size is used here, in g_object_type_crate.
// object_placement_build_from_scenario fills the s_object_placement_data that crate_create receives.
struct s_scenario_crate_view
{
	byte unknown00[0x38];
	long tint_mask;
	dword tint_colors[k_crate_tint_color_count];
};
CHECK_SIZE(s_scenario_crate_view, 0x4c);

// The two fields of a crate's tag that creation reads.
struct s_crate_definition_view
{
	byte unknown00[0x38];
	long model_index;
	byte unknown3c[0xbc - 0x3c];
	dword creation_flags;
};

// s_physics_node_matrices with only the pointer to the physics model named, which is all that is needed here.
struct s_crate_model_info_view
{
	byte unknown00[0x48];
	s_physics_model_tag *physics_model_data;
	byte unknown4c[8];
};
CHECK_OFFSET(s_crate_model_info_view, physics_model_data, 0x48);
CHECK_SIZE(s_crate_model_info_view, 0x54);

#define CRATE_TAG_GET(type, index) ((type *)g_tag_instances[(index) & k_tag_index_mask].bytes)

// Sets up a new crate and returns true if it binds the model transforms and finds at least one physics body.
// Damage traces skip the crate if its tag requests it or every rigid body has level 1 or 2.
// failure_flag_address goes unused.
// @retail 0x11bbf0
bool __stdcall crate_create(long object_index, s_object_placement_data const *placement, long failure_flag_address)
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
				s_physics_model_tag const *physics_model =
					CRATE_TAG_GET(s_physics_model_tag, model->physics_model_index);
				// The physics tag gives each body a level. For each nonfixed group of bodies,
				// physlib_component_select_collision_layer uses the highest level in the group.
				// Levels up to 1 select the low crate layer, 2 through 4 the middle one and 5 or more the high one.
				// For fixed motion the selector returns the fixed layer. The body factory can override the layer.
				// This test excludes the crate from damage traces if all its bodies have level 1 or 2.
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
	if (object_model_bind_transforms((s_physics_node_matrices *)&info, object_index) && info.physics_model_data->body_count > 0)
		result = true;
	return result;
}

// Updates the crate for one tick and returns true if it needs another. A crate that is not at rest does, and so
// does one that applies forces.
// It applies forces if it has a physics component and phantoms or replacement bodies. Phantoms are volumes that act
// on the bodies inside them. A replacement body stands in when phantoms turn off.
// While the crate is moving, it records the current game tick.
// @retail 0x11bce0
bool __stdcall crate_update(long object_index)
{
	s_crate_object_view *crate = (s_crate_object_view *)OBJECT_DATUM_AT(object_index);
	bool result = false;
	if (TEST_FIELD_BIT(crate->state.has_phantom_or_replacement_bodies) && crate->physlib_component_index != NONE)
	{
		physlib_component_apply_phantom_forces(physlib_component_get(crate->physlib_component_index), 1.0f);
		result = true;
	}
	if (!crate->state.is_at_rest)
	{
		crate->last_active_time = g_game_time_globals->game_time;
		result = true;
	}
	return result;
}

/* The record that makes crates known to the object system, laid out as s_object_type_definition in object_dispatch.h,
   which names the callbacks that crates leave empty. The type hierarchy lists the base object before the crate.
   Crates share the function query callback with machines. */
struct s_crate_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_create[7];
	bool (__stdcall *create)(long, s_object_placement_data const *, long);
	void *callbacks_before_update[4];
	bool (__stdcall *update)(long);
	void *late_update;
	void *test_cluster_visibility;
	bool (__stdcall *query_function_value)(long, long, long, long);
	void *callbacks_after_query[13];
	void *type_hierarchy[2]; /* the first two of its 16 places */
	byte remaining_hierarchy_and_next[0xc8 - 0x8c];
};

s_crate_type_definition_view g_object_type_crate =
{
	"crate", _tag_code_crate, sizeof(s_crate_object_view),
	offsetof(s_loaded_scenario, crate_placement_count), offsetof(s_loaded_scenario, crate_palette_count),
	sizeof(s_scenario_crate_view),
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
