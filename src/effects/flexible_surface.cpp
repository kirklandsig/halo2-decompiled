// @flags /O2 /arch:SSE /Gr
// Cloths are object widgets that hang from markers and move with the object, pulled by gravity and the wind.
// Start at cloths_update for the simulation and cloth_draw_transparent_layers for drawing.
// cloth_pool.cpp has their pool. Object lighting also uses vector3f_limit_steepness
// to keep a direction away from vertical.

#include "square_root_estimate.h"
#include "tag_groups.h"
#include "tag_links.h"
#include "shader_cache_block.h"
#include "render_globals_definition.h"
#include "unit_record.h"
#include "view_context_storage.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "object_markers.h"
#include "effects.h"
#include "vector_products.h"
#include "object_datum.h"
#include "object_kinds.h"
#include "normalize3d.h"
#include "bit_vector.h"
#include "vertex_inputs.h"
#include <math.h>
#include <xtl.h>

#include "flexible_surface.h"
#include "shader_pass_parameters.h"
#include "render_device.h"
#include "record_pool.h"
#include "object_queries.h"
#include "vector_magnitudes.h"
#include "camera_modes.h"
#include "local_player_lookup.h"
#include "object_widgets.h"
#include "object_render_cache.h"
#include "game_time.h"
#include "random_numbers.h"
#include "material_surface_passes.h"
#include "shader_cache.h"
#include "shader_pass_records.h"
#include "geometry_materials.h"
#include "particle_tag_interface.h"
#include "layout_checks.h"

enum
{
	k_cloth_vertex_limit = 128,
	k_cloth_attachment_limit = 6,
	k_cloth_sort_markers_along_x_flag = 2,
	_axis_x = 0,
	_axis_z = 2,
	k_cloth_settling_steps = 5,
	k_triangle_vertex_count = 3,
	k_cloth_minimum_passes = 1,
	k_cloth_maximum_passes = 15,
	_cloth_vertex_format = 59,
	_cloth_front = 0,
	k_cloth_side_count = 2
};

#define k_cloth_owner_inactive_seconds 10.0f
#define k_cloth_passes_per_unit_speed 3.0f
#define k_cloth_length_epsilon 0.0001f
#define k_cloth_maximum_link_correction 2.0f
#define k_cloth_jump_distance_squared 0.16000001f
#define k_cloth_motion_speed_limit 1.5f
#define k_cloth_gravity -3.2086613f
#define k_cloth_gravity_step 0.03125f

#define k_wind_horizontal_epsilon 0.01f
#define k_wind_maximum_turn 0.15f
#define k_wind_angle_from_vertical 0.34906584f
#define k_wind_turn_rate 0.005f
#define k_wind_wave_rate 0.001
#define k_wind_wave_modulation_rate 0.0006f
#define k_wind_sine_rate 0.005
#define k_wind_envelope_rate 0.0001f
#define k_wind_wave_amplitude 0.01f
#define k_wind_response 0.3f
#define k_wind_strength_limit 0.1f
#define k_wind_base_strength 0.0075f
#define k_cloth_wind_scale 0.080000006f

// The change from previous to position supplies the vertex motion for the next step.
struct s_surface_vertex
{
	point3f position;
	point3f previous;
	vector3f normal;
};

struct s_surface_attachment
{
	short vertex;
	short marker;
	short unknown04;
};

// origin is the owner's last bounds center. speed is the linear speed of its root object.
// A pinned vertex follows its marker when found and stays pinned when missing.
struct s_surface_record
{
	short salt, unknown02;
	long tag_index, object_index;
	real unknown0c;  /* Zeroed on creation and before each update, never read. */
	point3f origin;
	real speed;
	s_surface_vertex vertices[k_cloth_vertex_limit];
	dword pinned[k_cloth_vertex_limit / k_bit_vector_dword_bits];
	s_surface_attachment attachments[k_cloth_attachment_limit];
	short attachment_count, unknown1256;
};
CHECK_SIZE(s_surface_record, 0x1258);

struct s_surface_rest_vertex
{
	point3f position;
	real u, v;
};

// Each solver pass moves the free ends of a link toward its target length.
struct s_surface_link
{
	long unknown00;
	long first_vertex : 16;
	long second_vertex : 16;
	real length;
	long unknown0c;
};

