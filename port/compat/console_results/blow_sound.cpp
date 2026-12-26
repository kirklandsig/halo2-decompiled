// A blow on a collection of shapes takes its sound from the first child's material. Check that the two virtual
// calls pass the child key and the buffer in the right argument slots.

#include "../../../src/physics_model_shapes.cpp"
#include "check.h"

s_tag_instance *g_tag_instances;
static void *port_given;
static long port_asked_key;

s_global_material *global_material_get_by_key(long key) { return (s_global_material *)key; }

/* Match the virtual function slots of a shape collection. The empty functions keep the other slots in place. */
struct s_port_shape
{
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
	virtual long first_key() const { return 0x1234; }
	virtual unsigned long next_key(unsigned long key) const { return NONE; }
	virtual void const *make_shape(unsigned long key, void *buffer) const
	{
		port_asked_key = key;
		port_given = buffer;
		return child;
	}
	long field_4;
	byte *user;
	s_port_shape *child;
	long shape_kind;
};

/* Makes a test shape in the caller's storage. Placement new sets up its virtual table. */
static s_port_shape *port_shape(void *place, long kind, byte *user, s_port_shape *child)
{
	s_port_shape *shape = ::new (place) s_port_shape;

	shape->shape_kind = kind;
	shape->user = user;
	shape->child = child;
	return shape;
}

static void port_test(void)
{
	static long places[2][16], definition[32], body[36], material[2], entries[6] = { 11, 22, 33, 44, 55, 66 };
	static s_tag_instance tags[1];
	short index = -7;

	((short *)material)[2] = 1; /* The second three-word entry has material key 55. */
	((short *)material)[3] = 9; /* The surface material index is returned separately. */
	s_port_shape *child = port_shape(places[0], 7, (byte *)material, NULL);
	body[0x38 / 4] = (long)port_shape(places[1], 2, NULL, child);
	definition[0x3c / 4] = (long)body;
	definition[0x44 / 4] = (long)entries;
	tags[0].bytes = (byte *)definition;
	g_tag_instances = tags;

	long const key = physics_model_get_body_material(0, 0, &index);
	printf("the material is %ld with the index %d; the child asked for is %#lx, its room %s\n",
		key, index, port_asked_key, port_given ? "given" : "not given");
	port_check(port_asked_key == 0x1234 && port_given, "the first child is made in the room meant for it");
	port_check(key == 55 && index == 9, "and its material is the one found");
}
