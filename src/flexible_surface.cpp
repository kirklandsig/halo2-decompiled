// @flags /O2 /arch:SSE /Gr
// Cloths: grids of up to 128 vertices that hang from markers of an object and move with it, pulled by gravity
// and the wind. They are one of the widget types an object can have. cloth_pool.cpp has their pool.

#include "shader_storage.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "object_markers.h"
#include "effects.h"
#include "vector_products.h"
#include "axis_rotation.h"
#include "normalize3d.h"
#include "bit_vector.h"
#include "vertex_inputs.h"
#include <math.h>
#include <xtl.h>

// A vertex has no velocity: it is the way from previous to position.
struct s_surface_vertex { point3f position, previous; vector3f normal; };
struct s_surface_attachment { short vertex, marker, unknown4; };
// A cloth. origin and speed are those of its object in the last update, pinned has a bit for each vertex that
// is held by a marker, and an attachment names such a vertex and the marker's index.
struct s_surface_record
{
	short salt, unknown2;
	long tag_index, object_index;
	real unknown_c;
	point3f origin;
	real speed;
	s_surface_vertex vertices[128];
	dword pinned[4];
	s_surface_attachment attachments[6];
	short attachment_count, unknown1256;
};
struct s_surface_rest_vertex { point3f position; real u, v; };
// Two vertices that are held at a distance from each other.
struct s_surface_link { long unknown0; long a : 16, b : 16; real length; long unknownc; };
// The definition of a cloth. Bit 1 of flags sorts the markers along x instead of z.
struct s_surface_definition
{
	word flags, unknown2;
	long marker_name;
	byte unknown8[8];
	short columns, rows;
	byte unknown14[10];
	short iterations;
	real gravity, damping, wind_scale, tangent_drag;
	byte unknown30[0x1c];
	long vertex_count;
	s_surface_rest_vertex *vertices;
	long triangle_index_count;
	short *triangle_indices;
	long strip_index_count;
	short *strip_indices;
	long link_count;
	s_surface_link *links;
};
struct s_surface_object_flags { byte unknown0[0x10a]; word bit0 : 1, bit1 : 1, has_died : 1; };
struct s_surface_object_header { short salt; byte flags, inactive; long unknown4; byte *object; };

static inline s_surface_record *surface_record(long index)
{
	return (s_surface_record *)(g_cloths->data + (index & 0xffff) * 0x1258);
}
static inline s_surface_definition *surface_definition(s_surface_record *record)
{
	return (s_surface_definition *)g_tag_instances[record->tag_index & 0xffff].bytes;
}
static inline s_surface_object_header *surface_object_header(long index)
{
	return (s_surface_object_header *)(g_object_headers->data + (index & 0xffff) * 12);
}

// Scales the horizontal part of a vector to length 1 and returns its old length, or 0 if it is almost zero.
static inline real surface_normalize_horizontal(vector3f *v)
{
	real length = (real)sqrt(v->i*v->i + v->j*v->j);
	if (!(fabs(length) < 0.0001f))
	{
		real inverse = 1.0f / length;
		v->i *= inverse; v->j *= inverse;
	}
	else
		length = 0.0f;
	return length;
}

void object_root_read_velocities(long, vector3f *, vector3f *);
real vector3f_normalize_get_length(vector3f *);
long camera_get_view_type(long);
long player_get_index(long local_player_index);
void object_widget_delete(long, long);
extern dword g_render_frame_number;
long g_cloth_wind_last_frame;
bool g_cloth_wind_direction_initialized;
real g_cloth_wind_strength;
vector3f g_cloth_wind_direction;

bool cloth_choose_attachments(long);
bool cloth_place_on_object(long, long);
void cloth_update_normals(long);
void __stdcall cloth_solve_links(long);
void cloth_follow_object(long);
void cloth_get_wind(long, vector3f *);
void cloth_move_vertices(long);
void __stdcall cloth_reset_to_rest_shape(long);
void cloth_delete_if_owner_dead(long);

// Moves every cloth on by a step, without regard to the elapsed time, and deletes those of objects that have
// long been dead.
// @retail 0x1168a0
void __stdcall cloths_update(real elapsed)
{
	long index = data_datum_index(g_cloths, record_pool_get_next_used_index(g_cloths, 0));
	while (index != NONE)
	{
		long slot = index & 0xffff;
		s_surface_record *const &record = surface_record(index);
		record->unknown_c = 0.0f;
		cloth_solve_links(index);
		cloth_move_vertices(index);
		cloth_update_normals(index);
		cloth_delete_if_owner_dead(index);
		long next = index == NONE ? 0 : slot + 1;
		index = data_datum_index(g_cloths, data_find_index(g_cloths, next));
	}
}

