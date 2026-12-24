#ifndef HAVOK_CONSTRAINT_AGGREGATE_H
#define HAVOK_CONSTRAINT_AGGREGATE_H
// Havok (third-party physics library): the contact constraint of two bodies with its points and their
// properties, the owner of a constraint, which keeps count of the solver space that it needs, and an empty
// settings base.
#include "havok_growable_array.h"
#include <xmmintrin.h>
#include "havok_bsp_surface_keys.h"
#include "havok_entity_listeners.h"

struct s_havok_constraint_owner;
struct s_havok_event_listener_groups;

#include "havok_constraint_types.h"
typedef s_havok_constraint_description s_havok_constraint_parameters;
typedef c_havok_constraint s_havok_constraint_prefix;
struct s_havok_constraint_class;
extern s_havok_constraint_class g_havok_constraint_type;

// Does nothing and returns the object. Several constructors call it.
void *__fastcall havok_noop_constructor(void *object);
// The empty base of the settings of the deactivators, which put bodies to sleep.
struct s_havok_constraint_aggregate
{
	s_havok_constraint_aggregate();
};

// The space that a constraint needs in the solver's buffers, in bytes, and the number of its results. The
// same layout as s_havok_constraint_info.
struct s_havok_constraint_sizes
{
	long total;
	long term_bytes;
	long op_bytes;
	long results;
};

// The place of each contact point in the point array, by the id of the point; 0xff marks a free id.
struct s_havok_contact_id_array
{
	unsigned char *data;
	long size;
	long capacity_and_flags;
	long allocate(unsigned char value);
};
struct s_havok_contact_constraint_prefix;

// What owns a constraint. It is told when a constraint, or one more part of it, comes or goes, and how much
// space that takes.
struct s_havok_constraint_owner
{
	virtual void slot0(void *) = 0;
	virtual void slot1(void *) = 0;
	virtual void add(s_havok_contact_constraint_prefix *, const s_havok_constraint_sizes *) = 0;
	virtual void remove(s_havok_contact_constraint_prefix *, const s_havok_constraint_sizes *) = 0;
};

// The fourth number of position is the distance between the surfaces.
struct s_havok_solver_contact_point
{
	__m128 position;
	__m128 normal;
};
struct s_havok_contact_property
{
	float impulse;
	float bias;
	unsigned char unknown_08[16];
	unsigned short flags;
	unsigned short unknown_1a;
};
struct s_havok_contact_solver_data
{
	unsigned long flags;
	unsigned char unknown_04[0x3c];
};

// a contact constraint, c_havok_contact_constraint, by its data alone
struct s_havok_contact_constraint_prefix
{
	char unknown_00[0xc];
	s_havok_event_listener_groups *first_body;
	s_havok_event_listener_groups *second_body;
	s_havok_constraint_owner *owner;
	char unknown_18[8];
	s_havok_contact_id_array ids;
	char unknown_2c[8];
	struct point_array
	{
		s_havok_solver_contact_point *data;
		long size;
		long capacity_and_flags;
	} points;
	char unknown_40[0x10];
	s_havok_contact_solver_data solver_data;
	s_havok_contact_property *properties;
	long property_count;
	long property_capacity;
	void remove(unsigned short id);
	long add(s_havok_solver_contact_point **point, s_havok_contact_property **property);
};
#endif
