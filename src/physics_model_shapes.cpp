// @flags /O2 /Gr
// Constructs the collision shapes that lie inside a physics model's tag data and connects them to each other,
// finds the material of a rigid body, and reports what enters and leaves the model's phantom shapes.
#include "base_definitions.h"
#include "havok_object_base.h"
#include "havok_tree_shape.h"
#include "havok_reference.h"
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

enum
{
	k_tag_shape_reference_count = 0x80,
	k_shape_collection_child_buffer_vectors = 16,
	k_convex_hull_inline_vertex_block_count = 3,
	k_shape_list_inline_child_count = 4,
	_contact_body_rigid_body = 1,
	_shape_kind_collection = 2,
	k_shape_kind_collection_last = 11,
	_shape_kind_pair = 0x11,
	_shape_kind_tree = 0x13,
	_shape_kind_transform = 0x15
};

#define k_physics_model_material_size 12
#define k_physics_model_shape_header_size 0x20
#define k_physics_model_sphere_set_size 0xb0
#define k_physics_model_box_size 0x90
#define k_physics_model_box_transform_offset 0x40
#define k_physics_model_triangle_size 0x60
#define k_physics_model_convex_hull_size 0x100
#define k_convex_hull_vertex_block_size 0x30
#define k_convex_hull_plane_size 0x10
#define k_physics_model_phantom_shape_size 0x20
#define k_havok_array_capacity_mask 0x7fffffff
#define k_tree_code_alignment_mask 15

// The six shapes stored in tag data below must never be destroyed individually.

// @retail 0x1ea960 deleting
c_physics_model_sphere_set::~c_physics_model_sphere_set()
{
	__debugbreak();
	__assume(0);
}

// a box given by its half extents, centered on its own origin
struct c_physics_model_box : c_box_shape
{
	c_physics_model_box() : c_box_shape(1) {}
	c_physics_model_box(void *owner) : c_box_shape(owner) { reference_count = k_tag_shape_reference_count; }
	virtual ~c_physics_model_box();
};

// @retail 0x1ea970 deleting
c_physics_model_box::~c_physics_model_box()
{
	__debugbreak();
	__assume(0);
}

// a triangle given by its three corners
struct c_physics_model_triangle : c_triangle_shape
{
	c_physics_model_triangle() { reference_count = k_tag_shape_reference_count; }
	c_physics_model_triangle(void *owner) : c_triangle_shape(owner) { reference_count = k_tag_shape_reference_count; }
	virtual ~c_physics_model_triangle();
};

// @retail 0x1ea980 deleting
c_physics_model_triangle::~c_physics_model_triangle()
{
	__debugbreak();
	__assume(0);
}

// a convex hull: its vertices in blocks of four and its planes
struct c_physics_model_convex_hull : c_shape_array_members
{
	c_physics_model_convex_hull() { reference_count = k_tag_shape_reference_count; }
	c_physics_model_convex_hull(void *owner, void *vertices, void *planes)
		: c_shape_array_members(owner, vertices, planes)
	{
		reference_count = k_tag_shape_reference_count;
	}
	virtual ~c_physics_model_convex_hull();
};

// @retail 0x1ea990 deleting
c_physics_model_convex_hull::~c_physics_model_convex_hull()
{
	__debugbreak();
	__assume(0);
}

// @retail 0x1ea9a0 deleting
c_physics_model_shape_list::~c_physics_model_shape_list()
{
	__debugbreak();
	__assume(0);
}

// @retail 0x1ea9b0 deleting
c_physics_model_shape_tree::~c_physics_model_shape_tree()
{
	__debugbreak();
	__assume(0);
}

struct c_havok_tree_shape_adapter : c_havok_tree_shape {};

// @retail 0x1eb3b0 deleting c_havok_tree_shape
// @retail 0x1eb3e0 deleting c_physics_shape_list

// @retail 0x1eb320 deleting c_shape_reference

// Gives up the reference to the shape it points at.
// @retail 0x1eb350
c_shape_reference::~c_shape_reference()
{
	havok_reference_remove(object);
}

