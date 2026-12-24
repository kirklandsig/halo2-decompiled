#ifndef ACTOR_FIRING_POSITION_REQUEST_H
#define ACTOR_FIRING_POSITION_REQUEST_H

#include <string.h>

/* a candidate place firing_position_collect_candidates lists for an actor (0x78 bytes) */
struct s_firing_position_candidate_view
{
	byte unknown00[0xc];
	point3f point;
	byte unknown18[0x30 - 0x18];
	real distance_squared;
	byte unknown34[0x78 - 0x34];
};

/* what the actor looks for (0x758 bytes; the first word is its kind) */
struct s_firing_position_request
{
	short type;
	byte unknown002[0x8 - 0x2];
	real unknown008;
	real unknown00c;
	real unknown010;
	byte unknown014;
	bool unknown015;
	byte unknown016[0x18 - 0x16];
	union
	{
		/* retail keeps requests 8 byte aligned on the stack */
		__int64 unknown018;
		struct
		{
			byte unknown018_[4];
			real maximum_distance;
		};
	};
	byte unknown020[0x46 - 0x20];
	bool unknown046;
	byte unknown047;
	real pull_weight;
	real attractor_radius;
	bool unknown050;
	bool unknown051;
	byte unknown052;
	bool unknown053;
	bool unknown054;
	bool unknown055;
	bool unknown056;
	bool unknown057;
	bool unknown058;
	byte unknown059;
	bool unknown05a;
	bool unknown05b;
	byte unknown05c[0x618 - 0x5c];
	bool has_point;
	byte unknown619[0x620 - 0x619];
	point3f point;
	byte unknown62c[0x64c - 0x62c];
	long node_index;
	byte location[0x660 - 0x650];
	byte unknown660[0x664 - 0x660];
	long prop_index;
	byte unknown668[0x698 - 0x668];
	bool unknown698;
	byte unknown699;
	short unknown69a;
	bool unknown69c;
	byte unknown69d[0x6a0 - 0x69d];
	/* what the search has already visited (0x29db90 adds to it) */
	byte history[0xb6];
	byte unknown756[0x758 - 0x756];
};

/* the defaults of a request (inlined by its users) */
inline void request_initialize(s_firing_position_request *request)
{
	memset(request, 0, sizeof(*request));
	request->unknown015 = true;
	request->unknown69a = 1;
	request->unknown698 = true;
}

short __stdcall firing_position_collect_candidates(long actor_index, s_firing_position_candidate_view *entries, long maximum_count, s_firing_position_request const *request);
/* picks the reference the actor should follow, or g_firing_position_none */
s_reference actor_find_firing_position(long actor_index, s_firing_position_request const *request, s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *unknown3);

#endif
