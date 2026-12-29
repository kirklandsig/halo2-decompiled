// @flags /O2 /arch:SSE /Gr
// Vehicle suspension and ground forces use ray and sphere queries to find nearby surfaces.
// A physics component groups the rigid bodies of one object.
// physlib_bounded_ray_find_nearest follows one ray. physlib_component_query_ground_contacts tests all spheres of a
// vehicle at once, and c_query_batch_collector::collect, at the end, decides which of the hits count.
// physlib_components_find_closest_points compares the bodies of two components to find their closest points.

#include "physlib_floating_point.h"
#include "base_definitions.h"
#include "physlib_shape_type_names.h"
#include "globals.h"
#include "real_math_types.h"
#include "physlib_components.h"
#include "physlib_contact_queries.h"
#include "physlib_query_collector.h"
#include "matrix_transform.h"
#include "contact_shape.h"
#include "collision_flags.h"
#include "dot_product_jki.h"
#include <float.h>
#include <xmmintrin.h>
#include "physlib_bounded_ray.h"
#include "physlib_bsp_surface_shapes.h"
#include "physlib_bsp_surface_keys.h"
#include "physlib_closest_hit_collector.h"
#include "game_physlib_world.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "physlib_contact_properties.h"
#include "structure_surface_velocity.h"
#include "vehicle_ray.h"
#include "physlib_query_transform.h"
#include "boundary_overlap_listener.h"
#include "physlib_dispatcher_views.h"
#include "physlib_world.h"
#include "layout_checks.h"

#define k_distance_query_inline_contact_count 8
#define k_physlib_ray_padding_lane 3
#define k_sphere_set_result_group_size 8

// @retail 0x1827d0 deleting c_query_collector

// Releases the collector's contact entries if the array owns its storage.
// @retail 0x181a10 deleting
c_query_array_collector::~c_query_array_collector()
{
}

// The root of a hit chain. The chain starts at the shape that was struck and follows s_node::parent up to the root.
// Only the root has the fields that the broad phase uses to find overlapping boxes.
// The entity follows them, as in s_contact_body_view.
struct s_query_node : s_node
{
	long sweep_box_index;
	long object_id;
	long type;
	long filter_key;
	c_physlib_entity_view *entity;
};

// One hit of the ray. The fraction measures progress along the ray.
struct s_query_hit
{
	vector3f normal;
	byte unknown0c[8];
	real fraction;
};

// @retail 0x181a60 deleting c_query_callback

// Keeps the nearest hit of one ray for physlib_bounded_ray_find_nearest.
class c_nearest_query_callback : public c_query_callback
{
public:
	virtual void query(s_node *node, s_query_hit const *hit);
	s_vehicle_ray *result;
	long excluded_component;
	bool found;
};

/* Returns the entity at the root of the hit chain, or null if the root is not a rigid body. */
static __forceinline c_physlib_entity_view *query_node_entity(s_node *node)
{
	s_query_node *root = (s_query_node *)node->get_root();
	if (root->type == _physlib_collidable_kind_rigid_body)
	{
		return root->entity;
	}
	return NULL;
}

// Keeps the nearest hit facing the ray, skipping the excluded component and the far endpoint.
// @retail 0x1829b0
void c_nearest_query_callback::query(s_node *node, s_query_hit const *hit)
{
	long excluded_component_index;
	if (hit->fraction < 1.0f)
	{
		real hit_fraction = hit->fraction;
		s_vehicle_ray *query_result = result;
		if (query_result->t > hit_fraction)
		{
			excluded_component_index = excluded_component;
			c_physlib_entity_view *entity = excluded_component_index != NONE ? query_node_entity(node) : NULL;
			bool include = true;
			if (entity && physlib_entity_component_index_get(entity) == excluded_component_index)
			{
				include = false;
			}
			if (include)
			{
				vector3f normal;
				normal.i = hit->normal.i;
				normal.j = hit->normal.j;
				normal.k = hit->normal.k;
				if (dot3f(&normal, &query_result->vector) < 0.0f)
				{
					found = true;
					query_result->t = hit_fraction;
					result->normal = normal;
					fraction = hit_fraction;
				}
			}
		}
	}
}