// Creates a cloth on an object, or returns -1 when the object lacks the markers to hang it from.
// @retail 0x116980
long __stdcall cloth_new(long tag_index, long object_index)
{
	long result = NONE;
	if (tag_index != NONE && object_index != NONE)
	{
		result = record_pool_allocate(g_cloths);
		if (result != NONE)
		{
			s_surface_record *record = surface_record(result);
			record->tag_index = tag_index;
			record->object_index = object_index;
			record->unknown_c = 0.0f;
			if (!cloth_place_on_object(object_index, result))
			{
				record_pool_release(g_cloths, result);
				result = NONE;
			}
		}
	}
	return result;
}

// Deletes a cloth when its object is dead and has not moved in the physics for ten seconds.
// @retail 0x117080
void cloth_delete_if_owner_dead(long index)
{
	long object_index = surface_record(index)->object_index;
	if (object_index != NONE)
	{
		s_surface_object_header *header = surface_object_header(object_index);
		byte *object = header->object;
		if (!header->inactive && TEST_FIELD_BIT(((s_surface_object_flags *)object)->has_died) &&
			(real)(g_game_time_globals->game_time - *(long *)(object + 0xbc)) * g_game_time_globals->rate > 10.0f)
			object_widget_delete(object_index, index);
	}
}

// Tells whether to draw a cloth. It is not drawn in the first person view of the player whose unit wears it.
// @retail 0x117100
bool cloth_is_visible(long index)
{
	bool result = true;
	long object_index = surface_record(index)->object_index;
	long root = NONE;
	while (object_index != NONE)
	{
		root = object_index;
		object_index = *(long *)(surface_object_header(object_index)->object + 0x14);
	}
	s_surface_object_header *header = surface_object_header(root);
	if (!header->inactive && g_render_view_storage.view_context.local_user != NONE && camera_get_view_type(g_render_view_storage.view_context.local_user) == 0)
	{
		byte *object = header->object;
		if (player_get_index(g_render_view_storage.view_context.local_user) == *(long *)(object + 0x13c))
			result = false;
	}
	return result;
}

// Pairs the markers of the object, at most six and sorted along an axis, with vertices spread evenly over the
// first column of the cloth. False if the object has no such marker. The original gives only the first four
// markers their own index, so a fifth or sixth one is taken for the first.
// @retail 0x1171a0
bool cloth_choose_attachments(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_object_marker markers[6];
	long order[6] = {0, 1, 2, 3};
	long marker_name = definition->marker_name;
	long object_index = record->object_index;
	record->attachment_count = object_find_markers(object_index, marker_name, markers, 6, false);
	long axis = 2;
	if (definition->flags & 2) axis = 0;
	for (long i = 0; i < record->attachment_count; ++i)
	{
		for (long j = i + 1; j < record->attachment_count; ++j)
		{
			if (markers[i].matrix.position.n[axis] > markers[j].matrix.position.n[axis])
			{
				s_object_marker temporary = markers[i]; markers[i] = markers[j]; markers[j] = temporary;
				long swap = order[i]; order[i] = order[j]; order[j] = swap;
			}
		}
	}
	if (record->attachment_count > 0)
	{
		real step = (real)definition->rows / (real)record->attachment_count;
		for (long i = 0; i < record->attachment_count; ++i)
		{
			s_surface_attachment *attachment = &record->attachments[i];
			long vertex;
			if (i == 0) vertex = 0;
			else if (i == record->attachment_count - 1) vertex = (definition->rows - 1) * definition->columns;
			else vertex = (long)(ceil(i * step) * definition->columns);
			attachment->marker = (short)order[i];
			attachment->vertex = (short)vertex;
		}
	}
	return record->attachment_count > 0;
}

