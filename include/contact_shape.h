/* How collision callbacks find a body, a level surface and its material from a contact shape.
   The level's fixed body represents the surfaces in its collision tree (BSP).
   A contact can involve a child shape. Its parent links lead to the body that owns it. */

#ifndef CONTACT_SHAPE_H
#define CONTACT_SHAPE_H

#include "havok_components.h"
#include "havok_shape_type_names.h"
#include "havok_bsp_surface_shapes.h"

struct s_lookup_source;

/* A physics model shape points back to the tag element that supplies its material and contact
   properties. A contact_exclusion_code of 0xff stands for no exclusion. */
struct s_shape_material
{
	byte unknown00[4];
	short material_index; /* physics model material, NONE if absent */
	short surface_material_index; /* global surface material index */
	long unknown08;
	real friction;
	real restitution;
	byte unknown14[0x1e - 0x14];
	byte contact_exclusion_code;
	byte flags; /* bit 0 excludes a convex child from contact with the fixed BSP body */
};

/* A collision surface (_havok_shape_type_surface) carries zero or a packed surface key. Other shapes carry
   zero, a small number (1 to 16) or a pointer to their material. */
union u_shape_user_data
{
	long value;
	s_shape_material *material;
	struct
	{
		dword index : 16; /* structure surface or geometry instance */
		dword part : 13;  /* surface within the instance */
		dword kind : 3;   /* 1 for a structure surface, 5 for a surface of a geometry instance */
	} surface;
};

/* The part of a physics shape shared by contact callbacks. The type _havok_shape_type_surface identifies
   a collision polygon from a model or the level structure. */
class c_contact_shape_view
{
public:
	enum
	{
		k_shape_user_data_minimum_number = 1,
		k_shape_user_data_maximum_number = 16,
		k_no_contact_exclusion = 0xff
	};

	/* Only type() is called through this view. The placeholders follow the order in c_havok_object_base. */
	virtual void unused_destructor() = 0;
	virtual void unused_copy_name() = 0;
	virtual void unused_set_name() = 0;
	virtual void unused_get_type_descriptor() = 0;
	virtual void unused_add_referenced_object() = 0;
	virtual long type() = 0;

	/* Returns the shape's user data, which can hold a surface key, a small number or a material pointer.
	   Returning a record instead of a plain word matches the original's code, which reads the word
	   again at each use. */
	u_shape_user_data user_data() const { return m_user_data; }
	long size_flags_and_reference_count; /* two words from c_havok_counted_object_base */
	u_shape_user_data m_user_data;
	real radius;
};

/* Contact callbacks walk from the child shape up to the root body. Only the root supplies the
   sweep box, object ID, body type, filter key and entity. Type 1 identifies a rigid body. */
struct s_contact_body_view
{
	c_contact_shape_view *get_shape() const { return shape; }
	c_contact_shape_view *shape;
	long key; /* child key in the parent shape */
	byte *transform;
	s_contact_body_view const *parent; /* null at the root */
	long sweep_box_index; /* Start of s_havok_broadphase_filter_info on the root body. */
	long object_id;
	long type;
	long filter_key;
	hkEntity *entity;
};

/* Returns the global material index of a collision surface. The caller has tested the type, since only
   _havok_shape_type_surface has the fields read here, which lie beyond this view. The material comes from the
   model tag, or from the structure BSP if the surface has no model tag. If both the tag and material indices
   are NONE, returns the default. */
static inline short contact_index_of_material(c_contact_shape_view const *shape)
{
	short index;
	return *havok_surface_get_material_index((s_lookup_source const *)shape, &index);
}

/* Returns the shape's user data as the same word that user_data returns.
   Some places use this form to match the original's code. */
static __forceinline u_shape_user_data contact_shape_word_get(c_contact_shape_view const *shape)
{
	return shape->m_user_data;
}

/* Returns true for a material pointer with a contact_exclusion_code other than 0xff. Position tests
   skip these shapes. Structure shapes and values from 0 through 16 have no material pointer. */
static __forceinline bool contact_shape_has_contact_exclusion(s_contact_body_view const *body)
{
	if (body->get_shape()->type() == _havok_shape_type_surface)
		return false;
	if (!body->get_shape()->user_data().value)
		return false;
	if ((body->get_shape()->user_data().value < c_contact_shape_view::k_shape_user_data_minimum_number ?
		c_contact_shape_view::k_shape_user_data_minimum_number :
		body->get_shape()->user_data().value > c_contact_shape_view::k_shape_user_data_maximum_number ?
		c_contact_shape_view::k_shape_user_data_maximum_number : body->get_shape()->user_data().value) ==
		body->get_shape()->user_data().value)
		return false;
	return body->get_shape()->user_data().material->contact_exclusion_code !=
		c_contact_shape_view::k_no_contact_exclusion;
}

#endif