// Keeps the nearest eligible ground contact in each result slot for physlib_component_query_ground_contacts.
// Spheres from different sets can share a slot when the hit shape has no number from 1 through 16.
class c_query_batch_collector : public c_query_collector
{
public:
	virtual void collect(s_batch_contact const *contact);
	s_query_batch_result *results;
	real minimum_normal_z;
	long count;
	long component_index;
};

// This view of c_physlib_placed_query_volume in placed_query_shape.h has only the query for closest points.
class c_query_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual void kind_slot() {}
	virtual void get_bounds_slot() {}
	virtual void add_body_slot() {}
	virtual void remove_body_slot() {}
	virtual void on_overlap_refilter_slot() {}
	virtual void cast_bodies_slot() {}
	virtual void query_closest_points(c_query_collector *collector) {}
};

// Finds the nearest ground contact for each vehicle sphere. The upward component of the
// contact normal must exceed the slope threshold in minimum_normal_z.
// @retail 0x1821d0
void __stdcall physlib_component_query_ground_contacts(long component_index, real minimum_normal_z,
	s_query_batch_result *results, long count)
{
	// The component lookup stays written out to match the original's code.
	s_physlib_component *component = &((s_physlib_component *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
	// Even in the world, a component can lack a query volume.
	c_query_shape *shape = TEST_FIELD_BIT(component->is_in_world) ? (c_query_shape *)component->query_shape_volume : NULL;
	for (long i = 0; i < count; i++)
	{
		results[i].found = false;
		results[i].distance = FLT_MAX;
		results[i].hit_component_index = NONE;
		results[i].hit_rigid_body_index = NONE;
		// The pointer read reloads the default material on each pass to match the original's code.
		results[i].material.m_index = *(short const *)&g_physlib_default_material_index;
		results[i].has_surface_velocity = false;
	}
	if (shape)
	{
		c_query_batch_collector collector;
		collector.maximum_distance = FLT_MAX;
		collector.results = results;
		collector.minimum_normal_z = minimum_normal_z;
		collector.count = count;
		collector.component_index = component_index;
		_control87(k_fpu_default_control, k_fpu_exception_mask);
		_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
		shape->query_closest_points(&collector);
		_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
		_clearfp();
		_control87(k_fpu_default_control, k_fpu_all_control_mask);
	}
}

// Returns one endpoint coordinate clipped to the query volume.
__forceinline real physlib_clamp_ray_coordinate(real coordinate, real const *lower, real const *upper)
{
	return *lower > coordinate ? *lower : (coordinate > *upper ? *upper : coordinate);
}

/* Returns true if the ray hits a surface outside the excluded component before the far endpoint
   and the surface normal opposes the original ray direction. Writes the nearest such hit's fraction
   and normal to ray_data. The fraction measures progress along the segment with both endpoints
   clamped to the volume's bounds. On a miss, t stays at FLT_MAX and the normal is untouched. */
// @retail 0x182800
bool c_physlib_bounds_volume_ray_query::physlib_bounded_ray_find_nearest(s_vehicle_ray *ray_data,
	long excluded_component)
{
	s_vehicle_ray *result = ray_data;
	point3f end;
	end.x = result->point.x + result->vector.i;
	end.y = result->point.y + result->vector.j;
	end.z = result->point.z + result->vector.k;
	s_bounded_ray ray;
	// The cast still copies the unset collision_filter word, as in the original.
	ray.filter_children = false;
	c_nearest_query_callback collector;
	collector.fraction = 1.0f;
	collector.result = result;
	collector.excluded_component = excluded_component;
	collector.result->t = FLT_MAX;
	point3f origin;
	origin.x = result->point.x;
	origin.y = result->point.y;
	origin.z = result->point.z;
	ray.from.m128_f32[k_physlib_ray_padding_lane] = 0.0f;
	ray.to.m128_f32[k_physlib_ray_padding_lane] = 0.0f;
	collector.found = false;
	for (long i = 0; i < k_physlib_query_axis_count; i++)
	{
		ray.from.m128_f32[i] = physlib_clamp_ray_coordinate(origin.n[i], &lower.m128_f32[i], &upper.m128_f32[i]);
		ray.to.m128_f32[i] = physlib_clamp_ray_coordinate(end.n[i], &lower.m128_f32[i], &upper.m128_f32[i]);
	}
	_control87(k_fpu_default_control, k_fpu_exception_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
	cast_ray(&ray, &collector);
	_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
	return collector.found;
}

// The distance query calls only shape_kind. Its virtual table entry follows the five
// methods inherited from the reference object.
class c_distance_query_shape
{
public:
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
};

// This view of s_physlib_component in physlib_components.h has the address and count of the body array as fields of
// its own. Through the shared record the loops over the bodies compile to other code.
struct s_distance_query_component
{
	long unknown00;
	struct
	{
		dword unknown_bits : 5;
		dword is_in_world : 1;
	} flags;
	byte unknown08[0x70 - 8];
	s_physlib_component_rigid_body *rigid_bodies;
	long rigid_body_count;
	byte unknown78[0xa0 - 0x78];
};
CHECK_SIZE(s_distance_query_component, sizeof(s_physlib_component));
CHECK_OFFSET(s_distance_query_component, rigid_bodies, 0x70);

struct s_distance_query_context;
typedef void (__cdecl *t_distance_query)(void const *, void const *, s_distance_query_context *, c_query_collector *);

// The part of s_physlib_collision_dispatcher in physlib_agent_table.h with the functions that find the closest points
// of two shapes, one for each pair of shape kinds.
struct s_distance_query_dispatch
{
	byte before_closest_queries[offsetof(s_physlib_agent_reset_view, closest)];
	t_distance_query closest_point_queries
		[k_dispatch_shape_count][k_dispatch_shape_count];
};

// The local copy of s_physlib_collision_input_fields gives the dispatcher its closest point
// callback signature and keeps the original's 16-byte alignment.
struct __declspec(align(16)) s_distance_query_context
{
	s_distance_query_dispatch *dispatcher;
	void *filter;
	real contact_margin;
	void *values;
};

/* The collector and its eight inline contacts share one record to match the original's code.
   Each body pair starts with eight borrowed slots; if the array grows, the collector owns the
   replacement block. */
struct s_distance_query_collector
{
	c_query_array_collector collector;
	s_physlib_stored_contact contacts[k_distance_query_inline_contact_count];
};

// Defined in network_voice.cpp. The voice engine needs the same floating point modes.
void fpu_mask_exceptions();

// Projects the point on B along the contact normal to recover the point on A.
__forceinline void physlib_get_opposite_contact_point(point3f *opposite_point, point3f const *contact_point, __m128 const *contact_normal, real distance)
{
	vector3f normal;
	normal.i = contact_normal->m128_f32[0];
	normal.j = contact_normal->m128_f32[1];
	normal.k = contact_normal->m128_f32[2];
	opposite_point->x = normal.i * distance + contact_point->x;
	opposite_point->y = normal.j * distance + contact_point->y;
	opposite_point->z = normal.k * distance + contact_point->z;
}

/* Returns true if a pair of bodies supplies contact points. Tests every pair and keeps the
   smallest signed separation. The contact point lies on body B, so moving along the normal
   by that separation gives the point on A. Returns false without writing outputs for NONE
   or a component outside the world. If the search finds no points, it returns false with
   distance set to FLT_MAX. */
// @retail 0x183670
bool __stdcall physlib_components_find_closest_points(long component_a, long component_b, point3f *point_a, point3f *point_b, real *distance)
{
	bool result = false;
	if (component_a != NONE && component_b != NONE)
	{
		s_distance_query_component *first_component = &((s_distance_query_component *)g_physlib_components->data)[component_a & k_record_pool_index_mask];
		s_distance_query_component *second_component = &((s_distance_query_component *)g_physlib_components->data)[component_b & k_record_pool_index_mask];
		if (TEST_FIELD_BIT(first_component->flags.is_in_world) && TEST_FIELD_BIT(second_component->flags.is_in_world))
		{
			s_distance_query_context context =
				*(s_distance_query_context *)((c_physlib_world *)g_physics_simulation_world)->collision_input;
			// Masks x87 and SSE floating-point exceptions for the distance queries.
			fpu_mask_exceptions();
			*distance = FLT_MAX;
			context.contact_margin = FLT_MAX;
			for (long body_a_index = 0; body_a_index < first_component->rigid_body_count; body_a_index++)
			{
				for (long body_b_index = 0; body_b_index < second_component->rigid_body_count; body_b_index++)
				{
					s_distance_query_collector query;
					c_query_array_collector &collector = query.collector;
					collector.entries.capacity_and_flags = k_physlib_array_unowned_flag | k_distance_query_inline_contact_count;
					collector.maximum_distance = FLT_MAX;
					collector.entries.data = query.contacts;
					collector.entries.count = 0;
					c_physlib_rigid_body_view *body_a = first_component->rigid_bodies[body_a_index].rigid_body;
					c_physlib_rigid_body_view *body_b = second_component->rigid_bodies[body_b_index].rigid_body;
					// The shape pointer is the first field of the collidable body passed to the query.
					c_distance_query_shape **shape_a_slot = (c_distance_query_shape **)&body_a->m_collision_shape;
					c_distance_query_shape **shape_b_slot = (c_distance_query_shape **)&body_b->m_collision_shape;
					c_distance_query_shape *body_a_shape = *shape_a_slot;
					c_distance_query_shape *body_b_shape = *shape_b_slot;
					long type_b = body_b_shape->shape_kind();
					long type_a = body_a_shape->shape_kind();
					context.dispatcher->closest_point_queries[type_a][type_b](shape_a_slot, shape_b_slot, &context, &collector);
					// The array stores complete contacts behind an untyped data pointer.
					// The fourth component of a contact's position holds the signed separation.
					s_physlib_stored_contact *contacts = (s_physlib_stored_contact *)collector.entries.data;
					for (long contact_index = 0; contact_index < collector.entries.count; contact_index++)
					{
						if (*distance > contacts[contact_index].position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane])
						{
							*distance = contacts[contact_index].position.m128_f32[s_physlib_closest_hit::k_physlib_hit_distance_lane];
							real_point3d_set(point_b,
								contacts[contact_index].position.m128_f32[0],
								contacts[contact_index].position.m128_f32[1],
								contacts[contact_index].position.m128_f32[2]);
							physlib_get_opposite_contact_point(point_a, point_b, &contacts[contact_index].normal, *distance);
							result = true;
						}
					}
				}
			}
			_mm_setcsr(_mm_getcsr() & ~k_sse_exception_status_mask);
			_clearfp();
			_control87(k_fpu_default_control, k_fpu_all_control_mask);
		}
	}
	return result;
}

// The body link view gives names to the placement and material pointers used below.
CHECK_OFFSET(s_physlib_contact_body_link, placement, offsetof(s_contact_body_view, transform));
CHECK_OFFSET(s_physlib_contact_body_link, material_shape, offsetof(s_contact_body_view, shape));

// One contact between a sphere of the vehicle and a surface, as the shape query reports it.
struct s_batch_contact
{
	point3f position;
	real distance; // Signed separation between the sphere surface and the hit surface
	vector3f normal;
	real normal_w; // Fourth component of the normal. Nothing reads it.
	s_contact_body_view const *query_body;
	s_contact_body_view const *hit_body;
};

// Follows child shapes back to the body that owns them.
PRIVATE __forceinline s_contact_body_view const *batch_contact_root(s_contact_body_view const *body)
{
	while (body->parent)
	{
		body = body->parent;
	}
	return body;
}

/* Type 1 identifies a rigid body. The single word is wrapped to match the original's code. */
struct s_contact_body_type
{
	long value;
};

// Returns the kind stored in this link of the shape chain. Only the root has one, so the caller passes the root.
PRIVATE __forceinline s_contact_body_type contact_body_type_get(s_contact_body_view const *body)
{
	return *(s_contact_body_type const *)&body->type;
}

/* The query shape and the component it touches travel together to match the original's code.
   shape belongs to the vehicle's query sphere; component belongs to the body it hit. */
struct s_batch_contact_pair
{
	long component;
	c_contact_shape_view *shape;
};

// Pairs the hit component with the sphere that made the query.
PRIVATE __forceinline s_batch_contact_pair batch_contact_pair_new(long component, c_contact_shape_view *shape)
{
	s_batch_contact_pair pair;
	pair.component = component;
	pair.shape = shape;
	return pair;
}

/* Returns the body's shape, or null for a null body. Callers already check the body.
   The repeated test matches the original's code. */
PRIVATE __forceinline c_contact_shape_view *contact_body_shape_get(s_contact_body_view const *body)
{
	return body ? body->shape : NULL;
}

/* Returns true if the shape's user data holds a number from 1 through 16.
   vehicle_construct_sphere_shapes numbers a vehicle's sphere sets this way. */
PRIVATE __forceinline bool contact_shape_is_numbered(c_contact_shape_view const *shape)
{
	return (contact_shape_word_get(shape).value < c_contact_shape_view::k_shape_user_data_minimum_number ?
		c_contact_shape_view::k_shape_user_data_minimum_number :
		contact_shape_word_get(shape).value > c_contact_shape_view::k_shape_user_data_maximum_number ?
		c_contact_shape_view::k_shape_user_data_maximum_number : contact_shape_word_get(shape).value) ==
		contact_shape_word_get(shape).value;
}

/* Copies all three vector components to result. The separate setter matches the original's code. */
PRIVATE inline void vector3f_assign_from(vector3f *result, vector3f const *vector)
{
	vector3f_assign(result, vector->i, vector->j, vector->k);
}

/* Keeps the nearest eligible rigid body contact for each sphere. The sphere radius
   converts the signed separation into a distance from the center.
   A closer candidate can change the material, surface velocity or plane normal even
   if it fails the plane or slope test. An accepted contact supplies its own normal. */
// @retail 0x1822f0
void c_query_batch_collector::collect(s_batch_contact const *contact)
{
	// Ignore contacts that do not hit a rigid body, or component contacts whose material excludes query hits.
	s_contact_body_view const *query_body = contact->query_body;
	s_contact_body_view const *hit_body = contact->hit_body;
	s_contact_body_view const *hit_root = batch_contact_root(hit_body);
	if (contact_body_type_get(hit_root).value != _physlib_collidable_kind_rigid_body || !hit_root->entity)
	{
		return;
	}
	long root_component_index = physlib_entity_property_get(hit_root->entity, PHYSLIB_PROPERTY_COMPONENT_INDEX);
	// The original walks the chain a second time and discards the result.
	batch_contact_root(hit_body);
	if (root_component_index != NONE && contact_shape_has_contact_exclusion(hit_body))
	{
		return;
	}

	// Accept only sphere queries, skip hits on this component and map the sphere key to a result slot.
	s_batch_contact_pair query_pair = batch_contact_pair_new(root_component_index, query_body->shape);
	if (query_pair.shape->type() != _physlib_shape_type_sphere)
	{
		return;
	}
	if (component_index != NONE && component_index == query_pair.component)
	{
		return;
	}

	// Use the sphere key as the result index. A vehicle's spheres form sets of up to eight, each a multisphere shape.
	// vehicle_construct_sphere_shapes numbers the sets from 1 in their user data. If the hit shape has a number
	// from 1 through 16 and the query sphere has a multisphere parent, the parent's number selects the set.
	// Each set has eight result slots. Set 1 starts at slot zero.
	long result_index = query_body->key;
	if (query_body->parent && contact_body_shape_get(query_body->parent) &&
		contact_body_shape_get(query_body->parent)->type() == _physlib_shape_type_multisphere &&
		contact_shape_is_numbered(hit_body->shape))
	{
		result_index += query_body->parent->shape->user_data().value * k_sphere_set_result_group_size - k_sphere_set_result_group_size;
	}
	long clamped_result_index = result_index < 0 ? 0 : (result_index > count - 1 ? count - 1 : result_index);
	if (clamped_result_index != result_index)
	{
		return;
	}

	// Measure the distance from the sphere center and skip hits no closer than the current best.
	// The sphere center occupies the first three lanes of the placement translation.
	point3f const *position = (point3f const *)&((s_physlib_contact_body_link const *)query_body)->placement->transform.position;
	point3f sphere_center;
	real_point3d_set(&sphere_center, position->x, position->y, position->z);
	point3f hit;
	real_point3d_set(&hit, contact->position.x, contact->position.y, contact->position.z);
	real radius = query_body->shape->radius;
	real distance = contact->distance + radius;
	s_query_batch_result const *batch = results;
	if (!(batch[result_index].distance > distance))
	{
		return;
	}

	bool valid = true;
	long hit_component_index = NONE;
	long hit_rigid_body_index = NONE;

	// Check that the sphere center lies in front of the plane for a collision surface with a nonzero key.
	// An instance is a piece of geometry that the level places with a transform. It stores its plane in local
	// coordinates. Transform it to world space for the test.
	// The structure is the level's own geometry. Its plane is already in world space.
	if (hit_body->shape->type() == _physlib_shape_type_surface)
	{
		c_contact_shape_view *shape = hit_body->shape;
		u_shape_user_data user_data = contact_shape_word_get(shape);
		if (user_data.value)
		{
			long entry_index = user_data.surface.index;
			long surface_index_in_instance = user_data.surface.part;
			plane3f plane;
			switch (user_data.surface.kind)
			{
			case _level_key_kind_instance_surface:
			{
				s_structure_bsp_tag *level_section = g_loaded_level_section;
				s_structure_geometry_instance *instance = &level_section->instances[entry_index];
				s_structure_instance_definition *definition = &level_section->instance_definitions[instance->definition_index];
				short plane_index = definition->bsp.surfaces[surface_index_in_instance].plane_index;
				bsp3d_get_plane(&definition->bsp, plane_index, &plane);
				matrix_transform_plane(&instance->transform, &plane, &plane);
				if (plane_distance_to_point(&plane, &sphere_center) > 0.0f)
				{
					results[result_index].normal = plane.n;
				}
				else
				{
					valid = false;
				}
				break;
			}
			case _level_key_kind_structure_surface:
			{
				s_collision_bsp_surface_view *surface = &g_structure_collision_bsp->surfaces[entry_index];
				bsp3d_get_plane(g_structure_collision_bsp, surface->plane_index, &plane);
				if (surface->flags & k_surface_moves_things_flag)
				{
					results[result_index].has_surface_velocity = structure_get_surface_velocity(
						surface->material_index, &results[result_index].surface_vector);
				}
				if (dot3f_jki(&plane.n, (vector3f const *)&sphere_center) - plane.d > 0.0f)
				{
					results[result_index].normal = plane.n;
				}
				else
				{
					valid = false;
				}
				break;
			}
			/* The query assumes a nonzero surface code describes a structure or an instance. */
			default:
				__assume(0);
			}
		}
		results[result_index].material.m_index = contact_index_of_material(shape);
	}
	else
	{
		// The material lookup walks the chain again after the shape queries. The cast reads the body as the
		// ray query does, as an s_node with a link to its parent.
		c_physlib_entity_view *entity = query_node_entity((s_node *)hit_body);
		real friction;
		real restitution;
		physlib_get_contact_material(((s_physlib_contact_body_link const *)hit_body)->material_shape, entity,
			&friction, &restitution, &results[result_index].material.m_index);
		if (entity)
		{
			hit_component_index = physlib_entity_component_index_get(entity);
			hit_rigid_body_index = physlib_entity_rigid_body_index_get(entity);
		}
	}

	// Record the contact if it passed the plane test and meets the slope threshold.
	// A rejected candidate can still change the material, surface velocity or plane normal.
	// An accepted contact replaces the plane normal with the contact normal.
	if (valid && contact->normal.k > minimum_normal_z)
	{
		results[result_index].found = true;
		results[result_index].position = hit;
		vector3f_assign_from(&results[result_index].normal, &contact->normal);
		results[result_index].distance = distance;
		results[result_index].hit_component_index = hit_component_index;
		results[result_index].hit_rigid_body_index = hit_rigid_body_index;
	}
}
