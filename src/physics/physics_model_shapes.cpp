// @flags /O2 /Gr
// Constructs the collision shapes that lie inside a physics model's tag data and connects them to each other,
// finds the material of a rigid body, and reports what enters and leaves the model's phantom shapes. A phantom is a
// volume that tracks what overlaps it. A shape key in the tag selects a block of one kind of shape and an
// entry in it. A child key identifies a shape within a collection.
// A MOPP is a collision tree stored as a sequence of commands. Tree queries here pass through to the physics library.
// Start at physics_model_construct_shapes, at the end.
#include "base_definitions.h"
#include "physlib_shape_type_names.h"
#include "physlib_object_base.h"
#include "physlib_tree_shape.h"
#include "physlib_counted_tree.h"
#include "physlib_tree_shape_key_queries.h"
#include "physlib_reference.h"
#include "physics_part_tables.h"
#include "physics_shape_list.h"
#include "triangle_shape.h"
#include "shape_contact_listener.h"
#include "paired_shape.h"
#include "tag_shape_tree.h"
#include "sphere_set_shape.h"
#include "convex_hull_shape.h"
#include "box_shape.h"
#include <new>
#include "physics_model_shapes.h"
#include "material_impact_response.h"
#include "physics_model_blocks.h"
#include "port_differences.h"

enum
{
	k_restored_box_reference_count = 1,
	k_shape_collection_child_buffer_vectors = 16,
	_contact_body_rigid_body = 1
};

#define k_convex_hull_vertex_block_size 0x30
#define k_convex_hull_plane_size 0x10
#define k_tree_code_alignment_mask 15

/* physics_model_resolve_shape_key finds the shapes built here by the sizes in physics_model_blocks.h. */
CHECK_SIZE(s_physics_transformed_sphere, k_sphere_element_size);
CHECK_OFFSET(s_physics_transformed_sphere, placement, k_sphere_transform_offset);
CHECK_SIZE(s_physics_capsule_element, k_capsule_element_size);
CHECK_SIZE(c_physics_model_shape_list, k_shape_list_element_size);
CHECK_SIZE(c_physics_model_shape_tree, k_shape_tree_element_size);

// Stops if a sphere set is destroyed on its own. All six shapes below belong to the tag.

// @retail 0x1ea960 deleting
c_physics_model_sphere_set::~c_physics_model_sphere_set()
{
	__debugbreak();
	__assume(0);
}

// a box given by its half extents, centered on its own origin. A restored box gets a reference count of 1.
// The other shapes built here get 0x80, restored or not.
struct c_physics_model_box : c_box_shape
{
	c_physics_model_box() : c_box_shape(k_restored_box_reference_count) {}
	c_physics_model_box(void *owner) : c_box_shape(owner) { reference_count = c_tag_shape::k_tag_shape_reference_count; }
	virtual ~c_physics_model_box();
};

// Stops if a box is destroyed separately from its tag.
// @retail 0x1ea970 deleting
c_physics_model_box::~c_physics_model_box()
{
	__debugbreak();
	__assume(0);
}

// a triangle given by its three corners
struct c_physics_model_triangle : c_triangle_shape
{
	c_physics_model_triangle() { reference_count = c_tag_shape::k_tag_shape_reference_count; }
	c_physics_model_triangle(void *owner) : c_triangle_shape(owner) { reference_count = c_tag_shape::k_tag_shape_reference_count; }
	virtual ~c_physics_model_triangle();
};

// Stops if a triangle is destroyed separately from its tag.
// @retail 0x1ea980 deleting
c_physics_model_triangle::~c_physics_model_triangle()
{
	__debugbreak();
	__assume(0);
}

// a convex hull: its vertices in blocks of four and its planes
struct c_physics_model_convex_hull : c_model_hull_shape
{
	c_physics_model_convex_hull() { reference_count = c_tag_shape::k_tag_shape_reference_count; }
	c_physics_model_convex_hull(void *owner, void *vertices, void *planes)
		: c_model_hull_shape(owner, vertices, planes)
	{
		reference_count = c_tag_shape::k_tag_shape_reference_count;
	}
	virtual ~c_physics_model_convex_hull();
};

