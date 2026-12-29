/* How collision callbacks find a body, a level surface and its material from a contact shape.
   The level's fixed body represents the surfaces in its collision tree (BSP).
   A contact can involve a child shape. Its parent links lead to the body that owns it. */

#ifndef CONTACT_SHAPE_H
#define CONTACT_SHAPE_H

#include "physlib_components.h"
#include "physlib_shape_type_names.h"
#include "physlib_bsp_surface_shapes.h"

struct s_surface_material_view;

/* The material and contact properties of a shape in a physics model. The shape points back to this element of
   the tag. A contact_exclusion_code of 0xff (k_no_contact_exclusion below) stands for no exclusion. */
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
	byte flags; /* k_physlib_material_excludes_bsp_flag */
};

/* Keeps a convex shape out of contact with the level's fixed body. */
enum { k_physlib_material_excludes_bsp_flag = 1 };

/* What a shape says about itself in its one word of user data. A collision surface (_physlib_shape_type_surface)
   carries zero or a packed surface key. Other shapes can carry zero, a shape number (1 to 16) or a pointer to
   their material. The level tree and its wrapper carry a marker. Scenery transforms carry packed keys.
   In the ground queries of vehicles, the number on a multisphere can select the group of eight results
   for its spheres. See c_query_batch_collector::collect in physlib_contact_queries.cpp. */
union u_shape_user_data
{
	long value;
	s_shape_material *material;
	struct
	{
		dword index : 16; /* structure surface or geometry instance */
		dword part : 13;  /* surface within the instance */
		dword kind : 3;   /* _level_key_kind_structure_surface or _level_key_kind_instance_surface
		                     (physlib_bsp_surface_keys.h) */
	} surface;
};

/* The part of a physics shape shared by contact callbacks. The type _physlib_shape_type_surface identifies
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

	/* Only type() is called through this view. The placeholders follow the order in c_physlib_object_base. */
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
	long size_flags_and_reference_count; /* two words from c_physlib_counted_object_base */
	u_shape_user_data m_user_data;
	real radius;
};

/* One link of the chain from a child shape up to the body that owns it. Contact callbacks walk it to the root.
   Only the root supplies the sweep box, object ID, body type, filter key and entity. */
struct s_contact_body_view
{
	c_contact_shape_view *get_shape() const { return shape; }
	c_contact_shape_view *shape;
	long key; /* child key in the parent shape */
	byte *transform;
	s_contact_body_view const *parent; /* null at the root */
	long sweep_box_index; /* Start of s_physlib_broadphase_filter_info on the root body. */
	long object_id;
	long type; /* _physlib_collidable_kind_rigid_body (boundary_overlap_listener.h) for a rigid body */
	long filter_key;
	c_physlib_entity_view *entity;
};

/* Returns the global material index of a collision surface. The caller has tested the type, since only
   _physlib_shape_type_surface has the fields read here, which lie beyond this view. The material comes from the
   model tag, or from the structure BSP if the surface has no model tag. If both the tag and material indices
   are NONE, returns the default. */
static inline short contact_index_of_material(c_contact_shape_view const *shape)
{
	short index;
	return *physlib_surface_get_material_index((s_surface_material_view const *)shape, &index);
}

/* Returns the shape's user data as the same word that user_data returns.
   Some places use this form to match the original's code. */
static __forceinline u_shape_user_data contact_shape_word_get(c_contact_shape_view const *shape)
{
	return shape->m_user_data;
}

/* Returns true if the body's shape has a material with a contact_exclusion_code other than 0xff. Position
   tests skip these shapes. Vehicle ground queries skip them only if the hit body has a component.
   Structure shapes and values from 0 through 16 have no material pointer and give false. */
static __forceinline bool contact_shape_has_contact_exclusion(s_contact_body_view const *body)
{
	if (body->get_shape()->type() == _physlib_shape_type_surface)
		return false;
	if (!body->get_shape()->user_data().value)
		return false;
	// Clamp the value to the range of the shape numbers. If it stays the same, it is a number and no pointer.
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