struct s_surface_definition
{
	word flags, unknown02;
	long marker_name;
	byte unknown08[4];
	long material_index;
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
CHECK_OFFSET(s_surface_definition, material_index, 0xc);
CHECK_OFFSET(s_surface_definition, vertices, 0x50);
CHECK_SIZE(s_surface_link, 0x10);

// Returns the cloth at a caller-supplied live index. Its tag holds the rest shape and material.
static inline s_surface_record *surface_record(long index)
{
	return (s_surface_record *)(g_cloths->data + (index & k_record_pool_index_mask) * (long)sizeof(s_surface_record));
}

// Returns the cloth tag that all instances of this cloth share.
static inline s_surface_definition *surface_definition(s_surface_record *record)
{
	return (s_surface_definition *)g_tag_instances[record->tag_index & k_tag_index_mask].bytes;
}

// Returns the header of the cloth owner or one of its parents.
static inline s_object_header_datum *surface_object_header(long index)
{
	return (s_object_header_datum *)(g_object_headers->data + (index & k_object_pool_index_mask) * (long)sizeof(s_object_header_datum));
}

// Scales the horizontal part of a vector to length 1 and returns its old length, or 0 if it is almost zero.
static inline real surface_normalize_horizontal(vector3f *vector)
{
	real length = (real)sqrt(vector->i * vector->i + vector->j * vector->j);
	if (!(fabs(length) < k_cloth_length_epsilon))
	{
		real inverse = 1.0f / length;
		vector->i *= inverse;
		vector->j *= inverse;
	}
	else
		length = 0.0f;
	return length;
}

long g_cloth_wind_last_frame;
bool g_cloth_wind_direction_initialized;
real g_cloth_wind_strength;
vector3f g_cloth_wind_direction;

bool cloth_place_on_object(long, long);
void cloth_update_normals(long);
void __stdcall cloth_solve_links(long);
void cloth_follow_object(long);
void cloth_move_vertices(long);
void __stdcall cloth_reset_to_rest_shape(long);
void cloth_delete_if_owner_dead(long);

// Advances each cloth by one step regardless of elapsed time, then checks whether to delete it.
// @retail 0x1168a0
void __stdcall cloths_update(real elapsed)
{
	long index = data_datum_index(g_cloths, record_pool_get_next_used_index(g_cloths, 0));
	while (index != NONE)
	{
		long slot = index & k_record_pool_index_mask;
		// Keep the reference to the pointer for the original compiler.
		s_surface_record *const &record = surface_record(index);
		record->unknown0c = 0.0f;
		cloth_solve_links(index);
		cloth_move_vertices(index);
		cloth_update_normals(index);
		cloth_delete_if_owner_dead(index);
		// The cloth loop includes the unreachable restart at slot zero for NONE to match the original's code.
		long next = index == NONE ? 0 : slot + 1;
		index = data_datum_index(g_cloths, data_find_index(g_cloths, next));
	}
}

// Creates a cloth and returns its index or NONE for a missing tag, object, pool slot or attachment.
// An empty (zero) marker name in the cloth tag still works. The cloth then hangs from the object's first node.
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
			record->unknown0c = 0.0f;
			if (!cloth_place_on_object(object_index, result))
			{
				record_pool_release(g_cloths, result);
				result = NONE;
			}
		}
	}
	return result;
}

// Deletes the cloth if its owner is a dead biped that has been inactive for over ten seconds.
// The call removes the owner's first widget (an attached antenna, cloth or liquid) with this handle.
// Each widget type has its own pool, so a widget of another type can have the same handle and go instead.
// @retail 0x117080
void cloth_delete_if_owner_dead(long index)
{
	long object_index = surface_record(index)->object_index;
	if (object_index != NONE)
	{
		s_object_header_datum *header = surface_object_header(object_index);
		s_object_common_datum *object = header->object;
		if (header->type == _object_kind_biped && TEST_FIELD_BIT(object->body_depleted) &&
			(real)(g_game_time_globals->game_time - object->last_active_time) * g_game_time_globals->seconds_per_tick >
				k_cloth_owner_inactive_seconds)
			object_widget_delete(object_index, index);
	}
}

