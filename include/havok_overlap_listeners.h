/* Bounds and transform volumes consult their listeners before adding a body to the overlap list. */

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

	/* Ask from last to first, starting with duplicates rejected. Return the final answer, nonzero to reject.
	   The caller still skips a known duplicate even if a listener accepts it. */
	int havok_volume_is_overlap_rejected(long body, s_havok_prior_overlap_flag already_present);
};

#endif
