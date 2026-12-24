// @flags /O2 /Gr
// Constructs the collision shapes that lie inside a physics model's tag data and connects them to each other,
// finds the material of a rigid body, and reports what enters and leaves the model's phantom shapes.
#include "base_definitions.h"
#include "havok_bsp_surface_keys.h"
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
	c_physics_model_box(void *owner) : c_box_shape(owner) { reference_count = 0x80; }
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
	c_physics_model_triangle() { reference_count = 0x80; }
	c_physics_model_triangle(void *owner) : c_triangle_shape(owner) { reference_count = 0x80; }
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
	c_physics_model_convex_hull() { reference_count = 0x80; }
	c_physics_model_convex_hull(void *owner, void *first, void *second) : c_shape_array_members(owner, first, second) { reference_count = 0x80; }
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

struct c_shape_adapter_a : c_shape_library_base_a {};

// @retail 0x1eb3b0 deleting c_shape_library_base_a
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

float c_shape_library_base_a::reach(__m128 const &direction) const
{
	return ((c_havok_bounded_shape const *)this)->havok_shape_reach_from_bounds(direction);
}

struct c_surface_query_library
{
	void query_sphere(const __m128 *sphere, s_surface_key_array *keys);
	void query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys);
	void query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys);
};

void c_shape_library_base_a::query_sphere(const __m128 *sphere, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_sphere(sphere, keys);
}

void c_shape_library_base_a::query_box(const c_query_transform *matrix, const __m128 *extent, real tolerance, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_box(matrix, extent, tolerance, keys);
}

void c_shape_library_base_a::query_bounds(const s_query_bounds *bounds, s_surface_key_array *keys)
{
	((c_surface_query_library *)this)->query_bounds(bounds, keys);
}