// Puts the rest shape of a new cloth at its object and lets it settle for five steps. False without a marker.
// @retail 0x1173e0
bool cloth_place_on_object(long object_index, long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	bool result = cloth_choose_attachments(index);
	if (result)
	{
		byte *object = surface_object_header(object_index)->object;
		point3f origin = *(point3f *)(object + 0x30);
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			point3f *source = &definition->vertices[i].position;
			s_surface_vertex *vertex = &record->vertices[i];
			vertex->position.x = source->x + origin.x;
			vertex->position.y = source->y + origin.y;
			vertex->position.z = source->z + origin.z;
			record->pinned[i >> 5] &= ~(1 << (i & 31));
		}
		for (long iteration = 0; iteration < 5; ++iteration) cloth_solve_links(index);
	}
	return result;
}

// Computes the normal of each vertex of a cloth from the triangles around it. The normals of the last tick
// are not cleared first, so they still count a little.
// @retail 0x117510
void cloth_update_normals(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	for (long i = 0; i < definition->triangle_index_count; i += 3)
	{
		short a_index = definition->triangle_indices[i];
		short b_index = definition->triangle_indices[i+1];
		short c_index = definition->triangle_indices[i+2];
		s_surface_vertex *a = &record->vertices[a_index];
		s_surface_vertex *b = &record->vertices[b_index];
		s_surface_vertex *c = &record->vertices[c_index];
		vector3f v, u, normal;
		vector3d_from_points3d(&a->position, &b->position, &v);
		vector3d_from_points3d(&a->position, &c->position, &u);
		cross3f(&v, &u, &normal);
		real length = normalize3d(&normal);   // not used, but needed to match the original's code
		vector3f_add(&a->normal, &normal, &a->normal);
		vector3f_add(&b->normal, &normal, &b->normal);
		vector3f_add(&c->normal, &normal, &c->normal);
	}
	for (long i = 0; i < definition->vertex_count; ++i)
		if (normalize3d(&record->vertices[i].normal) == 0.0f) record->vertices[i].normal = *g_real_math_forward3d;
}

// Pulls the linked vertices of a cloth toward their rest distance, in 1 to 15 passes, more at a higher speed
// of the object. Both vertices of a link move, or twice as far the one that is not pinned. The length comes
// from halving the bits of its square, a rough square root. A correction of more than 2 units means that the
// cloth is out of control: it goes back to its rest shape and the pass does not count.
// @retail 0x117790
void __stdcall cloth_solve_links(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	cloth_follow_object(index);
	long iterations = (long)((real)definition->iterations + record->speed * 3.0f);
	if (iterations < 1) iterations = 1;
	else if (iterations > 15) iterations = 15;
	for (long iteration = 0; iteration < iterations; ++iteration)
	{
		for (long i = 0; i < definition->link_count; ++i)
		{
			s_surface_link *link = &definition->links[i];
			short first_index = link->a;
			short second_index = link->b;
			point3f *a = &record->vertices[first_index].position;
			point3f *b = &record->vertices[second_index].position;
			real rest_squared = link->length*link->length;
			vector3f delta;
			vector3d_from_points3d(a, b, &delta);
			real delta_i = delta.i, delta_j = delta.j;
			real squared = dot3f(&delta, &delta);
			long bits = (*(long *)&squared >> 1) + 0x1fc00000;
			real length = *(real *)&bits;
			if (length < 0.0001f) length = 0.0001f;
			real inverse = 1.0f / length;
			vector3f direction = { delta_i*inverse, delta_j*inverse, delta.k*inverse };
			length = (rest_squared / (length*length + rest_squared) - 0.5f) * length;
			vector3f_scale(&direction, length, &direction);
			if (!bit_vector_test(record->pinned, link->a))
			{
				vector3f_add_scaled((vector3f *)a, &direction, -1.0f, (vector3f *)a);
				if (bit_vector_test(record->pinned, link->b)) vector3f_add_scaled((vector3f *)a, &direction, -1.0f, (vector3f *)a);
			}
			if (!bit_vector_test(record->pinned, link->b))
			{
				vector3f_add((vector3f *)b, &direction, (vector3f *)b);
				if (bit_vector_test(record->pinned, link->a)) vector3f_add((vector3f *)b, &direction, (vector3f *)b);
			}
			if (fabs(length) > 2.0f) { cloth_reset_to_rest_shape(index); --iteration; }
		}
		cloth_follow_object(index);
	}
}