#include "shape_bounds_projection.h"

float c_shape_reference::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

float c_havok_tree_shape::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

struct c_surface_query_library
{
	void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

void c_havok_tree_shape::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_sphere(sphere, keys);
}

void c_havok_tree_shape::query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance,
	s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_box(matrix, extent, tolerance, keys);
}

void c_havok_tree_shape::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_bounds(bounds, keys);
}

// a phantom: the shape that gives its bounds and the listener that is told of what touches it
struct c_shape_pair : c_pair_shape
{
	c_shape_pair() { reference_count = k_tag_shape_reference_count; }
	c_shape_pair(c_havok_reference_counted *bounds_shape, c_havok_reference_counted *listener)
		: c_pair_shape(bounds_shape, listener)
	{
		reference_count = k_tag_shape_reference_count;
	}
};

// @retail 0x1ea930 deleting c_pair_shape

// Gives up the references to both shapes.
// @retail 0x1eb4c0
c_pair_shape::~c_pair_shape()
{
	havok_reference_remove(second);
	havok_reference_remove(first);
}

#include "havok_components.h"
#include "physics_model_body_assembly.h"

// one side of a contact
struct s_contact_body
{
	byte field_0[0x18];
	long kind;
	long field_1c;
	hkEntity *entity;
};

// The listener identifies the material whose phantom the second body left.
// @retail 0x1eb2a0
void c_shape_contact_listener::removed(s_contact_body const *phantom_body, s_contact_body const *other_body)
{
	long phantom_material_index = material_index;
	hkEntity *phantom_entity = phantom_body->kind == _contact_body_rigid_body ? phantom_body->entity : NULL;
	hkEntity *other_entity = other_body->kind == _contact_body_rigid_body ? other_body->entity : NULL;
	if (phantom_entity && other_entity)
	{
		long component_index = havok_entity_component_index_get(phantom_entity);
		if (component_index != NONE)
		{
			long rigid_body_index = havok_entity_rigid_body_index_get(phantom_entity);
			havok_component_remove_phantom_overlap(other_entity, havok_component_get(component_index), component_index,
				rigid_body_index, phantom_material_index);
		}
	}
}

// a shape as the material lookup sees it: the tag element it was built from (user) and the shape inside it
struct c_material_shape
{
	long field_4;
	byte *user;
	c_material_shape *child;
	virtual void v0() {}
	virtual void v1() {}
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual long kind() { return 0; }
	virtual void v6() {}
	virtual void v7() {}
	virtual void v8() {}
	virtual void v9() {}
	virtual void v10() {}
#if GAME_BUILD
 /* get_child occupies the slot of c_havok_shape_collection::make_shape, which takes the child buffer. */
 virtual long first_key() { return NONE; }
 virtual void v12() {}
 virtual c_material_shape *get_child(long key, void *buffer) { return NULL; }
#else
 virtual long first_key(void *buffer) { return NONE; }
 virtual void v12() {}
 virtual c_material_shape *get_child(long key) { return NULL; }
#endif
};