// a phantom: the shape that gives its bounds and the listener that is told of what touches it
struct c_shape_pair : c_pair_shape
{
	c_shape_pair() { reference_count = 0x80; }
	c_shape_pair(c_havok_reference_counted *a, c_havok_reference_counted *b)
		: c_pair_shape(a, b) { reference_count = 0x80; }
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

long havok_entity_component_index_get(hkEntity const *entity);
long havok_entity_property_2002_get(hkEntity const *entity);
void havok_component_remove_phantom_overlap(hkEntity const *entity, s_havok_component *component,
 long component_index, long kind, long shape_index);

// one side of a contact; kind 1 is a rigid body
struct s_contact_body
{
 byte field_0[0x18];
 long kind;
 long field_1c;
 hkEntity *entity;
};

// Tells the component of the first body that the second has left one of its phantom shapes. The listener's
// kind is an index into the physics model's materials (+0x44), whose entry gives the phantom's rule; what
// is called shape_index here is the first body's index among the component's rigid bodies.
// @retail 0x1eb2a0
void c_shape_contact_listener::removed(s_contact_body const *a, s_contact_body const *b)
{
 long contact_kind = kind;
 hkEntity *first = a->kind == 1 ? a->entity : NULL;
 hkEntity *second = b->kind == 1 ? b->entity : NULL;
 if (first && second)
 {
  long component_index = havok_entity_component_index_get(first);
  if (component_index != NONE)
  {
   long shape_index = havok_entity_property_2002_get(first);
   havok_component_remove_phantom_overlap(second, havok_component_get(component_index), component_index,
    shape_index, contact_kind);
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
 /* The PC declarations pass the buffer directly to get_child, as in c_havok_shape_collection. */
 virtual long first_key() { return NONE; }
 virtual void v12() {}
 virtual c_material_shape *get_child(long key, void *buffer) { return NULL; }
#else
 virtual long first_key(void *buffer) { return NONE; }
 virtual void v12() {}
 virtual c_material_shape *get_child(long key) { return NULL; }
#endif
};

struct s_globals_element;
s_globals_element *global_material_get_by_key(long key);

// Returns the body's global material key, or zero if the material index at +4 is NONE. The second key
// takes precedence if it names a global material. material_index receives the separate short at +6.
// @retail 0x1eb020
long physics_model_get_body_material(long tag_index, long body_index, short *material_index)
{
 __m128 buffer[16];
 byte *definition = g_tag_instances[tag_index & 0xffff].bytes;
 byte *body = *(byte **)(definition + 0x3c) + body_index * 0x90;
 c_material_shape *shape = *(c_material_shape **)(body + 0x38);
 byte *volatile definition_home = definition;
 long result = 0;
 // Unwrap a tree (0x13), take the first child of a collection, then look through a pair (0x11)
 // and a placed shape (0x15) in that order.
 if (shape->kind() == 0x13) shape = shape->child;
 long kind = shape->kind();
 bool collection_kind = kind == 2 || (kind > 9 && kind <= 11);
 if (collection_kind)
 {
#if GAME_BUILD
  /* On the console the buffer stays on the stack across first_key for get_child to use.
     The PC build passes it explicitly because the stack layout can differ. */
  shape = shape->get_child(shape->first_key(), buffer);
#else
  shape = shape->get_child(shape->first_key(buffer));
#endif
  if (shape->kind() == 0x11) shape = shape->child;
  if (shape->kind() == 0x15) shape = shape->child;
  definition = definition_home;
 }
 else
 {
  if (shape->kind() == 0x11) shape = shape->child;
  if (shape->kind() == 0x15) shape = shape->child;
 }
 byte *data = shape->user;
 short index = *(short *)(data + 4);
 if (index != NONE)
 {
  long *entry = (long *)(*(byte **)(definition + 0x44) + index * 12);
  result = entry[1];
  if (!global_material_get_by_key(result)) result = entry[0];
 }
 *material_index = *(short *)(data + 6);
 return result;
}

void havok_component_add_phantom_overlap(long component_index, s_havok_component *component, hkEntity const *entity, long kind, long shape_index);

// Tells the component of the first body that the second has entered one of its phantom shapes.
// @retail 0x1eb220
void c_shape_contact_listener::added(s_contact_body const *a, s_contact_body const *b, void *contact)
{
 long contact_kind = kind;
 hkEntity *first = a->kind == 1 ? a->entity : NULL;
 hkEntity *second = b->kind == 1 ? b->entity : NULL;
 if (first && second)
 {
  long component_index = havok_entity_component_index_get(first);
  if (component_index != NONE)
  {
   long shape_index = havok_entity_property_2002_get(first);
   havok_component_add_phantom_overlap(component_index, havok_component_get(component_index), second, shape_index, contact_kind);
  }
 }
}

struct s_shape_block_table;
void *physics_model_resolve_shape_key(short type, s_shape_block_table *table, short index);

/* Builds collision shapes in tag memory and replaces body and child keys with shape pointers.
   With restore set, constructors run again without resolving keys. They can still reset fields,
   including the phantom listener's material index, which becomes zero. */
// @retail 0x1ea9c0
void physics_model_construct_shapes(long tag_index, bool restore)
{
	byte *definition = g_tag_instances[tag_index & 0xffff].bytes;
	s_shape_block_table *table = (s_shape_block_table *)definition;

	if (!restore)
	{
		for (long i = 0; i < *(long *)(definition + 0x38); i++)
		{
			byte *body = *(byte **)(definition + 0x3c) + i * 0x90;
			s_physics_model_shape_key key = *(s_physics_model_shape_key *)(body + 0x38);
			*(void **)(body + 0x38) = physics_model_resolve_shape_key(key.type, table, key.index);
		}
	}
	// Spheres and boxes have separate transforms. Sphere sets, capsules, triangles and convex hulls
	// each occupy a single shape in their tag element.
	for (long i = 0; i < *(long *)(definition + 0x48); i++)
	{
		s_pair_element *pair = (s_pair_element *)(*(byte **)(definition + 0x4c) + i * 0x80);
		if (restore)
		{
			new (&pair->a) c_part_a;
			new (&pair->b) c_part_b;
		}
		else
		{
			new (&pair->a) c_part_a(pair);
			new (&pair->b) c_part_b(&pair->a);
		}
	}
	for (long i = 0; i < *(long *)(definition + 0x50); i++)
	{
		byte *entry = *(byte **)(definition + 0x54) + i * 0xb0;
		if (restore)
			new (entry + 0x20) c_physics_model_sphere_set;
		else
			new (entry + 0x20) c_physics_model_sphere_set(entry);
	}
	for (long i = 0; i < *(long *)(definition + 0x58); i++)
	{
		s_single_element *single = (s_single_element *)(*(byte **)(definition + 0x5c) + i * 0x50);
		if (restore)
			new (&single->c) c_part_c;
		else
			new (&single->c) c_part_c(single);
	}
	for (long i = 0; i < *(long *)(definition + 0x60); i++)
	{
		byte *entry = *(byte **)(definition + 0x64) + i * 0x90;
		if (restore)
		{
			new (entry + 0x20) c_physics_model_box;
			new (entry + 0x40) c_part_b;
		}
		else
		{
			c_physics_model_box *shape = (c_physics_model_box *)(entry + 0x20);
			new (shape) c_physics_model_box(entry);
			new (entry + 0x40) c_part_b((c_part *)shape);
		}
	}
	for (long i = 0; i < *(long *)(definition + 0x68); i++)
	{
		byte *entry = *(byte **)(definition + 0x6c) + i * 0x60;
		if (restore)
			new (entry + 0x20) c_physics_model_triangle;
		else
			new (entry + 0x20) c_physics_model_triangle(entry);
	}
	// Hulls with room for up to three groups of four vertices store them inline.
	// Only larger hulls consume the shared vertex array. All hulls use the shared plane array.
	long vertex_offset = 0;
	long plane_offset = 0;
	for (long i = 0; i < *(long *)(definition + 0x70); i++)
	{
		byte *entry = *(byte **)(definition + 0x74) + i * 0x100;
		c_physics_model_convex_hull *shape = (c_physics_model_convex_hull *)(entry + 0x20);
		if (restore)
			new (shape) c_physics_model_convex_hull;
		else
		{
			bool inline_vertices = (shape->vertices.capacity & 0x7fffffff) <= 3;
			void *vertices = inline_vertices ? shape->inline_vertices :
				*(byte **)(definition + 0x7c) + vertex_offset * 0x30;
			void *planes = *(byte **)(definition + 0x84) + plane_offset * 0x10;
			new (shape) c_physics_model_convex_hull(entry, vertices, planes);
			vertex_offset += inline_vertices ? 0 : shape->vertices.count;
			plane_offset += shape->planes.count;
		}
	}
	long child_offset = 0;
	for (long i = 0; i < *(long *)(definition + 0x90); i++)
	{
		c_physics_model_shape_list *list = (c_physics_model_shape_list *)(*(byte **)(definition + 0x94) + i * 0x38);
		if (restore)
			new (list) c_physics_model_shape_list;
		else
		{
			bool inline_children = (list->children.capacity & 0x7fffffff) <= 4;
			s_list_child *children = inline_children ? list->inline_children :
				(s_list_child *)(*(byte **)(definition + 0x9c)) + child_offset;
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
	long code_offset = 0;
	for (long i = 0; i < *(long *)(definition + 0xa0); i++)
	{
		c_physics_model_shape_tree *tree = (c_physics_model_shape_tree *)(*(byte **)(definition + 0xa4) + i * 0x14);
		if (restore)
			new (tree) c_physics_model_shape_tree;
		else
		{
			s_physics_model_shape_key key = tree->child_key;
			byte *list = *(byte **)(definition + 0x94) + key.index * 0x38;
			byte *code = *(byte **)(definition + 0xac) + code_offset;
			new (tree) c_physics_model_shape_tree(list, code);
			code_offset += (*(long *)(code + 0x20) + 15) & ~15;
		}
	}
	for (long i = 0; i < *(long *)(definition + 0x108); i++)
	{
		byte *entry = *(byte **)(definition + 0x10c) + i * 0x20;
		c_shape_contact_listener *listener = (c_shape_contact_listener *)(entry + 0x14);
		if (restore)
		{
			new (entry) c_shape_pair;
			new (listener) c_shape_contact_listener(0);
		}
		else
		{
			s_physics_model_shape_key key = *(s_physics_model_shape_key *)(entry + 0xc);
			long kind = listener->kind;
			new (entry) c_shape_pair((c_havok_reference_counted *)physics_model_resolve_shape_key(key.type, table, key.index),
				(c_havok_reference_counted *)listener);
			new (listener) c_shape_contact_listener(kind);
		}
	}
}
