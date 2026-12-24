#ifndef HAVOK_OVERLAP_LISTENERS_H
#define HAVOK_OVERLAP_LISTENERS_H
// Havok (third-party physics library): an object that asks its listeners about
// an event (src/havok_overlap_admission.cpp).

class c_havok_overlap_admission_listener;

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
