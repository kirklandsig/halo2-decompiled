/* Bounds and transform volumes consult their listeners on entry and report membership on removal. */

#ifndef HAVOK_OVERLAP_LISTENERS_H
#define HAVOK_OVERLAP_LISTENERS_H

class c_havok_overlap_admission_listener;

/* Set only if the caller checked for duplicates and found this body. An unchecked body gets zero. */
struct s_havok_prior_overlap_flag
{
	char value;
};

/* View of a query volume's overlap listeners. Null entries are skipped. */
class c_havok_overlap_admission_query
{
public:
	char unknown0[0x3c];
	c_havok_overlap_admission_listener **listeners;
	int listener_count;

	/* Ask the listeners whether to reject the body and return their final answer, nonzero to reject.
	   Ask from last to first. Only duplicates found by the caller start out rejected.
	   The caller still skips a known duplicate even if a listener accepts it. */
	int havok_volume_is_overlap_rejected(long body, s_havok_prior_overlap_flag already_present);
};

class c_havok_volume_overlap_list;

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
	c_havok_volume_overlap_list *source;
	long body;
	bool was_present;
};

/* The first entry asks about a body on entry, as in c_havok_overlap_admission_listener. */
class c_havok_overlap_removal_listener
{
public:
	virtual void ask() = 0;
	virtual void notify(s_havok_volume_removal_event *event) = 0;
};

/* Both kinds of volume store their listeners here. The body list follows the box or the placed shape. */
class c_havok_volume_overlap_list
{
public:
	char unknown0[0x3c];
	c_havok_overlap_removal_listener **listeners;
	int listener_count;

	void havok_volume_notify_body_removal(long body, s_havok_overlap_membership_flag was_present);
};

#endif
