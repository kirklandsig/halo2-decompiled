/* The shapes and bodies of a collision contact as the game's contact callbacks read them
   (havok_contact_queries.cpp, havok_contact_properties.cpp and havok_world.cpp). */

#ifndef CONTACT_SHAPE_H
#define CONTACT_SHAPE_H

#include "havok_components.h"

/* The material that a shape can point at. A contact_exclusion_code of 0xff stands for none. */
struct s_shape_material
{
	byte unknown00[6];
	short material;
	long unknown08;
	real friction;
	real restitution;
	byte unknown14[0x1e - 0x14];
	byte contact_exclusion_code;
	byte flags;
};

/* The word that the game keeps with a shape: nothing (0), a small number (1 to 16), a pointer to a material
   or, on a structure shape (type 0x18), a surface packed into its bits. */
union u_shape_user_data
{
	long value;
	s_shape_material *material;
	struct
	{
		dword index : 16;
		dword part : 13;
		dword kind : 3;
	} surface;
};

/* A shape of the physics library. type is 0x18 for the shape of the level structure. */
class c_contact_shape_view
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual long type() = 0;
	/* Returns a record and not a plain word to match the original's code, which reads the word again at each
	   use. */
	u_shape_user_data user_data() const { return m_user_data; }
	long unknown04;
	u_shape_user_data m_user_data;
	real radius;
};

/* The material index of the surface of a structure shape. */
struct s_lookup_source;
short *havok_surface_get_material_index(s_lookup_source const *source, short *result);
static inline short contact_index_of_material(c_contact_shape_view const *shape)
{
	short index;
	return *havok_surface_get_material_index((s_lookup_source const *)shape, &index);
}

/* The same word as user_data. Some places use this form to match the original's code. */
static __forceinline u_shape_user_data contact_shape_word_get(c_contact_shape_view const *shape)
{
	return shape->m_user_data;
}

/* One level of a body in a contact: a shape, its key in the shape above it, and that shape's level as
   parent. The last level, without a parent, is the body itself; of type 1 it is a rigid body, and entity is
   that body. */
struct s_contact_body_view
{
	c_contact_shape_view *get_shape() const { return shape; }
	c_contact_shape_view *shape;
	long key;
	byte *transform;
	s_contact_body_view const *parent;
	byte unknown10[8];
	long type;
	long filter_key;
	hkEntity *entity;
};

/* Returns true for a material pointer with a contact_exclusion_code other than 0xff. Position tests
   skip these shapes. Structure shapes and values from 0 through 16 have no material pointer. */
static __forceinline bool contact_shape_has_material(s_contact_body_view const *body)
{
	if (body->get_shape()->type() == 0x18)
		return false;
	if (!body->get_shape()->user_data().value)
		return false;
	if ((body->get_shape()->user_data().value < 1 ? 1 :
		body->get_shape()->user_data().value > 16 ? 16 : body->get_shape()->user_data().value) ==
		body->get_shape()->user_data().value)
		return false;
	return body->get_shape()->user_data().material->contact_exclusion_code != 0xff;
}

#endif
