#ifndef PROP_TRACKING_SAMPLES_H
#define PROP_TRACKING_SAMPLES_H

#include "props.h"
#include "object_queries.h"

struct s_prop_motion_sample
{
	point3f sight_point;
	point3f position;
	byte field_18[0xc];
	s_location location;
	vector3f velocity;
};

struct s_actor_perception_origin
{
	byte field_0[0xc];
	point3f position;
	byte field_18[0x20];
};

bool __stdcall actor_get_perception_origin(long arg_0, s_actor_perception_origin *arg_1, point3f const *arg_2);
void __stdcall prop_ref_update_tracking(long arg_0, long arg_1, s_actor_perception_origin *arg_2, s_prop_motion_sample *arg_3, bool arg_4);
real __stdcall actor_score_target(long actor_index, long prop_index);

#endif