// Returns true if the cloth should appear in this view. First person hides it when the
// root biped's player index matches the local user's, even if both are NONE.
// @retail 0x117100
bool cloth_is_visible(long index)
{
	bool result = true;
	long object_index = surface_record(index)->object_index;
	long root = NONE;
	while (object_index != NONE)
	{
		root = object_index;
		object_index = surface_object_header(object_index)->object->parent_index;
	}
	s_object_header_datum *header = surface_object_header(root);
	if (header->type == _object_kind_biped && g_render_view_storage.view_context.local_user != NONE &&
		camera_get_view_type(g_render_view_storage.view_context.local_user) == _camera_view_first_person)
	{
		// The root is a biped, so its header points to a unit record.
		s_unit_record *unit = ((s_unit_header *)header)->unit;
		if (player_get_index(g_render_view_storage.view_context.local_user) == unit->controlling_player)
			result = false;
	}
	return result;
}

// Sorts up to six markers along X or Z, pairs them with first-column vertices and returns true if it finds any.
// The order array tracks original marker indices. Its last two entries start at zero,
// so pins for the fifth and sixth original markers follow the first original marker.
// @retail 0x1171a0
bool cloth_choose_attachments(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_object_marker markers[k_cloth_attachment_limit];
	long order[k_cloth_attachment_limit] = {0, 1, 2, 3};
	long marker_name = definition->marker_name;
	long object_index = record->object_index;
	record->attachment_count = object_find_markers(object_index, marker_name, markers, k_cloth_attachment_limit, false);
	long axis = _axis_z;
	if (definition->flags & k_cloth_sort_markers_along_x_flag)
		axis = _axis_x;
	for (long i = 0; i < record->attachment_count; ++i)
	{
		for (long j = i + 1; j < record->attachment_count; ++j)
		{
			if (markers[i].matrix.position.n[axis] > markers[j].matrix.position.n[axis])
			{
				s_object_marker saved_marker = markers[i];
				markers[i] = markers[j];
				markers[j] = saved_marker;
				long saved_index = order[i];
				order[i] = order[j];
				order[j] = saved_index;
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
			if (i == 0)
				vertex = 0;
			else if (i == record->attachment_count - 1)
				vertex = (definition->rows - 1) * definition->columns;
			else
				vertex = (long)(ceil(i * step) * definition->columns);
			attachment->marker = (short)order[i];
			attachment->vertex = (short)vertex;
		}
	}
	return record->attachment_count > 0;
}

// Places the rest shape at the object's bounds center and settles it with five calls to the link solver.
// Returns false and places nothing if the cloth finds no attachment.
// The first solver call adds the center again if it is over 0.4 units from the world origin, because the
// stored origin of a new cloth is still zero.
// @retail 0x1173e0
bool cloth_place_on_object(long object_index, long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	bool result = cloth_choose_attachments(index);
	if (result)
	{
		s_object_common_datum *object = surface_object_header(object_index)->object;
		point3f origin = object->bounds_center;
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			point3f *source = &definition->vertices[i].position;
			s_surface_vertex *vertex = &record->vertices[i];
			vertex->position.x = source->x + origin.x;
			vertex->position.y = source->y + origin.y;
			vertex->position.z = source->z + origin.z;
			record->pinned[i >> k_bit_vector_dword_shift] &= ~(1 << (i & k_bit_vector_dword_mask));
		}
		for (long iteration = 0; iteration < k_cloth_settling_steps; ++iteration)
			cloth_solve_links(index);
	}
	return result;
}

// Adds adjacent triangle normals to each stored vertex normal and normalizes the sum.
// Stored normals start at zero and reset to left. A sum too short to normalize gives forward.
// @retail 0x117510
void cloth_update_normals(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	for (long i = 0; i < definition->triangle_index_count; i += k_triangle_vertex_count)
	{
		short a_index = definition->triangle_indices[i];
		short b_index = definition->triangle_indices[i + 1];
		short c_index = definition->triangle_indices[i + 2];
		s_surface_vertex *first = &record->vertices[a_index];
		s_surface_vertex *second = &record->vertices[b_index];
		s_surface_vertex *third = &record->vertices[c_index];
		vector3f edge_ab, edge_ac, normal;
		vector3d_from_points3d(&first->position, &second->position, &edge_ab);
		vector3d_from_points3d(&first->position, &third->position, &edge_ac);
		cross3f(&edge_ab, &edge_ac, &normal);
		real length = normalize3d(&normal);   // Keep the unused return value, to match the original's code.
		vector3f_add(&first->normal, &normal, &first->normal);
		vector3f_add(&second->normal, &normal, &second->normal);
		vector3f_add(&third->normal, &normal, &third->normal);
	}
	for (long i = 0; i < definition->vertex_count; ++i)
		if (normalize3d(&record->vertices[i].normal) == 0.0f)
			record->vertices[i].normal = *g_real_math_forward3d;
}

