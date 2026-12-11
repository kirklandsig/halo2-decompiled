#ifndef RAY_PART_QUERIES_H
#define RAY_PART_QUERIES_H

struct body_2f89b0;
class collector_2f89b0;
class class_2f8970_owner;
struct s_2f8970_entry;

class rays_convex_2f89b0
{
public:
	void function_2f89b0(body_2f89b0 const *a, body_2f89b0 const *b, void const *input, collector_2f89b0 *collector);
};

class class_2f8970
{
public:
	virtual void slot0(int flags) = 0;

	long field_4;
	class_2f8970_owner *owner;
	s_2f8970_entry *entries;
	int count;

	void function_2f8970();
};

#endif