// Pins the attached vertices of a cloth to the markers of its object, and notes the object's place and speed.
// After a jump of more than 0.4 units the whole cloth moves along and loses its own movement.
// @retail 0x117a80
void cloth_follow_object(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	byte *object = surface_object_header(record->object_index)->object;
	point3f origin = *(point3f *)(object + 0x30);
	vector3f delta;
	vector3d_from_points3d(&origin, &record->origin, &delta);
	if (length_sq3f(&delta) > 0.1600000113248825f)
	{
		delta.i = origin.x-record->origin.x; delta.j = origin.y-record->origin.y; delta.k = origin.z-record->origin.z;
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			record->vertices[i].position.x += delta.i;
			record->vertices[i].position.y += delta.j;
			record->vertices[i].position.z += delta.k;
			record->vertices[i].previous = record->vertices[i].position;
		}
	}
	vector3f velocity;
	object_root_read_velocities(record->object_index, &velocity, NULL);
	record->origin = origin;
	record->speed = (real)sqrt(velocity.i*velocity.i + (velocity.j*velocity.j + velocity.k*velocity.k));
	for (long i = 0; i < record->attachment_count; ++i)
	{
		s_object_marker markers[6];
		long marker_name = definition->marker_name;
		long object_index = record->object_index;
		if (object_find_markers(object_index, marker_name, markers, 6, false) > 0)
		{
			s_surface_attachment *attachment = &record->attachments[i];
			record->vertices[attachment->vertex].position = markers[attachment->marker].matrix.position;
			record->pinned[attachment->vertex >> 5] |= 1 << (attachment->vertex & 31);
		}
	}
}

// Copies a unit vector and keeps it at least the given angle away from straight up or down.
// @retail 0x117c80
void vector3f_limit_steepness(vector3f const *input, vector3f *output, real angle)
{
	real limit = (real)cos(angle);
	real magnitude = (real)fabs(input->k);
	*output = *input;
	if (magnitude > limit) output->k = input->k < 0.0f ? -limit : limit;
	if (fabs(output->i) < 0.01f && fabs(output->j) < 0.01f || fabs(surface_normalize_horizontal(output)) < 0.0001f)
	{
		output->i = 1.0f; output->j = 0.0f;
	}
	surface_normalize_horizontal(output);
	real horizontal = (real)sqrt(1.0f - output->k*output->k);
	output->i *= horizontal;
	output->j *= horizontal;
}

vector3f *random_unit_vector(dword *seed, vector3f *result);
long game_time_clock_tick_count(void);

// Gives the wind on a cloth. All cloths share its direction, which turns about a random axis by up to 0.15
// radians once a frame and stays at least 20 degrees away from straight up and down, and its strength, which
// waves slowly with the time. The definition scales the result.
// The turn is written out here in a strange order to match the original's code.
// @retail 0x117dd0
void cloth_get_wind(long index, vector3f *wind)
{
	s_surface_definition *definition = surface_definition(surface_record(index));
	real time = (real)game_time_clock_tick_count() * g_game_time_globals->ticks_per_second;
	real fraction = random_next_real(&g_random_seeds->seed, NULL, 0);
	real angle = fraction * (real)cos(time * 0.005f) * (real)cos(time * 0.005f) * 0.15f;
	if (!g_cloth_wind_direction_initialized)
	{
		g_cloth_wind_direction = g_random_unit_vector_table[random_index(&g_random_seeds->seed, 1026)];
		if (!(fabs(vector3f_normalize_get_length(&g_cloth_wind_direction)) < 0.0001f)) g_cloth_wind_direction_initialized = true;
	}
	if ((long)g_render_frame_number > g_cloth_wind_last_frame)
	{
		vector3f axis;
		vector3f const *unit = random_unit_vector(&g_random_seeds->seed, &axis);
		real cross_i = g_cloth_wind_direction.j * unit->k - g_cloth_wind_direction.k * unit->j;
		real dot = dot3f(&g_cloth_wind_direction, &axis);
		real cross_j = g_cloth_wind_direction.k * axis.i;
		real cross_k = g_cloth_wind_direction.i * unit->j;
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);
		real projection = dot * (1.0f - cosine);
		cross_j -= g_cloth_wind_direction.i * unit->k;
		cross_k -= g_cloth_wind_direction.j * axis.i;
		g_cloth_wind_direction.i = g_cloth_wind_direction.i * cosine + projection * axis.i - cross_i * sine;
		g_cloth_wind_direction.j = g_cloth_wind_direction.j * cosine + projection * unit->j - cross_j * sine;
		g_cloth_wind_direction.k = g_cloth_wind_direction.k * cosine + projection * unit->k - cross_k * sine;
		vector3f_limit_steepness(&g_cloth_wind_direction, &g_cloth_wind_direction, 0.34906584f);
		/* Read this way to match the original's code. */
		g_cloth_wind_last_frame = *(dword const *)&g_render_frame_number;
	}
	real wave = (real)((cos((real)(time * 0.001)) * cos(time * 0.0006f) + (real)sin((real)(time * 0.005))) * cos(time * 0.0001f)) * 0.01f;
	g_cloth_wind_strength += wave * 0.3f;
	if (g_cloth_wind_strength < -0.1f) g_cloth_wind_strength = -0.1f;
	else if (g_cloth_wind_strength > 0.1f) g_cloth_wind_strength = 0.1f;
	double strength = (fabs(g_cloth_wind_strength) + 0.0075f) * definition->wind_scale * 0.08000000566244125f;
	wind->i = (real)(g_cloth_wind_direction.i * strength); wind->j = (real)(g_cloth_wind_direction.j * strength); wind->k = (real)(g_cloth_wind_direction.k * strength);
}

