// An obstacle smash looks up the impact material in the striking biped's physics model.
// The main rigid body of the target's root object supplies its first model body index. For a collection,
// the first child's surface material index helps select the sound. The game asks the collection
// for the first child's key and then for that child. Check that the second virtual call passes the key and
// the buffer in the right argument slots.

#include "../../../src/physics/physics_model_shapes.cpp"
#include "check.h"

s_tag_instance *g_tag_instances;
static bool port_child_buffer_given;
static long port_asked_key;
static long const port_first_child_key = 0x1234;

/* Every key but zero names a global material here. The game only asks whether the result is null. */
s_global_material *global_material_get_by_key(long key) { return (s_global_material *)key; }

/* Match the virtual function slots of a shape collection. The empty functions keep the other slots in place. */
struct s_port_shape
{
	s_port_shape(long kind, s_shape_material_indices *material, s_port_shape *first_child)
		: size_and_reference_count(0), user(material), child(first_child), shape_kind(kind) {}

	virtual void v0() {}
	virtual void v1() {}
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual long kind() const { return shape_kind; }
	virtual void v6() {}
	virtual void v7() {}
	virtual void v8() {}
	virtual void v9() {}
	virtual long child_count() { return 2; }
	virtual long first_key() const { return port_first_child_key; }
	virtual unsigned long next_key(unsigned long key) const { return NONE; }
	virtual void const *get_child(unsigned long key, void *buffer) const
	{
		port_asked_key = key;
		port_child_buffer_given = buffer != NULL;
		return child;
	}
	long size_and_reference_count;
	s_shape_material_indices *user;
	s_port_shape *child;
	long shape_kind;
};

static void port_test(void)
{
	static s_shape_material_indices material;
	static s_physics_model_material entries[] = { { 11, 22, 33 }, { 44, 55, 66 } };
	static s_physics_rigid_body body;
	static s_physics_model_tag definition;
	static s_tag_instance tags[1];
	short index = -7;

	material.material_index = 1; /* The second entry has global material key 55. */
	material.surface_material_index = 9; /* The surface material index is returned separately. */
	s_port_shape child(_physlib_shape_type_capsule, &material, NULL);
	s_port_shape collection(_physlib_shape_type_collection, NULL, &child);
	body.shape = &collection;
	definition.rigid_bodies = &body;
	definition.materials = entries;
	tags[0].bytes = (byte *)&definition;
	g_tag_instances = tags;

	long const key = physics_model_get_body_material(0, 0, &index);
	printf("material %ld, surface index %d, child key %#lx, buffer %s\n",
		key, index, port_asked_key, port_child_buffer_given ? "given" : "not given");
	port_check(port_asked_key == port_first_child_key && port_child_buffer_given,
		"the child lookup receives the first key and a nonnull buffer");
	port_check(key == 55 && index == 9, "and its material is the one found");
}