// Adjusts free vertices toward the links' target lengths. The initial pass count is the tag's iterations plus
// three times the root speed, without the fraction and limited to 1 to 15.
// A pinned partner doubles the correction. If the absolute correction calculated from the estimated
// link length exceeds 2 units before doubling, the solver resets the cloth and adds a pass.
// It tests this even for two pinned endpoints.
// @retail 0x117790
void __stdcall cloth_solve_links(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	cloth_follow_object(index);
	long iterations = (long)((real)definition->iterations + record->speed * k_cloth_passes_per_unit_speed);
	if (iterations < k_cloth_minimum_passes)
		iterations = k_cloth_minimum_passes;
	else if (iterations > k_cloth_maximum_passes)
		iterations = k_cloth_maximum_passes;
	for (long iteration = 0; iteration < iterations; ++iteration)
	{
		for (long i = 0; i < definition->link_count; ++i)
		{
			s_surface_link *link = &definition->links[i];
			short first_index = link->first_vertex;
			short second_index = link->second_vertex;
			point3f *first = &record->vertices[first_index].position;
			point3f *second = &record->vertices[second_index].position;
			real rest_squared = link->length * link->length;
			vector3f delta;
			vector3d_from_points3d(first, second, &delta);
			real delta_i = delta.i, delta_j = delta.j;
			real length_squared = dot3f(&delta, &delta);

			// Shifting the bits and adjusting the exponent approximates the square root.
			long length_bits = (*(long *)&length_squared >> 1) + k_square_root_exponent_bias;
			real length = *(real *)&length_bits;
			if (length < k_cloth_length_epsilon)
				length = k_cloth_length_epsilon;
			real inverse = 1.0f / length;
			vector3f direction = { delta_i * inverse, delta_j * inverse, delta.k * inverse };
			// length now gives the correction per free endpoint, negative when the estimated length exceeds the target.
			length = (rest_squared / (length * length + rest_squared) - 0.5f) * length;
			vector3f_scale(&direction, length, &direction);

			// If only one endpoint is free, it takes the whole correction.
			// The vector helpers treat vertex positions as offsets from the world origin.
			if (!bit_vector_test(record->pinned, link->first_vertex))
			{
				vector3f_add_scaled((vector3f *)first, &direction, -1.0f, (vector3f *)first);
				if (bit_vector_test(record->pinned, link->second_vertex))
					vector3f_add_scaled((vector3f *)first, &direction, -1.0f, (vector3f *)first);
			}
			if (!bit_vector_test(record->pinned, link->second_vertex))
			{
				vector3f_add((vector3f *)second, &direction, (vector3f *)second);
				if (bit_vector_test(record->pinned, link->first_vertex))
					vector3f_add((vector3f *)second, &direction, (vector3f *)second);
			}
			if (fabs(length) > k_cloth_maximum_link_correction)
			{
				cloth_reset_to_rest_shape(index);
				--iteration;
			}
		}
		cloth_follow_object(index);
	}
}

