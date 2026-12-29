/* The overlap listeners of query volumes. A query volume is a box or a placed shape that keeps a list of the
   bodies overlapping it.
   Both kinds, called bounds volumes and transform volumes in the source, ask their listeners when a body enters
   and tell them when it leaves whether the list had it. Transform volumes ignore bodies without a shape. */

#ifndef PHYSLIB_OVERLAP_LISTENERS_H
#define PHYSLIB_OVERLAP_LISTENERS_H

class c_physlib_overlap_admission_listener;

/* Whether the volume's list already has the body.
   Set only if the caller checked for duplicates and found this body. An unchecked body gets zero. */
struct s_physlib_prior_overlap_flag
{
	char value;
};

/* View of a query volume's overlap listeners for a body that enters. Null entries are skipped. */
class c_physlib_overlap_admission_query
{
public:
	char world_object[0x3c]; /* The base c_physlib_world_shape_owner in physlib_shape_owner.h. */
	c_physlib_overlap_admission_listener **listeners;
	int listener_count;

	/* Ask the listeners whether to reject the body and return their final answer, nonzero to reject.
	   Ask from last to first. Only duplicates found by the caller start out rejected.
	   The caller still skips a known duplicate even if a listener accepts it. */
	int physlib_volume_is_overlap_rejected(long body, s_physlib_prior_overlap_flag already_present);
};

class c_physlib_volume_removal_listeners;

/* Listeners receive a copy of the membership flag from before removal. */
struct s_physlib_overlap_membership_flag
{
	bool value;

	s_physlib_overlap_membership_flag(bool value_)
	{
		value = value_;
	}
	s_physlib_overlap_membership_flag(s_physlib_overlap_membership_flag const &other)
	{
		value = other.value;
	}
};

/* Address of the departing body, and whether it was in the volume's list. A body that was refused
   on entry leaves with was_present clear. */
struct s_physlib_volume_removal_event
{
	c_physlib_volume_removal_listeners *source;
	long body;
	bool was_present;
};

/* The removal code sees the same listener that src/physics_library/query_volumes/physlib_overlap_admission.cpp calls
   c_physlib_overlap_admission_listener. notify tells it that a body leaves.
   ask handles entry. Its parameter is left out here because removal never calls it. */
class c_physlib_overlap_removal_listener
{
public:
	virtual void ask() = 0;
	virtual void notify(s_physlib_volume_removal_event *event) = 0;
};

/* View of a query volume's overlap listeners for a body that leaves. Both kinds of volume store their listeners
   here. The body list follows the box or the placed shape. */
class c_physlib_volume_removal_listeners
{
public:
	char world_object[0x3c]; /* The base c_physlib_world_shape_owner in physlib_shape_owner.h. */
	c_physlib_overlap_removal_listener **listeners;
	int listener_count;

	/* Tells the listeners, from last to first, that the body leaves. was_present says whether the list has it. */
	void physlib_volume_notify_body_removal(long body, s_physlib_overlap_membership_flag was_present);
};

#endif