// Returns the body's global material key, or zero if the shape's material_index is NONE. The second key
// in the material entry takes precedence if it names a global material; material_index receives
// surface_material_index.
// @retail 0x1eb020
long physics_model_get_body_material(long tag_index, long body_index, short *material_index)
{
	__m128 buffer[k_shape_collection_child_buffer_vectors];
	s_shape_block_table *definition = (s_shape_block_table *)g_tag_instances[tag_index & 0xffff].bytes;
	s_physics_rigid_body *body = &definition->rigid_bodies[body_index];
	c_material_shape *shape = (c_material_shape *)body->shape;
	s_shape_block_table *volatile definition_home = definition;
	long result = 0;
	// Unwrap a tree and take the first child of a collection (kinds 2, 10 and 11).
	// For a phantom pair, follow the bounds shape. Finally unwrap its transform, if any.
	if (shape->kind() == _shape_kind_tree)
	{
		shape = shape->child;
	}
	long kind = shape->kind();
	bool collection_kind = kind == _shape_kind_collection ||
		(kind > 9 && kind <= k_shape_kind_collection_last);
	if (collection_kind)
	{
#if GAME_BUILD
  /* On the console the buffer stays on the stack across first_key for get_child to use.
     The PC build passes it explicitly because the stack layout can differ. */
  shape = shape->get_child(shape->first_key(), buffer);
#else
  shape = shape->get_child(shape->first_key(buffer));
#endif
		if (shape->kind() == _shape_kind_pair)
		{
			shape = shape->child;
		}
		if (shape->kind() == _shape_kind_transform)
		{
			shape = shape->child;
		}
		definition = definition_home;
	}
	else
	{
		if (shape->kind() == _shape_kind_pair)
		{
			shape = shape->child;
		}
		if (shape->kind() == _shape_kind_transform)
		{
			shape = shape->child;
		}
	}
	s_shape_material_indices *shape_materials = (s_shape_material_indices *)shape->user;
	short model_material_index = shape_materials->material_index;
	if (model_material_index != NONE)
	{
		long *material_entry = (long *)(definition->materials.address + model_material_index * k_physics_model_material_size);
		result = material_entry[1];
		if (!global_material_get_by_key(result))
		{
			result = material_entry[0];
		}
	}
	*material_index = shape_materials->surface_material_index;
	return result;
}

// Tells the component of the first body that the second has entered one of its phantom shapes.
// @retail 0x1eb220
void c_shape_contact_listener::added(s_contact_body const *phantom_body, s_contact_body const *other_body, void *contact)
{
	long phantom_material_index = material_index;
	hkEntity *phantom_entity = phantom_body->kind == _contact_body_rigid_body ? phantom_body->entity : NULL;
	hkEntity *other_entity = other_body->kind == _contact_body_rigid_body ? other_body->entity : NULL;
	if (phantom_entity && other_entity)
	{
		long component_index = havok_entity_component_index_get(phantom_entity);
		if (component_index != NONE)
		{
			long rigid_body_index = havok_entity_rigid_body_index_get(phantom_entity);
			havok_component_add_phantom_overlap(component_index, havok_component_get(component_index), other_entity,
				rigid_body_index, phantom_material_index);
		}
	}
}

/* Builds collision shapes in tag memory and replaces body and child keys with shape pointers.
   With restore set, constructors run again without resolving keys. They can still reset fields,
   including the phantom listener's material index, which becomes zero. */