// Moves the loose vertices of a cloth by their own speed, less the damping, by gravity and by the wind.
// tangent_drag takes away that share of the wind that blows along the surface. At an object speed of at least
// 1.5 the vertices lose their own movement, so only the links pull the cloth along.
// @retail 0x118140
void cloth_move_vertices(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_surface_vertex *vertex;
	vector3f wind;
	cloth_get_wind(index, &wind);
	if (record->speed < 1.5f)
	{
		vector3f acceleration = *g_real_math_zero_vector3d;
		real gravity = definition->gravity * -3.2086613178253174f;
		real current_weight = 2.0f - definition->damping;
		real previous_weight = 1.0f - definition->damping;
		acceleration.k += gravity / (real)g_game_time_globals->ticks_per_second * 0.03125f;
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			vector3f force = wind;
			if (!bit_vector_test(record->pinned, i))
			{
				vertex = &record->vertices[i];
				point3f position = vertex->position;
				point3f previous = vertex->previous;
				position.x *= current_weight; position.y *= current_weight; position.z *= current_weight;
				previous.x *= previous_weight; previous.y *= previous_weight; previous.z *= previous_weight;
				position.x = position.x - previous.x; position.y = position.y - previous.y; position.z = position.z - previous.z;
				position.x = acceleration.i + position.x; position.y = acceleration.j + position.y; position.z = acceleration.k + position.z;
				real dot = vertex->normal.j*force.j + vertex->normal.k*force.k + vertex->normal.i*force.i;
				vector3f projected;
				projected.i = vertex->normal.i*dot; projected.k = vertex->normal.k*dot; projected.j = vertex->normal.j*dot;
				vector3f tangent;
				vector3d_from_points3d((point3f *)&projected, (point3f *)&force, &tangent);
				vector3f_scale(&tangent, definition->tangent_drag, &tangent);
				vector3d_from_points3d((point3f *)&tangent, (point3f *)&force, &force);
				vector3f_add((vector3f *)&position, &force, (vector3f *)&position);
				vertex->previous = vertex->position;
				vertex->position = position;
			}
		}
	}
	else for (long i = 0; i < definition->vertex_count; ++i)
	{
		vertex = &record->vertices[i];
		vertex->previous = vertex->position;
	}
}

// Puts a cloth back into its rest shape and attaches it to its object again.
// @retail 0x118430
void __stdcall cloth_reset_to_rest_shape(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	for (long i = 0; i < definition->vertex_count; ++i)
	{
		s_surface_vertex *vertex = &record->vertices[i];
		point3f *source = &definition->vertices[i].position;
		vertex->position = *source;
		vertex->previous = *source;
		vertex->normal = *g_real_math_left3d;
	}
	record->origin = *g_real_math_origin3d;
	cloth_follow_object(index);
}

#include "flexible_surface_calls.h"
#include "shader_cache.h"
extern s_record_pool *g_object_lighting_cache_pool;
long __stdcall object_cached_state_acquire(long);
void texture_stages_apply();
byte *g_render_globals_definition;

/* c_particle_tag_interface (effects.h), of which only particle_get_material_parameters is used here. It gives
   for a particle what the tag of another material points to at +0x24. */
