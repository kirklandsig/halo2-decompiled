/* The overlap listeners of query volumes. A query volume is a box or a placed shape that keeps a list of the
   bodies overlapping it.
   Both kinds, called bounds volumes and transform volumes in the source, ask their listeners when a body enters
   and tell them when it leaves whether the list had it. */

#ifndef HAVOK_OVERLAP_LISTENERS_H
#define HAVOK_OVERLAP_LISTENERS_H

class c_havok_overlap_admission_listener;

/* Whether the volume's list already has the body.
   Set only if the caller checked for duplicates and found this body. An unchecked body gets zero. */
struct s_havok_prior_overlap_flag
{
	char value;
};

/* View of a query volume's overlap listeners for a body that enters. Null entries are skipped. */
class c_havok_overlap_admission_query
{
public:
	char world_object[0x3c]; /* The base c_havok_world_shape_owner in havok_shape_owner.h. */
	c_havok_overlap_admission_listener **listeners;
	int listener_count;

	/* Ask the listeners whether to reject the body and return their final answer, nonzero to reject.
	   Ask from last to first. Only duplicates found by the caller start out rejected.
	   The caller still skips a known duplicate even if a listener accepts it. */
	int havok_volume_is_overlap_rejected(long body, s_havok_prior_overlap_flag already_present);
};

class c_havok_volume_removal_listeners;

/* Listeners receive a copy of the membership flag from before removal. */
struct s_havok_overlap_membership_flag
{
	bool value;

	s_havok_overlap_membership_flag(bool value_)
	{
		value = value_;
	}
	s_havok_overlap_membership_flag(s_havok_overlap_membership_flag const &other)
	{
		value = other.value;
	}
};

/* Address of the departing body, and whether it was in the volume's list. A body that was refused
   on entry leaves with was_present clear. */
struct s_havok_volume_removal_event
{
	c_havok_volume_removal_listeners *source;
	long body;
	bool was_present;
};

/* The same listener as the code that removes a body sees it. notify tells it that a body leaves.
   The first entry asks about a body on entry, as in c_havok_overlap_admission_listener in
   src/havok_overlap_admission.cpp. Its parameter is left out here because removal never calls it. */
class c_havok_overlap_removal_listener
{
public:
	virtual void ask() = 0;
	virtual void notify(s_havok_volume_removal_event *event) = 0;
};

/* View of a query volume's overlap listeners for a body that leaves. Both kinds of volume store their listeners
   here. The body list follows the box or the placed shape. */
class c_havok_volume_removal_listeners
{
public:
	char world_object[0x3c]; /* The base c_havok_world_shape_owner in havok_shape_owner.h. */
	c_havok_overlap_removal_listener **listeners;
	int listener_count;

	/* Tells the listeners, from last to first, that the body leaves. was_present says whether the list has it. */
	void havok_volume_notify_body_removal(long body, s_havok_overlap_membership_flag was_present);
};

#endif
