// @flags /O2 /Gr
// The rigid bodies of a biped's physics component: the many bodies of a ragdoll, or one body for the whole
// character.
#include "base_definitions.h"
#include "model_tag.h"
#include "object_datum.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "physlib_component_biped_bodies.h"
#include "unit_eye_position.h"
#include "physlib_component_model_bodies.h"
#include "physlib_component_body_creation.h"

enum
{
	_biped_ragdoll_mode_active = 1,
	_biped_ragdoll_mode_frozen = 2,
	_physlib_collision_layer_biped_living = 9
};

#define k_unit_state_crouching_bit 23

// Builds a biped's ragdoll bodies or requests a single character body. A fallen biped tries its physics
// model if the ragdoll is active or _biped_definition_disable_ragdoll_bit prevents it from starting.
// If the model yields no bodies, the fallback requests the ordinary fallen layer even when frozen.
// @retail 0x1d6b80
void physlib_component_build_biped_bodies(s_physlib_component *component)
{
	long object_index = component->object_index;
	s_biped_record *biped = (s_biped_record *)physlib_object_get(object_index);
	s_biped_definition *definition = (s_biped_definition *)g_tag_instances[biped->definition_index & k_tag_index_mask].bytes;
	s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->object.model_tag_index & k_tag_index_mask].bytes;
	bool is_crouched;
	// The pragmas keep the call out of line to match the original's code.
#pragma inline_depth(0)
	is_crouched = (bool)((biped->state_flags >> k_unit_state_crouching_bit) & 1) || biped_is_lunge_crouched(object_index);
#pragma inline_depth()
	byte *physics_state = &biped->physics_mode;
	bool is_fallen = *physics_state == _biped_physics_fallen;
	// Bit 11 is _biped_definition_disable_ragdoll_bit, local to bipeds.cpp. A set bit
	// lets the fallen biped use the model even if it never entered active ragdoll mode.
	if (is_fallen && model->physics_model_index != NONE &&
		(biped->ragdoll_mode == _biped_ragdoll_mode_active || (bool)((definition->biped.flags >> 11) & 1)))
	{
		component->maximum_body_level = physlib_component_build_from_model(component, false, false, true);
		if (!component->rigid_bodies.size)
		{
			physlib_component_release_bodies(component);
			physlib_component_add_character_body(component, &definition->biped.physics, physics_state,
				_physlib_collision_layer_biped_living, _physlib_collision_layer_biped_fallen,
				is_crouched, is_fallen);
		}
		else
		{
			component->flags |= k_physlib_component_ignores_surface_velocity_flag;
		}
	}
	else
	{
		// A frozen ragdoll requests layer 11 (_collision_layer_biped_depleted).
		// Physics flag bit 6 can still force layer 10 (_physlib_collision_layer_biped_fallen).
		physlib_component_add_character_body(component, &definition->biped.physics, physics_state,
			_physlib_collision_layer_biped_living,
			_physlib_collision_layer_biped_fallen + (biped->ragdoll_mode == _biped_ragdoll_mode_frozen),
			is_crouched, is_fallen);
	}
}
