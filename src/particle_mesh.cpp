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

struct s_tag_data { long size; byte *address; };
struct s_particle_property
{
	short input_index, range_index;
	word modifier;
	short modifier_index;
	s_tag_data function;
};

/* the particle inputs that the properties use; bit i of mask says that values[i] is up to date */
struct s_draw_value_cache
{
	real values[17];
	dword mask;
	void *system;
	void *location;
	void const *particle;
};

/* one mesh of the model, as a part of the index list */
struct s_draw_index_span
{
	byte field_0[4];
	word first, count;
};

/* A particle model tag. Each span is one mesh, input_mask has a bit for each particle input that the
   properties use, and orientation is:
   0: facing the camera
   1: along the direction of travel, turned about its left axis
   2: along the direction of travel, turned about its up axis
   3: upright and following the camera's heading, turned about its left axis
   4: upright and following the camera's heading, turned about its up axis */
struct s_draw_mesh_definition
{
	long field_0;
	long orientation;
	byte field_8[0x20-8];
	s_particle_property scale_x, scale_y, scale_z, angle;
	byte field_60[0x80-0x60];
	long span_count;
	s_draw_index_span *spans;
	byte field_88[0x94-0x88];
	word *indices;
	byte field_98[0xd8-0x98];
	dword input_mask;
};

/* constant_index is the vertex input that takes the color, or NONE if the vertex program has none */
struct s_draw_mesh_context { s_draw_mesh_definition const *definition; long constant_index; };

/* a particle, as far as the random number that picks its mesh */
struct s_draw_mesh_seed { byte field_0[0x1a]; word mesh_seed; };

typedef char check_draw_mesh_mask[offsetof(s_draw_mesh_definition, input_mask)==0xd8?1:-1];

void __stdcall particle_evaluate_inputs(dword mask, void *a, void *b, void const *c, real *values);
real particle_evaluate_scalar_property(s_particle_property const *property, real const *values);
real vector3f_normalize_get_length(vector3f *v);
vector3f *vector3f_get_any_perpendicular(vector3f const *v, vector3f *out);
matrix3x3 *matrix3x3_concatenate(matrix3x3 const *right, matrix3x3 const *left, matrix3x3 *out);
void texture_stages_apply();

/* The rotation by an angle, given as its sine and cosine, about a unit axis. It gives the same matrix as
   axis_rotation_from_sine_cosine (axis_rotation_matrix.h) but multiplies in another order. Written this way
   to match the original's code. */
PRIVATE __forceinline void draw_rotation_up(vector3f const *axis, real sine, real cosine, matrix3x3 *out)
{
	vector3f axis_squared, axis_sine;
	axis_squared.i=axis->i*axis->i;
	axis_squared.j=axis->j*axis->j;
	axis_squared.k=axis->k*axis->k;
	vector3f_scale(axis,sine,&axis_sine);
	out->forward.i=(1.0f-axis_squared.i)*cosine+axis_squared.i;
	real t=1.0f-cosine;
	real tij=(t*axis->i)*axis->j;
	out->left.i=tij-axis_sine.k;
	out->forward.j=tij+axis_sine.k;
	out->left.j=(1.0f-axis_squared.j)*cosine+axis_squared.j;
	real tk=t*axis->k;
	real tki=tk*axis->i;
	out->up.i=tki+axis_sine.j;
	out->forward.k=tki-axis_sine.j;
	out->up.k=(1.0f-axis_squared.k)*cosine+axis_squared.k;
	real tkj=tk*axis->j;
	out->up.j=tkj-axis_sine.i;
	out->left.k=tkj+axis_sine.i;
}

// Draws one particle: picks a mesh by the particle's random number, turns it by the angle property (in full
// turns) and by the model's orientation, scales it by the three scale properties and by scale, and draws its
// triangles. The matrix and position go into vertex inputs 12 to 14, one row each. direction is the direction
// of travel. particle_location_visit_particles calls it for every particle.
// @retail 0x224fd0
void __stdcall particle_on_model_draw(s_draw_mesh_seed const *seed, s_draw_value_cache *values,
	point3f const *position, vector3f const *direction, real scale, color4f const *color,
	s_draw_mesh_context const *context)
{
	s_draw_mesh_definition const *definition=context->definition;
	s_draw_index_span const *span=&definition->spans[seed->mesh_seed%definition->span_count];
	/* 0xf80f: the inputs that belong to the particle itself; the caller has the others ready */
	dword mask=definition->input_mask&0xf80f;
	particle_evaluate_inputs(~values->mask&mask,values->system,values->location,values->particle,values->values);
	values->mask|=mask;
	real angle=particle_evaluate_scalar_property(&definition->angle,values->values)*6.2831854820251465f;
	real sine=(real)sin(angle), cosine=(real)cos(angle);
	real scale_i=particle_evaluate_scalar_property(&definition->scale_x,values->values)*scale;
	real scale_j=particle_evaluate_scalar_property(&definition->scale_y,values->values)*scale;
	real scale_k=particle_evaluate_scalar_property(&definition->scale_z,values->values)*scale;
	matrix3x3 rotation, basis;
	switch(definition->orientation)
	{
	case 0:
	case 1:
	case 3:
		axis_rotation_from_sine_cosine(g_real_math_left3d,sine,cosine,&rotation);
		break;
	case 2:
	case 4:
		draw_rotation_up(g_real_math_up3d,sine,cosine,&rotation);
		break;
	default: __assume(0);
	}
	vector3f_scale(&rotation.forward,scale_i,&rotation.forward);
	vector3f_scale(&rotation.left,scale_j,&rotation.left);
	vector3f_scale(&rotation.up,scale_k,&rotation.up);
	switch(definition->orientation)
	{
	case 0:
		basis.up=g_frame_storage.camera.up;
		vector3f_negate_ab(&g_frame_storage.camera.forward,&basis.forward);
		cross3f(&basis.up,&basis.forward,&basis.left);
		break;
	case 1:
	case 2:
		basis.up=*direction;
		vector3f_normalize_get_length(&basis.up);
		vector3f_get_any_perpendicular(&basis.up,&basis.forward);
		cross3f(&basis.up,&basis.forward,&basis.left);
		break;
	case 3:
	case 4:
		basis.up=*g_real_math_up3d;
		cross3f(&basis.up,&g_frame_storage.camera.forward,&basis.left);
		cross3f(&basis.left,&basis.up,&basis.forward);
		break;
	}
	matrix3x3_concatenate(&basis,&rotation,&rotation);
	word *indices=definition->indices;
	D3DDevice_SetVertexData4f(12,rotation.forward.i,rotation.left.i,rotation.up.i,position->x);
	D3DDevice_SetVertexData4f(13,rotation.forward.j,rotation.left.j,rotation.up.j,position->y);
	D3DDevice_SetVertexData4f(14,rotation.forward.k,rotation.left.k,rotation.up.k,position->z);
	/* Written this way to match the original's code. */
	if(context->constant_index!=NONE)
		D3DDevice::SetVertexData4f(context->constant_index,color->red,color->green,color->blue,color->alpha);
	word count=span->count, first=span->first;
	texture_stages_apply();
	D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLELIST,count,indices+first);
}
