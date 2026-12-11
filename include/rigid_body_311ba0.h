#ifndef RIGID_BODY_311BA0_H
#define RIGID_BODY_311BA0_H
#include "tagged_objects_2e4ff0.h"

class part_311940;
class typed_311410;

// the object: built on the one 0x30beb0 builds
class c_311ba0 : public class_30bf50
{
public:
	c_311ba0(s_311340 const *description);
	virtual ~c_311ba0();
	virtual void *v3();

	char unknown4[8 - 4];
	void *world;
	void *shape;
	long unknown10;
	char *field_14;
	char unknown18[0x3c - 0x18];
	union { part_311940 *part; typed_311410 *field_3c; };
	bool kind_7;
	char unknown41[3];
	void *group;
	char unknown48[4];
	long field_4c;
	long field_50;
	char unknown54[0xa0 - 0x54];

	// 0x30bc60 called when 0x30bc40 says false and field_44 is set
	void activate_if_inactive_311ba0();
};

#endif