// Updates pins from available markers and records the owner's bounds center and root speed.
// A shift over 0.4 units from the stored origin moves the whole cloth and clears its motion.
// The origin starts at zero after a reset. If no markers match, the pins keep their positions after any shift.
// If any match, the code uses every saved marker index without checking it against the new count.
// @retail 0x117a80
void cloth_follow_object(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_object_common_datum *object = surface_object_header(record->object_index)->object;
	point3f origin = object->bounds_center;
	vector3f delta;
	vector3d_from_points3d(&origin, &record->origin, &delta);
	if (length_sq3f(&delta) > k_cloth_jump_distance_squared)
	{
		delta.i = origin.x - record->origin.x;
		delta.j = origin.y - record->origin.y;
		delta.k = origin.z - record->origin.z;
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
	record->speed = (real)sqrt(velocity.i * velocity.i + (velocity.j * velocity.j + velocity.k * velocity.k));
	for (long i = 0; i < record->attachment_count; ++i)
	{
		// Each pin makes its own marker query, even when two pins use the same marker.
		s_object_marker markers[k_cloth_attachment_limit];
		long marker_name = definition->marker_name;
		long object_index = record->object_index;
		if (object_find_markers(object_index, marker_name, markers, k_cloth_attachment_limit, false) > 0)
		{
			s_surface_attachment *attachment = &record->attachments[i];
			record->vertices[attachment->vertex].position = markers[attachment->marker].matrix.position;
			record->pinned[attachment->vertex >> k_bit_vector_dword_shift] |= 1 << (attachment->vertex & k_bit_vector_dword_mask);
		}
	}
}

// Copies a unit vector and keeps it at least angle radians from vertical for angles from 0 to pi/2.
// A negative cosine reverses the vertical component's sign.
// The heading defaults to positive X if both horizontal magnitudes are below 0.01.
// @retail 0x117c80
void vector3f_limit_steepness(vector3f const *input, vector3f *output, real angle)
{
	real limit = (real)cos(angle);
	real magnitude = (real)fabs(input->k);
	*output = *input;
	if (magnitude > limit)
		output->k = input->k < 0.0f ? -limit : limit;
	if (fabs(output->i) < k_wind_horizontal_epsilon && fabs(output->j) < k_wind_horizontal_epsilon ||
		fabs(surface_normalize_horizontal(output)) < k_cloth_length_epsilon)
	{
		output->i = 1.0f;
		output->j = 0.0f;
	}
	// Repeat the normalization even when the first one succeeds to match the original's code.
	surface_normalize_horizontal(output);
	real horizontal = (real)sqrt(1.0f - output->k * output->k);
	output->i *= horizontal;
	output->j *= horizontal;
}

// Computes the wind that acts on this cloth. The shared wind direction turns about a random axis at most
// once per render frame and stays away from vertical after each turn. Each call adjusts the shared strength
// with a time wave and scales the result for this cloth.
// @retail 0x117dd0
void cloth_get_wind(long index, vector3f *wind)
{
	s_surface_definition *definition = surface_definition(surface_record(index));
	real scaled_ticks = (real)game_time_clock_tick_count() * g_game_time_globals->ticks_per_second;
	real fraction = random_next_real(&g_random_seeds->local_seed, NULL, 0);
	real angle = fraction * (real)cos(scaled_ticks * k_wind_turn_rate) * (real)cos(scaled_ticks * k_wind_turn_rate) * k_wind_maximum_turn;
	if (!g_cloth_wind_direction_initialized)
	{
		g_cloth_wind_direction = g_random_unit_vector_table[random_index(&g_random_seeds->local_seed, k_random_unit_vector_count)];
		if (!(fabs(vector3f_normalize_get_length(&g_cloth_wind_direction)) < k_cloth_length_epsilon))
			g_cloth_wind_direction_initialized = true;
	}
	if ((long)g_render_frame_number > g_cloth_wind_last_frame)
	{
		vector3f axis;
		vector3f const *unit = random_unit_vector(&g_random_seeds->local_seed, &axis);
		// Rotate the wind about axis. unit points to that same vector. The order of the rotation terms matches the
		// original's code.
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
		vector3f_limit_steepness(&g_cloth_wind_direction, &g_cloth_wind_direction, k_wind_angle_from_vertical);
		/* Read this way to match the original's code. */
		g_cloth_wind_last_frame = *(dword const *)&g_render_frame_number;
	}

	// Each cloth adds the wave to the shared strength, even within the same frame.
	real wave = (real)((cos((real)(scaled_ticks * k_wind_wave_rate)) * cos(scaled_ticks * k_wind_wave_modulation_rate) +
		(real)sin((real)(scaled_ticks * k_wind_sine_rate))) * cos(scaled_ticks * k_wind_envelope_rate)) * k_wind_wave_amplitude;
	g_cloth_wind_strength += wave * k_wind_response;
	if (g_cloth_wind_strength < -k_wind_strength_limit)
		g_cloth_wind_strength = -k_wind_strength_limit;
	else if (g_cloth_wind_strength > k_wind_strength_limit)
		g_cloth_wind_strength = k_wind_strength_limit;
	double strength = (fabs(g_cloth_wind_strength) + k_wind_base_strength) * definition->wind_scale * k_cloth_wind_scale;
	wind->i = (real)(g_cloth_wind_direction.i * strength);
	wind->j = (real)(g_cloth_wind_direction.j * strength);
	wind->k = (real)(g_cloth_wind_direction.k * strength);
}

// Moves the loose vertices by their damped motion, gravity and wind.
// At a root speed of 1.5 world units per second or more, this step clears vertex motion
// and skips gravity and wind forces. It still updates the shared wind.
// @retail 0x118140
void cloth_move_vertices(long index)
{
	s_surface_record *record = surface_record(index);
	s_surface_definition *definition = surface_definition(record);
	s_surface_vertex *vertex;
	vector3f wind;
	cloth_get_wind(index, &wind);
	if (record->speed < k_cloth_motion_speed_limit)
	{
		vector3f acceleration = *g_real_math_zero_vector3d;
		real gravity = definition->gravity * k_cloth_gravity;
		real current_weight = 2.0f - definition->damping;
		real previous_weight = 1.0f - definition->damping;
		acceleration.k += gravity / (real)g_game_time_globals->ticks_per_second * k_cloth_gravity_step;
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			vector3f force = wind;
			if (!bit_vector_test(record->pinned, i))
			{
				vertex = &record->vertices[i];

				// Carry forward the damped motion and apply gravity.
				point3f position = vertex->position;
				point3f previous = vertex->previous;
				position.x *= current_weight;
				position.y *= current_weight;
				position.z *= current_weight;
				previous.x *= previous_weight;
				previous.y *= previous_weight;
				previous.z *= previous_weight;
				position.x = position.x - previous.x;
				position.y = position.y - previous.y;
				position.z = position.z - previous.z;
				position.x = acceleration.i + position.x;
				position.y = acceleration.j + position.y;
				position.z = acceleration.k + position.z;

				// Remove the tangent_drag fraction of wind along the cloth, or of all wind if the normal is zero.
				real dot = vertex->normal.j * force.j + vertex->normal.k * force.k + vertex->normal.i * force.i;
				vector3f projected;
				projected.i = vertex->normal.i * dot;
				projected.k = vertex->normal.k * dot;
				projected.j = vertex->normal.j * dot;
				vector3f tangent;
				vector3d_from_points3d(&projected.xyz, &force.xyz, &tangent);
				vector3f_scale(&tangent, definition->tangent_drag, &tangent);
				vector3d_from_points3d(&tangent.xyz, &force.xyz, &force);
				vector3f_add((vector3f *)&position, &force, (vector3f *)&position);
				vertex->previous = vertex->position;
				vertex->position = position;
			}
		}
	}
	else
	{
		for (long i = 0; i < definition->vertex_count; ++i)
		{
			vertex = &record->vertices[i];
			vertex->previous = vertex->position;
		}
	}
}

