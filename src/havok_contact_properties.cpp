// @flags /O2 /arch:SSE /Gr
// Contact calculations use the motion of a point on a component's main body
// and the material properties of the shape or entity it touches.

#include "base_definitions.h"
#include "globals.h"
#include "havok_components.h"
#include "contact_shape.h"

void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component,
	point3f const *point);
void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
extern transform4x3f *g_real_math_identity_matrix4x3;

// Reports the change since the previous velocity sample and saves the current sample.
// The returned rotation is always the identity on success, even after computing the relative rotation.
// @retail 0x182020
bool havok_component_sample_point_motion(long component_index, vector3f *previous_velocity, point3f const *point,
	transform4x3f const *transform, transform4x3f *matrix, vector3f *velocity,
	vector3f *delta_velocity, matrix3x3 *rotation)
{
	bool result = false;
	if (component_index != NONE)
	{
		s_havok_component *component = havok_component_get(component_index);
		long body_index = havok_component_main_rigid_body_index_get(component);
		long valid_index;
		if (body_index < 0)
			valid_index = 0;
		else
		{
			valid_index = component->rigid_bodies.size - 1;
			if (body_index <= valid_index)
				valid_index = body_index;
		}
		if (valid_index == body_index)
		{
			transform4x3f body_matrix;
			transform4x3f inverse;
			transform4x3f relative;
			vector3f velocity_sample;
			component->rigid_body_matrix_get(body_index, &body_matrix);
			matrix4x3_invert(&body_matrix, &inverse);
			matrix4x3_concatenate(transform, &inverse, &relative);
			matrix4x3_invert(&relative, &relative);
			*rotation = relative.rotation;
			havok_component_rigid_body_point_velocity_get(&velocity_sample, body_index, component, point);
			*velocity = velocity_sample;
			*rotation = g_real_math_identity_matrix4x3->rotation;
			delta_velocity->i = velocity_sample.i - previous_velocity->i;
			delta_velocity->j = velocity_sample.j - previous_velocity->j;
			delta_velocity->k = velocity_sample.k - previous_velocity->k;
			*previous_velocity = velocity_sample;
			*matrix = body_matrix;
			result = true;
		}
	}
	return result;
}

class c_material_shape : public c_contact_shape_view
{
public:
	byte unknown10[0x30 - 0x10];
	c_material_shape *child;
};

struct s_material_properties
{
	byte unknown00[0x1c];
	real friction;
	real restitution;
	byte unknown24[0xb4 - 0x24];
};

struct s_material_globals_view
{
	byte unknown00[0x150];
	long count;
	s_material_properties *materials;
};

struct s_material_object
{
	long definition_index;
	byte unknown04[0x10a - 4];
	byte flags;
};

struct s_material_object_header
{
	byte unknown00[3];
	byte type;
	long unknown04;
	s_material_object *object;
};

static inline s_material_object_header *material_object_header_get(long object_index)
{
	return &((s_material_object_header *)g_object_headers->data)[object_index & 0xffff];
}

struct s_entity_material_view
{
	byte unknown00[0x4c];
	real friction;
	real restitution;
};

struct s_lookup_source;
short *havok_surface_get_material_index(s_lookup_source const *source, short *result);
long havok_entity_component_index_get(hkEntity const *entity);
extern short g_havok_default_material_index;

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))

// A swept shape uses its child for the material lookup. Shape data takes priority over entity data.
// Structure shapes require a valid surface material index. On other shapes, user data values
// from 1 through 16 are numbers and cannot supply a material pointer.
// @retail 0x182b90
void havok_get_contact_material(c_material_shape *shape, hkEntity const *entity,
	real *friction, real *restitution, short *material)
{
	if (shape->type() == 0x17)
		shape = shape->child;
	if (shape->type() == 0x18)
	{
		short index = contact_index_of_material(shape);
		s_material_properties *properties = 0;
		if (index != NONE && index >= 0)
		{
			s_material_globals_view *globals = (s_material_globals_view *)g_globals_tag;
			if (index < globals->count)
				properties = &globals->materials[index];
		}
		/* The lookup writes the second of two shorts to match the original's code. */
		short material_indices[2];
		*material = *havok_surface_get_material_index((s_lookup_source *)shape, &material_indices[1]);
		*friction = properties->friction;
		*restitution = properties->restitution;
		return;
	}
	if (shape->user_data().value && PIN(shape->user_data().value, 1, 16) != shape->user_data().value)
	{
		s_shape_material *properties = shape->user_data().material;
		*material = properties->material;
		*friction = properties->friction;
		*restitution = properties->restitution;
		return;
	}
	if (!entity)
	{
		*material = g_havok_default_material_index;
		*friction = 1.0f;
		*restitution = 0.0f;
		return;
	}
	long component_index = havok_entity_component_index_get(entity);
	if (component_index != NONE)
	{
		s_havok_component *component = havok_component_get(component_index);
		long type = material_object_header_get(component->object_index)->type;
		if (type == 0)
		{
			s_material_object *object = material_object_header_get(component->object_index)->object;
			byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
			bool alternate = (bool)((object->flags >> 2) & 1);
			*friction = ((s_entity_material_view const *)entity)->friction;
			*restitution = ((s_entity_material_view const *)entity)->restitution;
			short *selected = alternate ? (short *)(definition + 0x282) : (short *)(definition + 0x280);
			*material = *selected;
			return;
		}
		else if (type == 12)
		{
			s_material_object *object = material_object_header_get(component->object_index)->object;
			byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
			bool alternate = (bool)((object->flags >> 2) & 1);
			*friction = ((s_entity_material_view const *)entity)->friction;
			*restitution = ((s_entity_material_view const *)entity)->restitution;
			short *selected = alternate ? (short *)(definition + 0xf2) : (short *)(definition + 0xf0);
			*material = *selected;
			return;
		}
	}
	else
	{
		*material = g_havok_default_material_index;
		*friction = 1.0f;
		*restitution = 0.0f;
		return;
	}
	*material = g_havok_default_material_index;
	*friction = 1.0f;
	*restitution = 0.0f;
}