// Stops if a convex hull is destroyed separately from its tag.
// @retail 0x1ea990 deleting
c_physics_model_convex_hull::~c_physics_model_convex_hull()
{
	__debugbreak();
	__assume(0);
}

// Stops if a shape list is destroyed separately from its tag.
// @retail 0x1ea9a0 deleting
c_physics_model_shape_list::~c_physics_model_shape_list()
{
	__debugbreak();
	__assume(0);
}

// Stops if a shape tree is destroyed separately from its tag.
// @retail 0x1ea9b0 deleting
c_physics_model_shape_tree::~c_physics_model_shape_tree()
{
	__debugbreak();
	__assume(0);
}

// Nothing in the source uses this type.
struct c_physlib_tree_shape_adapter : c_physlib_tree_shape {};

// @retail 0x1eb3b0 deleting c_physlib_tree_shape
// @retail 0x1eb3e0 deleting c_physics_shape_list

// @retail 0x1eb320 deleting c_shape_reference

// Gives up the reference to the shape it points at.
// @retail 0x1eb350
c_shape_reference::~c_shape_reference()
{
	physlib_reference_remove(child);
}

#include "shape_bounds_projection.h"

// Both reach functions return an upper bound on how far the shape extends along direction.
// They project the farthest corner of its local bounding box onto direction.
// The three tree searches append the keys of children that may overlap a sphere, a transformed
// box or an axis-aligned box. The keys identify children in the tree's collection.
// Each function passes the query to another view of the same object.
float c_shape_reference::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}

float c_physlib_tree_shape::reach(__m128 const &direction) const
{
	return ((c_physlib_bounded_shape const *)this)->physlib_shape_reach_from_bounds(direction);
}

void c_physlib_tree_shape::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_sphere(sphere, keys);
}

void c_physlib_tree_shape::query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance,
	s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_box(matrix, extent, tolerance, keys);
}

void c_physlib_tree_shape::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	((c_physlib_tree_shape_query_view *)this)->query_bounds(bounds, keys);
}

// a phantom: the shape that gives its bounds and the listener that is told of what touches it
struct c_shape_pair : c_pair_shape
{
	c_shape_pair() { reference_count = c_tag_shape::k_tag_shape_reference_count; }
	c_shape_pair(c_physlib_reference_counted *bounds_shape, c_physlib_reference_counted *listener)
		: c_pair_shape(bounds_shape, listener)
	{
		reference_count = c_tag_shape::k_tag_shape_reference_count;
	}
};

// A phantom's tag stores the key where construction puts the resolved bounds shape.
struct s_phantom_shape_element
{
	byte header[offsetof(c_pair_shape, bounding_volume)];
	union
	{
		s_physics_model_element_key bounding_volume_key;
		c_physlib_reference_counted *bounding_volume;
	};
	c_physlib_reference_counted *child;
	c_shape_contact_listener listener;
};
CHECK_OFFSET(s_phantom_shape_element, bounding_volume_key, offsetof(c_pair_shape, bounding_volume));
CHECK_OFFSET(s_phantom_shape_element, child, offsetof(c_pair_shape, child));
CHECK_OFFSET(s_phantom_shape_element, listener, sizeof(c_pair_shape));
CHECK_SIZE(s_phantom_shape_element, k_phantom_shape_element_size);

// @retail 0x1ea930 deleting c_pair_shape

// Gives up the references to both shapes.
// @retail 0x1eb4c0
c_pair_shape::~c_pair_shape()
{
	physlib_reference_remove(child);
	physlib_reference_remove(bounding_volume);
}

#include "physlib_components.h"
#include "physics_model_body_assembly.h"

// one side of a contact
struct s_contact_body
{
	byte unknown00[0x18];
	long kind;
	long unknown1c;
	c_physlib_entity_view *entity;
};

