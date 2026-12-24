// Bounds and transform volumes consult their listeners before adding a body to the overlap list.
#ifndef HAVOK_OVERLAP_LISTENERS_H
#define HAVOK_OVERLAP_LISTENERS_H

class c_havok_overlap_admission_listener;

// The caller sets this flag if its duplicate check finds the body in the volume.
struct s_havok_prior_overlap_flag
{
	char value;
};

class c_havok_overlap_admission_query
{
public:
	char unknown0[0x3c];
	c_havok_overlap_admission_listener **listeners;
	int listener_count;

	int havok_volume_is_overlap_rejected(long value, s_havok_prior_overlap_flag flag);
};

#endif
