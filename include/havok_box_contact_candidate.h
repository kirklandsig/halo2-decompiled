#ifndef HAVOK_BOX_CONTACT_CANDIDATE_H
#define HAVOK_BOX_CONTACT_CANDIDATE_H

#include <xmmintrin.h>

/* A face contact gives one corner in both frames. kind is the face axis (0 to 2 on the first
   box, 3 to 5 on the second). face_sign points from the first center toward the second.
   For edges, the search puts directions in both point fields to select the two edge keys.
   For a new edge pair the distance test replaces first_point with the closest point on
   the first edge and sets normal in that box's frame. second_point keeps its direction. */
struct s_havok_box_contact_candidate
{
	__m128 first_point;
	__m128 second_point;
	__m128 normal;
	float face_sign;
	float separation;
	unsigned short kind;
	unsigned short second_edge_key;
};

#endif
