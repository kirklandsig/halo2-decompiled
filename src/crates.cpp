// @flags /O2 /Gr
/* The crate object type: loose objects that the physics moves. Holds the callbacks that create and update a
   crate, and the record of the type. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"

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

struct s_crate_rigid_body_view
{
	byte unknown00[0x1e];
	short motion_type;
	byte unknown20[0x90 - 0x20];
};

struct s_crate_physics_model_view
{
	byte unknown00[0x38];
	long rigid_body_count;
	s_crate_rigid_body_view *rigid_bodies;
};

struct s_crate_model_info_view
{
	byte unknown00[0x48];
	s_crate_physics_model_view *physics_model;
	byte unknown4c[8];
};

/* object_model_bind_transforms fills an s_crate_model_info_view, which it knows under another type name */
struct s_physics_node_matrices;
bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);
void __stdcall havok_component_apply_phantom_forces(s_havok_component *component, real position);

#define CRATE_GET(index) (((s_crate_header_view *)g_object_headers->data)[(index) & 0xffff].object)
#define CRATE_TAG_GET(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)

// Sets up a new crate. Bit 1 of its flags comes from bit 0 of the definition's flags, and is also set when
// all rigid bodies of the physics model have the motion type 1 or 2. False if the model has no rigid bodies.
// @retail 0x11bbf0
bool __stdcall crate_create(long object_index, s_crate_placement_view const *placement, long creation_argument2)
{
	s_crate_object_view *crate = CRATE_GET(object_index);
	dword *crate_flags_ptr = &crate->crate_flags;
	bool result = false;
	*crate_flags_ptr = 0;
	if (placement->definition_index != NONE)
	{
		s_crate_definition_view const *definition =
			CRATE_TAG_GET(s_crate_definition_view, placement->definition_index);
		if (definition->creation_flags & 1)
			crate->crate_flags |= 2;
		if (definition->model_index != NONE)
		{
			s_crate_model_view const *model = CRATE_TAG_GET(s_crate_model_view, definition->model_index);
			if (model->physics_model_index != NONE)
			{
				s_crate_physics_model_view const *physics_model =
					CRATE_TAG_GET(s_crate_physics_model_view, model->physics_model_index);
				bool has_other_motion_type = false;
				for (long i = 0; i < physics_model->rigid_body_count; i++)
				{
					short motion_type = physics_model->rigid_bodies[i].motion_type;
					if (motion_type != 1 && motion_type != 2)
						has_other_motion_type = true;
				}
				if (!has_other_motion_type)
					crate->crate_flags |= 2;
			}
		}
	}
	s_crate_model_info_view info;
	if (object_model_bind_transforms((s_physics_node_matrices *)&info, object_index) && info.physics_model->rigid_body_count > 0)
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

/* the record of the crate object type: its sizes, its callbacks, of which it shares the one at +0x4c with the
   machine, and its type list (object, then crate) */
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

bool __stdcall machine_query_function_value(long object_index, long key, long value, long positive);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
extern s_crate_type_definition_view g_object_type_crate;

s_crate_type_definition_view g_object_type_crate =
{
	"crate", 'bloc', 0x130, 0x328, 0x330, 0x4c,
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