// @retail 0x1ea9c0
void physics_model_construct_shapes(long tag_index, bool restore)
{
	s_shape_block_table *definition = (s_shape_block_table *)g_tag_instances[tag_index & 0xffff].bytes;
	s_shape_block_table *table = definition;

	// Replace each rigid body's shape key with the pointer to its shape.
	if (!restore)
	{
		for (long i = 0; i < definition->body_count; i++)
		{
			s_physics_rigid_body *body = &definition->rigid_bodies[i];
			s_physics_model_shape_key key = body->shape_key;
			body->shape = physics_model_resolve_shape_key(key.type, table, key.index);
		}
	}

	// Construct primitive shapes in place. Spheres and boxes have separate transforms;
	// sphere sets, capsules, and triangles each occupy a single shape in their tag element.
	for (long i = 0; i < definition->spheres.count; i++)
	{
		s_physics_transformed_sphere *sphere_element = (s_physics_transformed_sphere *)
			(definition->spheres.address + i * (long)sizeof(s_physics_transformed_sphere));
		if (restore)
		{
			new (&sphere_element->a) c_physics_sphere_shape;
			new (&sphere_element->b) c_physics_transform_shape;
		}
		else
		{
			new (&sphere_element->a) c_physics_sphere_shape(sphere_element);
			new (&sphere_element->b) c_physics_transform_shape(&sphere_element->a);
		}
	}
	for (long i = 0; i < definition->sphere_sets.count; i++)
	{
		byte *entry = definition->sphere_sets.address + i * k_physics_model_sphere_set_size;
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
			new (&capsule_element->c) c_physics_capsule_shape;
		}
		else
		{
			new (&capsule_element->c) c_physics_capsule_shape(capsule_element);
		}
	}
	for (long i = 0; i < definition->boxes.count; i++)
	{
		byte *entry = definition->boxes.address + i * k_physics_model_box_size;
		if (restore)
		{
			new (entry + k_physics_model_shape_header_size) c_physics_model_box;
			new (entry + k_physics_model_box_transform_offset) c_physics_transform_shape;
		}
		else
		{
			c_physics_model_box *shape = (c_physics_model_box *)(entry + k_physics_model_shape_header_size);
			new (shape) c_physics_model_box(entry);
			new (entry + k_physics_model_box_transform_offset) c_physics_transform_shape((c_part *)shape);
		}
	}
	for (long i = 0; i < definition->triangles.count; i++)
	{
		byte *entry = definition->triangles.address + i * k_physics_model_triangle_size;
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
	for (long i = 0; i < definition->convex_hulls.count; i++)
	{
		byte *entry = definition->convex_hulls.address + i * k_physics_model_convex_hull_size;
		c_physics_model_convex_hull *shape = (c_physics_model_convex_hull *)(entry + k_physics_model_shape_header_size);
		if (restore)
		{
			new (shape) c_physics_model_convex_hull;
		}
		else
		{
			bool inline_vertices = (shape->vertices.capacity & k_havok_array_capacity_mask) <=
				k_convex_hull_inline_vertex_block_count;
			void *vertices = inline_vertices ? shape->inline_vertices :
				definition->hull_vertices.address + vertex_block_offset * k_convex_hull_vertex_block_size;
			void *planes = definition->hull_planes.address + plane_offset * k_convex_hull_plane_size;
			new (shape) c_physics_model_convex_hull(entry, vertices, planes);
			vertex_block_offset += inline_vertices ? 0 : shape->vertices.count;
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
			bool inline_children = (list->children.capacity & k_havok_array_capacity_mask) <= k_shape_list_inline_child_count;
			s_list_child *children = inline_children ? list->inline_children :
				(s_list_child *)definition->list_children.address + child_offset;
			new (list) c_physics_model_shape_list(children);
			for (long j = 0; j < list->child_count(); j++)
			{
				s_physics_model_shape_key key = children[j].key;
				children[j].shape = physics_model_resolve_shape_key(key.type, table, key.index);
				children[j].filter = 0;
			}
			child_offset += inline_children ? 0 : list->children.count;
		}
	}

	// Construct shape trees, connecting each to its shape list and its 16-byte-aligned slice of tree code.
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
			s_physics_model_shape_key key = tree->child_key;
			byte *list = definition->shape_lists.address + key.index * (long)sizeof(c_physics_model_shape_list);
			byte *code = definition->tree_code + code_offset;
			new (tree) c_physics_model_shape_tree(list, code);
			code_offset += (*(long *)(code + 0x20) + k_tree_code_alignment_mask) & ~k_tree_code_alignment_mask;
		}
	}

	// Construct phantom pairs and their contact listeners.
	for (long i = 0; i < definition->phantom_shapes.count; i++)
	{
		byte *entry = definition->phantom_shapes.address + i * k_physics_model_phantom_shape_size;
		c_shape_contact_listener *listener = (c_shape_contact_listener *)(entry + (long)sizeof(c_pair_shape));
		if (restore)
		{
			new (entry) c_shape_pair;
			new (listener) c_shape_contact_listener(0);
		}
		else
		{
			s_physics_model_shape_key key = *(s_physics_model_shape_key *)(entry + 0xc);
			long material_index = listener->material_index;
			new (entry) c_shape_pair((c_havok_reference_counted *)physics_model_resolve_shape_key(key.type, table, key.index),
				(c_havok_reference_counted *)listener);
			new (listener) c_shape_contact_listener(material_index);
		}
	}
}