// Reports that other_body has left one of the phantom shapes of phantom_body. The report goes to the physics
// component of phantom_body, the record that links a game object to its rigid bodies (physlib_components.h).
// The listener keeps the index of the model material whose rule applies to that phantom.
// @retail 0x1eb2a0
void c_shape_contact_listener::removed(s_contact_body const *phantom_body, s_contact_body const *other_body)
{
	long phantom_material_index = material_index;
	c_physlib_entity_view *phantom_entity = phantom_body->kind == _contact_body_rigid_body ?
		phantom_body->entity : NULL;
	c_physlib_entity_view *other_entity = other_body->kind == _contact_body_rigid_body ? other_body->entity : NULL;
	if (phantom_entity && other_entity)
	{
		long component_index = physlib_entity_component_index_get(phantom_entity);
		if (component_index != NONE)
		{
			long rigid_body_index = physlib_entity_rigid_body_index_get(phantom_entity);
			physlib_component_remove_phantom_overlap(other_entity, physlib_component_get(component_index),
				component_index, rigid_body_index, phantom_material_index);
		}
	}
}

// A shape as the material lookup sees it. user is the tag element it was built from, which names its materials.
// child is the shape inside a tree or transform. For a phantom it is the shape that gives its bounds,
// c_pair_shape::bounding_volume at the same offset 0xc. The child of c_pair_shape itself follows at 0x10 and is
// the listener. The functions called _slot only keep the others in their places.
struct c_material_shape
{
	long size_and_reference_count;
	s_shape_material_indices *user;
	c_material_shape *child;
	virtual void destructor_slot() {}
	virtual void copy_name_slot() {}
	virtual void set_name_slot() {}
	virtual void get_type_descriptor_slot() {}
	virtual void add_referenced_object_slot() {}
	virtual long shape_kind() { return 0; }
	virtual void get_bounds_slot() {}
	virtual void reach_slot() {}
	virtual void cast_ray_slot() {}
	virtual void collect_hit_slot() {}
	virtual void child_count_slot() {}
	/* first_key returns the first child's key. get_child uses the key to get the shape.
	   The caller supplies temporary storage for a child shape. The PC version passes
	   that buffer to get_child. The matching build passes it to first_key. */
	virtual long first_key(CONSOLE_ONLY(void *buffer)) { return NONE; }
	virtual void next_key_slot() {}
	virtual c_material_shape *get_child(long key PORT_ALSO(void *buffer)) { return NULL; }
};