// Restores the rest positions, clears motion and points the normals left.
// Keeps the pins and follows the owner from an initial origin of zero.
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

// The map's render globals. The whole renderer shares them, not only the cloths. render_map_begin sets the pointer.
byte *g_render_globals_definition;

// Returns the tag bytes for a material, template, pass or shader in the cloth draw.
static inline byte *surface_tag(long index)
{
	return g_tag_instances[index & k_tag_index_mask].bytes;
}

// Draws both sides of visible cloth in one material pass.
// Even the default material needs a valid tag for program lookup.
// @retail 0x116b00
void __stdcall cloth_draw_pass(long tag_index, long unused, long group, long stage, long pass,
	long cloth_index, void *sort_record)
{
	if (!cloth_is_visible(cloth_index))
		return;

	// Use the owner's cached shader inputs if available and the sort record's variant.
	s_surface_record *record = surface_record(cloth_index);
	s_surface_definition *definition = surface_definition(record);
	long object_index = record->object_index;
	void *lighting = NULL;
	long lighting_index = object_cached_state_acquire(object_index);
	if (lighting_index != NONE)
		lighting = &OBJECT_RENDER_STATE_AT(lighting_index)->inputs;
	shader_inputs_set_context(lighting);
	vertex_compression_set_constants(0, 0);
	material_pass_select(tag_index, group, ((s_sorted_draw_record_view *)sort_record)->material_variant, stage, pass);

	// Particle tags supply the same material data through their interface.
	long material_index = tag_index == NONE ? render_globals_get()->default_material.tag_index : tag_index;
	s_material_shader_data const *reference;
	dword kind = g_tag_instances[(short)material_index].group_tag;
	if (kind == _tag_code_particle_model || kind == _tag_code_particle)
	{
		c_particle_tag_interface *provider = particle_get_tag_interface(material_index);
		reference = (s_material_shader_data const *)provider->shader_reference();
	}
	else
		reference = ((s_material_shader *)surface_tag(material_index))->data;

	// Look up the inputs in the first variant even when the selected variant differs.
	s_shader_pass_tables *tables = ((s_material_shader_template *)surface_tag(reference->template_index))->tables;
	long first_stage = SHADER_RANGE_FIRST(tables->groups[group].stage_range);
	// Byte strides keep each index sum ahead of the table load.
	long first_pass = SHADER_RANGE_FIRST(*TABLE_ENTRY(word, tables->stage_ranges, first_stage + stage));
	long pass_tag = TABLE_ENTRY(s_shader_pass_entry, tables->passes, first_pass + pass)->pass_tag;
	s_shader_pass_variant *variants = ((s_shader_pass_tag *)surface_tag(pass_tag))->definition->variants;
	byte *attributes = (byte *)((s_vertex_shader_tag *)surface_tag(variants[0].vertex_shader_tag))->entries;
	long normal = vertex_input_index(attributes, _vertex_input_type_normal);
	long tangent = vertex_input_index(attributes, _vertex_input_type_tangent);
	long binormal = vertex_input_index(attributes, _vertex_input_type_binormal);
	long uv = vertex_input_index(attributes, _vertex_input_type_texture_coordinates);

	// Draw both sides of the strip. The order of a triangle's vertices on screen
	// determines which side faces the viewer. Skip counterclockwise triangles
	// on the first pass and clockwise triangles on the second.
	// The tangent and binormal use fixed left and forward vectors.
	// For the back, reverse the tangent and the normal but keep the binormal.
	DWORD old_cull;
	D3DDevice_GetRenderState(D3DRS_CULLMODE, &old_cull);
	select_immediate_descriptor(_cloth_vertex_format);
	vertex_shader_apply(g_shader_cache.binding_cache);
	texture_stages_apply();
	for (long side = 0; side < k_cloth_side_count; ++side)
	{
		real sign = (real)(side == _cloth_front ? 1 : -1);
		D3DDevice_SetRenderState(D3DRS_CULLMODE, side == _cloth_front ? D3DCULL_CCW : D3DCULL_CW);
		if (tangent != NONE)
			D3DDevice_SetVertexData4f(tangent, g_real_math_left3d->i * sign, g_real_math_left3d->j * sign,
				g_real_math_left3d->k * sign, 1.0f);
		if (binormal != NONE)
			D3DDevice_SetVertexData4f(binormal, g_real_math_forward3d->i, g_real_math_forward3d->j,
				g_real_math_forward3d->k, 1.0f);
		D3DDevice_Begin(D3DPT_TRIANGLESTRIP);
		for (long i = 0; i < definition->strip_index_count; ++i)
		{
			short vertex_index = definition->strip_indices[i];
			s_surface_rest_vertex *rest = &definition->vertices[vertex_index];
			s_surface_vertex *vertex = &record->vertices[vertex_index];
			if (normal != NONE)
				D3DDevice_SetVertexData4f(normal, vertex->normal.i * sign, vertex->normal.j * sign,
					vertex->normal.k * sign, 1.0f);
			if (uv != NONE)
				D3DDevice_SetVertexData2f(uv, rest->u, rest->v);
			D3DDevice_SetVertexData4f(k_vertex_attribute_position, vertex->position.x, vertex->position.y,
				vertex->position.z, 1.0f);
		}
		D3DDevice_End();
	}
	D3DDevice_SetRenderState(D3DRS_CULLMODE, old_cull);
}

// Draws visible cloth for each transparent pass with a usable variant in the first material group.
// @retail 0x117060
void __stdcall cloth_draw_transparent_layers(void *submission)
{
	material_draw_transparent_layers(submission, render_queue_fill_surface_record, cloth_draw_pass);
}

// The cache of vertex programs and streams. All draws share it, not only the cloths.
s_shader_cache_block g_shader_cache;
