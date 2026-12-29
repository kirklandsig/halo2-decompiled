// @flags /O2 /arch:SSE /Gr
// Two separate lookups. A component holds the rigid bodies of one game object.
// physlib_component_sample_point_motion gives the velocity of a point that moves with a component's main body.
// The walking code uses it for the object that carries a character.
// physlib_get_contact_material gives the material index, friction and restitution for one side of a contact.
// A swept shape covers the space its child crosses during a physics step.

#include "object_kinds.h"
#include "physlib_shape_type_names.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "contact_shape.h"
#include "physlib_contact_properties.h"
#include "material_impact_response.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "character_physics_walking.h"
#include "physlib_bsp_surface_shapes.h"
#include "object_tag_definitions.h"
#include "value_limits.h"
#include "object_datum.h"

// body_depleted belongs to a word. These material lookups read only the low byte, vitality_flags.
#define k_object_body_depleted_bit 2

// Returns true when it samples the velocity of a world point moving with the component's main body.
// Writes the body's transform and the change since the previous velocity sample. Saves the current sample.
// Returns false and leaves the outputs alone without a component or a main body.
// The returned rotation is always the identity on success, even after computing the relative rotation.
// The walking code supplies its movement frame as the reference and saves the body's pose as the platform frame.
// @retail 0x182020
bool physlib_component_sample_point_motion(long component_index, vector3f *previous_velocity, point3f const *point,
	transform4x3f const *reference_transform, transform4x3f *body_transform_out, vector3f *velocity,
	vector3f *delta_velocity, matrix3x3 *rotation)
{
	bool result = false;
	if (component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(component_index);
		long body_index = physlib_component_main_rigid_body_index_get(component);
		long valid_index;
		if (body_index < 0)
		{
			valid_index = 0;
		}
		else
		{
			valid_index = component->rigid_bodies.size - 1;
			if (body_index <= valid_index)
			{
				valid_index = body_index;
			}
		}
		if (valid_index == body_index)
		{
			transform4x3f body_matrix;
			transform4x3f inverse;
			transform4x3f relative;
			vector3f velocity_sample;
			component->rigid_body_matrix_get(body_index, &body_matrix);
			matrix4x3_invert(&body_matrix, &inverse);
			matrix4x3_concatenate(reference_transform, &inverse, &relative);
			matrix4x3_invert(&relative, &relative);
			*rotation = relative.rotation;
			physlib_component_rigid_body_point_velocity_get(&velocity_sample, body_index, component, point);
			*velocity = velocity_sample;
			*rotation = g_real_math_identity_matrix4x3->rotation;
			delta_velocity->i = velocity_sample.i - previous_velocity->i;
			delta_velocity->j = velocity_sample.j - previous_velocity->j;
			delta_velocity->k = velocity_sample.k - previous_velocity->k;
			*previous_velocity = velocity_sample;
			*body_transform_out = body_matrix;
			result = true;
		}
	}
	return result;
}

// This view of c_material_shape in physics_model_shapes.cpp has the contact shape as its base.
// The #define gives the view the class name that physlib_get_contact_material takes.
// Only a swept shape uses the child pointer at this offset.
#define c_material_contact_shape_view c_material_shape
class c_material_contact_shape_view : public c_contact_shape_view
{
public:
	byte unknown10[0x30 - 0x10];
	c_material_contact_shape_view *child;
};
#undef c_material_contact_shape_view

// Returns the header for the object that owns the component.
static inline s_object_header_datum *material_object_header_get(long object_index)
{
	return &((s_object_header_datum *)g_object_headers->data)[object_index & k_record_pool_index_mask];
}

// The two contact coefficients follow the fields exposed by c_physlib_entity_view. Restitution controls bounce.
struct s_entity_material_view
{
	byte unknown00[0x4c];
	real friction;
	real restitution;
};

// Gets the material index, friction and restitution for one side of a contact. Shape data takes priority
// over entity data. A swept shape uses its child. Surface shapes require a valid global material index.
// On other shapes, user data that holds a shape number cannot supply a material pointer.
// @retail 0x182b90
void physlib_get_contact_material(c_material_shape *shape, c_physlib_entity_view const *entity,
	real *friction, real *restitution, short *material)
{
	// Unwrap a swept shape to inspect its inner shape.
	if (shape->type() == _physlib_shape_type_convex_sweep)
	{
		shape = shape->child;
	}

	// Collision surface shapes look up friction and restitution in the global materials table.
	if (shape->type() == _physlib_shape_type_surface)
	{
		short material_index = contact_index_of_material(shape);
		s_global_material *properties = 0;
		if (material_index != NONE && material_index >= 0)
		{
			s_tag_header_globals *globals = g_globals_tag;
			if (material_index < globals->material_count)
			{
				// The globals tag stores the material table as bytes.
				properties = &((s_global_material *)globals->materials)[material_index];
			}
		}
		/* Repeat the surface lookup for the returned index. The lookup writes the second of two shorts to match the
		   original's code. */
		short material_indices[2];
		*material = *physlib_surface_get_material_index((s_surface_material_view *)shape, &material_indices[1]);
		// An invalid material index leaves properties null for both reads, as in the original.
		*friction = properties->friction;
		*restitution = properties->restitution;
		return;
	}

	// Other shapes carry a material pointer when user data is neither zero nor a shape number.
	if (shape->user_data().value &&
		PIN(shape->user_data().value, c_contact_shape_view::k_shape_user_data_minimum_number,
			c_contact_shape_view::k_shape_user_data_maximum_number) !=
			shape->user_data().value)
	{
		s_shape_material *properties = shape->user_data().material;
		*material = properties->surface_material_index;
		*friction = properties->friction;
		*restitution = properties->restitution;
		return;
	}
	if (!entity)
	{
		*material = g_physlib_default_material_index;
		*friction = 1.0f;
		*restitution = 0.0f;
		return;
	}

	// Bipeds and creatures supply friction and restitution from the entity.
	// The body-depleted bit selects the dead or living material index in the definition.
	long component_index = physlib_entity_component_index_get(entity);
	if (component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(component_index);
		long object_kind = material_object_header_get(component->object_index)->type;
		if (object_kind == _object_kind_biped)
		{
			s_object_common_datum *object = material_object_header_get(component->object_index)->object;
			s_biped_definition *definition = (s_biped_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			bool is_body_depleted = (bool)((object->vitality_flags >> k_object_body_depleted_bit) & 1);
			*friction = ((s_entity_material_view const *)entity)->friction;
			*restitution = ((s_entity_material_view const *)entity)->restitution;
			short *selected_material = is_body_depleted ?
				&definition->biped.physics.dead_global_material_index :
				&definition->biped.physics.living_global_material_index;
			*material = *selected_material;
			return;
		}
		else if (object_kind == _object_kind_creature)
		{
			s_object_common_datum *object = material_object_header_get(component->object_index)->object;
			s_creature_definition *definition = (s_creature_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			bool is_body_depleted = (bool)((object->vitality_flags >> k_object_body_depleted_bit) & 1);
			*friction = ((s_entity_material_view const *)entity)->friction;
			*restitution = ((s_entity_material_view const *)entity)->restitution;
			short *selected_material = is_body_depleted ?
				&definition->physics.dead_global_material_index :
				&definition->physics.living_global_material_index;
			*material = *selected_material;
			return;
		}
	}
	else
	{
		*material = g_physlib_default_material_index;
		*friction = 1.0f;
		*restitution = 0.0f;
		return;
	}

	// Use the default material when no shape or character material applies.
	*material = g_physlib_default_material_index;
	*friction = 1.0f;
	*restitution = 0.0f;
}