class c_surface_reference_view
{
public:
 virtual void slot0() = 0; virtual void slot1() = 0;
 virtual void slot2() = 0; virtual void slot3() = 0;
 virtual void slot4() = 0; virtual void slot5() = 0;
 virtual void slot6() = 0; virtual void slot7() = 0;
 virtual void slot8() = 0; virtual void slot9() = 0;
 virtual byte *reference() = 0;
};

static inline byte *surface_tag(long index) { return g_tag_instances[index & 0xffff].bytes; }
static inline byte *surface_pointer(byte *base, long offset) { return *(byte **)(base + offset); }

// Draws both sides of a cloth with one pass of its material, the back with the normals turned around. A cloth
// without a material uses the default one of the globals. The two tag groups tested are those of the
// particles.
// @retail 0x116b00
void __stdcall cloth_draw_pass(long tag_index, long unused, long group, long variant, long pass, long index, void *context)
{
	if (!cloth_is_visible(index)) return;
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	long object_index = record->object_index;
	void *lighting = NULL;
	long lighting_index = object_cached_state_acquire(object_index);
	if (lighting_index != NONE)
		lighting = g_object_lighting_cache_pool->data + (lighting_index & 0xffff)*0x100 + 0x44;
	shader_inputs_set_context(lighting);
	vertex_compression_set_constants(0, 0);
	material_pass_select(tag_index, group, ((byte *)context)[4], variant, pass);
	long material_index = tag_index == NONE ? *(long *)(g_render_globals_definition + 0xd0) : tag_index;
	byte *reference;
	dword kind = *(dword *)&g_tag_instances[(short)material_index];
	if (kind == 0x5052544d || kind == 0x70727433)
	{
		c_particle_tag_interface *provider = particle_get_tag_interface(material_index);
		reference = ((c_surface_reference_view *)provider)->reference();
	}
	else reference = surface_pointer(surface_tag(material_index), 0x24);
	byte *groups = surface_pointer(surface_tag(*(long *)reference), 0x5c);
	long group_offset = *(word *)(surface_pointer(groups, 4) + group*10) & 0x1ff;
	long variant_offset = *(word *)(surface_pointer(groups, 0xc) + (group_offset+variant)*2) & 0x1ff;
	long shader_index = *(long *)(surface_pointer(groups, 0x14) + (variant_offset+pass)*10 + 4);
	byte *shader = surface_pointer(surface_pointer(surface_tag(shader_index), 0x20), 4);
	byte *attributes = surface_pointer(surface_tag(*(long *)(shader + 0x100)), 8);
	long normal = vertex_input_index(attributes, 4);
	long tangent = vertex_input_index(attributes, 5);
	long binormal = vertex_input_index(attributes, 6);
	long uv = vertex_input_index(attributes, 3);
	DWORD old_cull;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &old_cull);
	select_immediate_descriptor(59);
	vertex_shader_apply(g_shader_storage.binding_cache);
	texture_stages_apply();
	for (long side = 0; side < 2; ++side)
	{
		real sign = (real)(side == 0 ? 1 : -1);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, side == 0 ? D3DCULL_CCW : D3DCULL_CW);
		if (tangent != NONE) D3DDevice_SetVertexData4f(tangent, g_real_math_left3d->i*sign, g_real_math_left3d->j*sign, g_real_math_left3d->k*sign, 1.0f);
		if (binormal != NONE) D3DDevice_SetVertexData4f(binormal, g_real_math_forward3d->i, g_real_math_forward3d->j, g_real_math_forward3d->k, 1.0f);
		D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
		for (long i = 0; i < definition->strip_index_count; ++i)
		{
			short vertex_index = definition->strip_indices[i];
			s_surface_rest_vertex *rest = &definition->vertices[vertex_index];
			s_surface_vertex *vertex = &record->vertices[vertex_index];
			if (normal != NONE) D3DDevice_SetVertexData4f(normal, vertex->normal.i*sign, vertex->normal.j*sign, vertex->normal.k*sign, 1.0f);
			if (uv != NONE) D3DDevice_SetVertexData2f(uv, rest->u, rest->v);
			D3DDevice_SetVertexData4f(0, vertex->position.x, vertex->position.y, vertex->position.z, 1.0f);
		}
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_CULLMODE, old_cull);
}

// Draws each transparent layer of the material of a cloth.
// @retail 0x117060
void __stdcall cloth_draw_transparent_layers(void *submission)
{
	material_draw_transparent_layers(submission, render_queue_fill_surface_record, cloth_draw_pass);
}

s_shader_storage g_shader_storage;