// Finds the material of a rigid body through the first shape it is made of. Returns the global material key, or zero
// if the shape's material_index is NONE. The second key in the material entry takes precedence if it names a
// global material. The surface material index is written even when the shape's material_index is NONE.
// @retail 0x1eb020
long physics_model_get_body_material(long tag_index, long body_index, short *surface_material_index)
{
	__m128 buffer[k_shape_collection_child_buffer_vectors];
	s_physics_model_tag *definition = (s_physics_model_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	s_physics_rigid_body *body = &definition->rigid_bodies[body_index];
	c_material_shape *shape = (c_material_shape *)body->shape;
	// Kept in a volatile local as well to match the original's code.
	s_physics_model_tag *volatile definition_home = definition;
	long result = 0;
	// Unwrap a tree and take the first child of a collection, list or triangle collection.
	// For a phantom pair, follow the bounds shape. Finally unwrap its transform, if any.
	if (shape->shape_kind() == _physlib_shape_type_mopp)
	{
		shape = shape->child;
	}
	long kind = shape->shape_kind();
	bool collection_kind = kind == _physlib_shape_type_collection ||
		(kind > _physlib_shape_type_multisphere && kind <= _physlib_shape_type_triangle_collection);
	if (collection_kind)
	{
		shape = shape->get_child(shape->first_key(CONSOLE_ONLY(buffer)) PORT_ALSO(buffer));
		if (shape->shape_kind() == _physlib_shape_type_bounding_volume)
		{
			shape = shape->child;
		}
		if (shape->shape_kind() == _physlib_shape_type_transform)
		{
			shape = shape->child;
		}
		definition = definition_home;
	}
	else
	{
		if (shape->shape_kind() == _physlib_shape_type_bounding_volume)
		{
			shape = shape->child;
		}
		if (shape->shape_kind() == _physlib_shape_type_transform)
		{
			shape = shape->child;
		}
	}
	s_shape_material_indices *shape_materials = shape->user;
	short model_material_index = shape_materials->material_index;
	if (model_material_index != NONE)
	{
		s_physics_model_material *material_entry = &definition->materials[model_material_index];
		result = material_entry->global_key;
		if (!global_material_get_by_key(result))
		{
			result = material_entry->fallback_key;
		}
	}
	*surface_material_index = shape_materials->surface_material_index;
	return result;
}

// Reports to the physics component of phantom_body that other_body has entered one of its phantom shapes.
// contact is not read.
// @retail 0x1eb220
void c_shape_contact_listener::added(s_contact_body const *phantom_body, s_contact_body const *other_body, void *contact)
{
	long phantom_material_index = material_index;
	c_physlib_entity_view *phantom_entity = phantom_body->kind == _contact_body_rigid_body ?
		phantom_body->entity : NULL;
	c_physlib_entity_view *other_entity = other_body->kind == _contact_body_rigid_body ? other_body->entity : NULL;
	if (phantom_entity && other_entity)
	{
		long component_index = physlib_entity_component_index_get(phantom_entity);
		if (component_index != NONE)
		{
			long rigid_body_index = physlib_entity_rigid_body_index_get(phantom_entity);
			physlib_component_add_phantom_overlap(component_index, physlib_component_get(component_index), other_entity,
				rigid_body_index, phantom_material_index);
		}
	}
}

/* Builds collision shapes in tag memory and replaces body and child keys with shape pointers.
   With restore set, constructors run again without resolving keys. They clear the tag element
   pointers used for material lookup and set the phantom listener's material index to zero.
   The only call in the source runs when a map loads and passes false (map_physics_shapes.cpp). */
// @retail 0x1ea9c0
void physics_model_construct_shapes(long tag_index, bool restore)
{
	s_physics_model_tag *definition = (s_physics_model_tag *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
	s_physics_model_tag *table = definition; // the same tag, for the lookups of shape keys

	// Replace each rigid body's shape key with the pointer to its shape.
	if (!restore)
	{
		for (long i = 0; i < definition->body_count; i++)
		{
			s_physics_rigid_body *body = &definition->rigid_bodies[i];
			s_physics_model_element_key key = body->shape_key;
			body->shape = physics_model_resolve_shape_key(key.type, table, key.index);
		}
	}

	// Construct primitive shapes in place. The elements of spheres and boxes also hold a transform that places
	// the shape. Those of sphere sets, capsules and triangles hold the shape alone.
	for (long i = 0; i < definition->spheres.count; i++)
	{
		s_physics_transformed_sphere *sphere_element = (s_physics_transformed_sphere *)
			(definition->spheres.address + i * (long)sizeof(s_physics_transformed_sphere));
		if (restore)
		{
			new (&sphere_element->sphere) c_physics_sphere_shape;
			new (&sphere_element->placement) c_physics_transform_shape;
		}
		else
		{
			new (&sphere_element->sphere) c_physics_sphere_shape(sphere_element);
			new (&sphere_element->placement) c_physics_transform_shape(&sphere_element->sphere);
		}
	}
	for (long i = 0; i < definition->sphere_sets.count; i++)
	{
		byte *entry = definition->sphere_sets.address + i * k_sphere_set_element_size;
		if (restore)
		{
			new (entry + k_physics_model_shape_header_size) c_physics_model_sphere_set;
		}
		else
		{
			new (entry + k_physics_model_shape_header_size) c_physics_model_sphere_set(entry);
		}
	}
	for (long i = 0; i < definition->capsules.count; i++)
	{
		s_physics_capsule_element *capsule_element = (s_physics_capsule_element *)
			(definition->capsules.address + i * (long)sizeof(s_physics_capsule_element));
		if (restore)
		{
			new (&capsule_element->capsule) c_physics_capsule_shape;
		}
		else
		{
			new (&capsule_element->capsule) c_physics_capsule_shape(capsule_element);
		}
	}
	for (long i = 0; i < definition->boxes.count; i++)
	{
		byte *entry = definition->boxes.address + i * k_box_element_size;
		if (restore)
		{
			new (entry + k_physics_model_shape_header_size) c_physics_model_box;
			new (entry + k_box_transform_offset) c_physics_transform_shape;
		}
		else
		{
			c_physics_model_box *shape = (c_physics_model_box *)(entry + k_physics_model_shape_header_size);
			new (shape) c_physics_model_box(entry);
			new (entry + k_box_transform_offset) c_physics_transform_shape((c_tag_shape *)shape);
		}
	}
	for (long i = 0; i < definition->triangles.count; i++)
	{
		byte *entry = definition->triangles.address + i * k_triangle_element_size;
		if (restore)
		{
			new (entry + k_physics_model_shape_header_size) c_physics_model_triangle;
		}
		else
		{
			new (entry + k_physics_model_shape_header_size) c_physics_model_triangle(entry);
		}
	}

	// Construct convex hulls. Hulls with room for up to three groups of four vertices store them inline;
	// larger hulls consume the shared vertex array, and all hulls use the shared plane array.
	long vertex_block_offset = 0;
	long plane_offset = 0;
	for (long i = 0; i < definition->hull_shapes.count; i++)
	{
		byte *entry = definition->hull_shapes.address + i * k_convex_hull_element_size;
		c_physics_model_convex_hull *shape = (c_physics_model_convex_hull *)(entry + k_physics_model_shape_header_size);
		if (restore)
		{
			new (shape) c_physics_model_convex_hull;
		}
		else
		{
			bool inline_vertices = (shape->blocks.capacity & k_physlib_array_capacity_mask) <=
				k_physlib_hull_inline_blocks;
			void *vertices = inline_vertices ? shape->inline_vertices :
				definition->hull_vertices.address + vertex_block_offset * k_convex_hull_vertex_block_size;
			void *planes = definition->hull_planes.address + plane_offset * k_convex_hull_plane_size;
			new (shape) c_physics_model_convex_hull(entry, vertices, planes);
			vertex_block_offset += inline_vertices ? 0 : shape->blocks.count;
			plane_offset += shape->planes.count;
		}
	}

	// Construct shape lists, point each to its inline or shared child array, and resolve child keys.
	long child_offset = 0;
	for (long i = 0; i < definition->shape_lists.count; i++)
	{
		c_physics_model_shape_list *list = (c_physics_model_shape_list *)
			(definition->shape_lists.address + i * (long)sizeof(c_physics_model_shape_list));
		if (restore)
		{
			new (list) c_physics_model_shape_list;
		}
		else
		{
			bool inline_children = (list->children.capacity & k_physlib_array_capacity_mask) <= k_shape_list_inline_child_count;
			s_list_child *children = inline_children ? list->inline_children :
				(s_list_child *)definition->list_children.address + child_offset;
			new (list) c_physics_model_shape_list(children);
			for (long j = 0; j < list->child_count(); j++)
			{
				s_physics_model_element_key key = children[j].key;
				children[j].shape = physics_model_resolve_shape_key(key.type, table, key.index);
				children[j].filter = 0;
			}
			child_offset += inline_children ? 0 : list->children.count;
		}
	}

	// Each tree uses one shape list and a slice of tree code aligned to 16 bytes.
	long code_offset = 0;
	for (long i = 0; i < definition->shape_trees.count; i++)
	{
		c_physics_model_shape_tree *tree = (c_physics_model_shape_tree *)
			(definition->shape_trees.address + i * (long)sizeof(c_physics_model_shape_tree));
		if (restore)
		{
			new (tree) c_physics_model_shape_tree;
		}
		else
		{
			s_physics_model_element_key key = tree->child_key;
			byte *list = definition->shape_lists.address + key.index * (long)sizeof(c_physics_model_shape_list);
			c_physlib_counted_tree *code = (c_physlib_counted_tree *)(definition->tree_code + code_offset);
			new (tree) c_physics_model_shape_tree(list, code);
			code_offset += (code->size + k_tree_code_alignment_mask) & ~k_tree_code_alignment_mask;
		}
	}

	// Construct phantom pairs and their contact listeners.
	for (long i = 0; i < definition->phantom_shapes.count; i++)
	{
		s_phantom_shape_element *entry = &((s_phantom_shape_element *)definition->phantom_shapes.address)[i];
		c_shape_contact_listener *listener = &entry->listener;
		if (restore)
		{
			new (entry) c_shape_pair;
			new (listener) c_shape_contact_listener(0);
		}
		else
		{
			s_physics_model_element_key key = entry->bounding_volume_key;
			long material_index = listener->material_index;
			new (entry) c_shape_pair((c_physlib_reference_counted *)physics_model_resolve_shape_key(key.type, table, key.index),
				(c_physlib_reference_counted *)listener);
			new (listener) c_shape_contact_listener(material_index);
		}
	}
}
