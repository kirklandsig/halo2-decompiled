/* CONTACT_SHAPE.H: the shapes and bodies of a collision contact as the game's contact callbacks read them
   (src/havok_contact_queries.cpp, src/havok_contact_properties.cpp, src/havok_world.cpp) */

#ifndef CONTACT_SHAPE_H
#define CONTACT_SHAPE_H

#include "havok_components.h"

/* the material a shape can point at */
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

/* the word the game keeps with a shape: nothing (0), a small number (1 to 16), a pointer to a material or, on a
   structure shape (type 0x18), the packed index of a surface */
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

class c_contact_shape_view
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual long type() = 0;
	/* handed out as a record, not as a plain word: each use then reads it again, as retail does in 0x1822f0,
	   havok_get_contact_material, 0x1c32d0, 0x1c5400 and 0x1d4880 */
	u_shape_user_data user_data() const { return m_user_data; }
	long unknown04;
	u_shape_user_data m_user_data;
	real radius;
};

/* the material index of a structure shape */
struct s_lookup_source;
short *havok_surface_get_material_index(s_lookup_source const *source, short *result);
static inline short contact_index_of_material(c_contact_shape_view const *shape)
{
	short index;
	return *havok_surface_get_material_index((s_lookup_source const *)shape, &index);
}

/* the same word through a function; which of the two getters a place in 0x1822f0 uses is for the match only */
static __forceinline u_shape_user_data contact_shape_word_get(c_contact_shape_view const *shape)
{
	return shape->m_user_data;
}

struct s_contact_body_view
{
	/* the shape at this level of the body */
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

/* true when the shape of the body points at a material whose byte 0x1e is set (0x1822f0, 0x1c5400 and 0x1d4880
   expand it) */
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
