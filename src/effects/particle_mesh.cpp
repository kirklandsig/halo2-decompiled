// @flags /O2 /arch:SSE /Gr
// Drawing one particle of a particle model: a small mesh with a turn, scale and color of its own.

#include "base_definitions.h"
#include "frame_storage.h"
#include "globals.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "axis_rotation_matrix.h"
#include <xtl.h>
#include <math.h>
#include <stddef.h>
#include "particle_mesh.h"
#include "particle_simulation_and_rendering.h"
#include "vector_magnitudes.h"
#include "vector_angle_and_perpendicular.h"
#include "matrix_products.h"
#include "render_device.h"

#include "particle_property_inputs.h"
#include "particle_records.h"
#include "particle_tag_views.h"
#include "angles.h"

/* The first of the three vertex inputs that take the transform of the particle */
enum { k_model_transform_input = 12 };

/* Builds a rotation matrix in out from a unit axis and the sine and cosine of the angle. It gives the same
   matrix as axis_rotation_from_sine_cosine (axis_rotation_matrix.h) but multiplies in another order. */
PRIVATE __forceinline void particle_axis_rotation_from_sine_cosine(
	vector3f const *axis, real sine, real cosine, matrix3x3 *out)
{
	vector3f axis_squared, axis_sine;
	axis_squared.i = axis->i * axis->i;
	axis_squared.j = axis->j * axis->j;
	axis_squared.k = axis->k * axis->k;
	vector3f_scale(axis, sine, &axis_sine);
	out->forward.i = (1.0f - axis_squared.i) * cosine + axis_squared.i;
	real t = 1.0f - cosine;
	real tij = (t * axis->i) * axis->j;
	out->left.i = tij - axis_sine.k;
	out->forward.j = tij + axis_sine.k;
	out->left.j = (1.0f - axis_squared.j) * cosine + axis_squared.j;
	real tk = t * axis->k;
	real tki = tk * axis->i;
	out->up.i = tki + axis_sine.j;
	out->forward.k = tki - axis_sine.j;
	out->up.k = (1.0f - axis_squared.k) * cosine + axis_squared.k;
	real tkj = tk * axis->j;
	out->up.j = tkj - axis_sine.i;
	out->left.k = tkj + axis_sine.i;
}

// Draws one particle as a mesh chosen by its random seed and turned and scaled by the tag's properties.
// Both modes that follow motion normalize the world velocity to get the up axis of the basis.
// The model then turns about the left or up axis of that basis.
// @retail 0x224fd0
void __stdcall particle_on_model_draw(s_particle_datum const *particle, s_particle_input_cache *inputs,
	point3f const *position, vector3f const *velocity, real scale, color4f const *color,
	s_draw_mesh_context const *context)
{
	s_particle_model_definition const *definition = context->definition;
	s_particle_mesh_span const *span = &definition->spans[particle->mesh_seed % definition->span_count];
	// The inputs of the particle. The caller has the others ready.
	dword mask = definition->input_mask & k_particle_inputs_of_particle;
	particle_evaluate_inputs(~inputs->mask & mask, inputs->system, inputs->location, inputs->particle, inputs->values);
	inputs->mask |= mask;
	real angle = particle_evaluate_scalar_property(&definition->angle, inputs->values) * k_radians_per_turn;
	real sine = (real)sin(angle), cosine = (real)cos(angle);
	real scale_i = particle_evaluate_scalar_property(&definition->scale_x, inputs->values) * scale;
	real scale_j = particle_evaluate_scalar_property(&definition->scale_y, inputs->values) * scale;
	real scale_k = particle_evaluate_scalar_property(&definition->scale_z, inputs->values) * scale;

	// Choose the local axis of rotation and scale each of the model's three axes.
	matrix3x3 rotation, basis;
	switch (definition->orientation)
	{
	case _particle_model_faces_camera:
	case _particle_model_along_motion_left:
	case _particle_model_upright_left:
		axis_rotation_from_sine_cosine(g_real_math_left3d, sine, cosine, &rotation);
		break;
	case _particle_model_along_motion_up:
	case _particle_model_upright_up:
		particle_axis_rotation_from_sine_cosine(g_real_math_up3d, sine, cosine, &rotation);
		break;
	default: __assume(0);
	}
	vector3f_scale(&rotation.forward, scale_i, &rotation.forward);
	vector3f_scale(&rotation.left, scale_j, &rotation.left);
	vector3f_scale(&rotation.up, scale_k, &rotation.up);

	// Orient the model in the world. Both along-motion modes point the basis's up axis along the velocity.
	switch (definition->orientation)
	{
	case _particle_model_faces_camera:
		basis.up = g_frame_storage.camera.up;
		vector3f_negate_inline(&g_frame_storage.camera.forward, &basis.forward);
		cross3f(&basis.up, &basis.forward, &basis.left);
		break;
	case _particle_model_along_motion_left:
	case _particle_model_along_motion_up:
		basis.up = *velocity;
		vector3f_normalize_get_length(&basis.up);
		vector3f_get_any_perpendicular(&basis.up, &basis.forward);
		cross3f(&basis.up, &basis.forward, &basis.left);
		break;
	case _particle_model_upright_left:
	case _particle_model_upright_up:
		basis.up = *g_real_math_up3d;
		cross3f(&basis.up, &g_frame_storage.camera.forward, &basis.left);
		cross3f(&basis.left, &basis.up, &basis.forward);
		break;
	}
	matrix3x3_concatenate(&basis, &rotation, &rotation);

	// Each vertex input holds one row of the transform, with the translation in its fourth component.
	word *indices = definition->indices;
	D3DDevice_SetVertexData4f(k_model_transform_input, rotation.forward.i, rotation.left.i, rotation.up.i, position->x);
	D3DDevice_SetVertexData4f(k_model_transform_input + 1, rotation.forward.j, rotation.left.j, rotation.up.j, position->y);
	D3DDevice_SetVertexData4f(k_model_transform_input + 2, rotation.forward.k, rotation.left.k, rotation.up.k, position->z);
	if (context->color_input != NONE)
		D3DDevice::SetVertexData4f(context->color_input, color->red, color->green, color->blue, color->alpha);
	word count = span->index_count, first = span->first_index;
	texture_stages_apply();
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST, count, indices + first);
}
