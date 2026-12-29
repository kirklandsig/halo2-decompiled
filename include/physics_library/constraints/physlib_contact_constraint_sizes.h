/* The records of a contact constraint: its points, their properties and IDs, the friction
   the points share, and the sizes of the solver rows. s_physlib_contact_constraint_prefix
   holds the records together.
   A contact constraint keeps a stable ID for each point even when its slot changes.
   An island is a group of bodies that the solver handles together. The island adjusts
   the space reserved for solver rows as the pair gains and loses points.
   Each row handles one direction of force or torque. */

#ifndef PHYSLIB_CONTACT_CONSTRAINT_SIZES_H
#define PHYSLIB_CONTACT_CONSTRAINT_SIZES_H

#include "physlib_growable_array.h"
#include <xmmintrin.h>
#include "physlib_object_base.h"
#include "physlib_constraint_types.h"

enum
{
	k_physlib_contact_id_slots = 8,
	k_physlib_contact_property_slots = 4,
	k_physlib_contact_vector_lanes = 4,
	k_physlib_contact_operation_header_bytes = 0x18
};

/* Normal and sliding friction rows each have a linear axis and two angular terms.
   Turning friction uses only the two angular terms. A normal row or the turning friction
   row also adds one word to the operations, the stream that tells the solver how to use
   the rows. */
#define k_contact_linear_row_term_bytes 0x30
#define k_contact_turning_row_term_bytes 0x20
#define k_contact_row_operation_bytes 4

struct s_physlib_event_listener_groups;

typedef s_physlib_constraint_description s_physlib_constraint_parameters;
typedef c_physlib_constraint s_physlib_constraint_prefix;
struct s_physlib_constraint_class;

/* Each contact ID maps to a point index. An entry containing 0xff marks a free ID. */
struct s_physlib_contact_id_array
{
	unsigned char *data;
	long size;
	long capacity_and_flags;

	/* Returns the highest free ID for point_index, appending a new ID if none are free. */
	long allocate(unsigned char point_index);

	/* Appends live IDs in ascending order to an array of unsigned shorts. */
	void collect(s_physlib_growable_array *out) const;
};

struct s_physlib_contact_constraint_prefix;

/* The owner adjusts the solver's storage requirements as constraints or individual points come and go. */
struct s_physlib_constraint_owner
{
	/* The island's deleting destructor occupies this slot. This view never calls it. */
	virtual void unused_deleting_destructor(void *) = 0;
	/* Removes the constraint from the island. The add and remove calls below only adjust solver totals. */
	virtual void remove_constraint(void *constraint) = 0;

	virtual void add(s_physlib_contact_constraint_prefix *constraint,
		const s_physlib_constraint_info *sizes) = 0;
	virtual void remove(s_physlib_contact_constraint_prefix *constraint,
		const s_physlib_constraint_info *sizes) = 0;
};

/* The solver reads the signed surface separation from the fourth lane of position. */
struct s_physlib_solver_contact_point
{
	__m128 position;
	__m128 normal;
};

/* The constraint keeps one property record per point. Removal shifts the properties
   immediately. The next refresh puts the geometry in the same order. */
struct s_physlib_contact_property
{
	float impulse;
	float bias; // Initial bounce distance in world units over one solver substep
	float friction;
	float restitution;
	float unknown_10;
	float distance; // Starts at separation plus bias. The solver clamps the adjusted distance to at most zero.
	unsigned short flags; // A nonzero value makes the solver solve this normal row and the preceding one together
	unsigned short unknown_1a;
};

/* Friction along two tangents and about the normal is shared by the pair. The solver stores
   each impulse beside its bias. A single contact point has no
   turning friction row. The impulse and bias of that row are spin_impulse and angular_bias.
   The constraint aligns this record so s_physlib_contact_friction_state in physlib_solver_rows.cpp
   can read the two tangent arrays as aligned vectors. */
struct s_physlib_contact_solver_data
{
	unsigned long flags; // Bit 2 asks the solver to recompute the turning radius
	float tangent_impulse_a;
	float tangent_bias_a;
	float tangent_impulse_b;
	float tangent_bias_b;
	float spin_impulse;
	float angular_bias;
	float radius; // Mean distance from the contact center
	float tangent_a[k_physlib_contact_vector_lanes];
	float tangent_b[k_physlib_contact_vector_lanes];
};

/* The first part of c_physlib_contact_constraint, up to its properties, as plain data.
   Updates use the arrays through this view, without the virtual functions
   or the array destructors in contact_array_storage.h. */
struct s_physlib_contact_constraint_prefix
{
	char unknown_00[0xc];
	s_physlib_event_listener_groups *first_body;
	s_physlib_event_listener_groups *second_body;
	s_physlib_constraint_owner *owner;
	long priority;
	unsigned long unknown_1c;
	s_physlib_contact_id_array ids;
	unsigned char inline_ids[k_physlib_contact_id_slots];

	/* Geometry is refreshed by ID after a removal. */
	struct point_array
	{
		s_physlib_solver_contact_point *data;
		long size;
		long capacity_and_flags;
	} points;
	/* A modified contact stores a scale for each body's inverse mass and inverse inertia,
	   or a surface velocity pointer and a sign. */
	union
	{
		float scale_a;
		void const *velocity;
	} modifier;
	float scale_b; // Also the sign of a velocity bias
	char unknown_48[8];
	s_physlib_contact_solver_data solver_data;
	s_physlib_contact_property *properties;
	long property_count;
	long property_capacity; // High bit marks storage inside the constraint

	/* Frees the ID and shifts later properties down. Geometry waits for the next refresh. */
	void remove(unsigned short id);

	/* Adds a point and returns its ID. Supplies the addresses of the point and its property record.
	   The caller fills in the geometry and material. Impulse and bias start at zero. */
	long add(s_physlib_solver_contact_point **point, s_physlib_contact_property **property);
};

extern s_physlib_constraint_class g_physlib_constraint_type;

#endif
