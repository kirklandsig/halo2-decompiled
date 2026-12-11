#ifndef SPHERE_PAIR_2EF970_H
#define SPHERE_PAIR_2EF970_H
#include "pair_query_2f4380.h"

struct body_2efc80;
class collector_2efc80;
struct body_2ef9a0;
struct input_2ef9a0;
class collector_2ef9a0;
struct body_2efe60;
struct input_2efe60;
struct contact_2efe60;
struct results_2efe60;

class owner_2efe60
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(body_2efe60 const *a, body_2efe60 const *b, input_2efe60 const *input, contact_2efe60 *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

class __declspec(novtable) valued_2ef970 : public class_2fec10
{
public:
	valued_2ef970(long value_) : value(value_) {}
	union { long value; owner_2efe60 *owner; };
};

class indexed_2ef970 : public valued_2ef970
{
public:
	REFERENCED_NEW_2D88A0(0x1a)

	union { short index; unsigned short id; };

	indexed_2ef970(long value_) : valued_2ef970(value_), index(-1) {}
	virtual void get_penetrations(body_2efc80 const *a, body_2efc80 const *b, void const *input, collector_2efc80 *collector);
	virtual void get_closest_points(body_2ef9a0 const *a, body_2ef9a0 const *b, input_2ef9a0 const *input, collector_2ef9a0 *collector);
	virtual void cast_pair(void const *a, void const *b, void const *input, void *collector, void *start)
	{
		function_2fec10(a, b, input, collector, start);
	}
	virtual void process_contacts(body_2efe60 const *a, body_2efe60 const *b, input_2efe60 const *input, results_2efe60 *out);
	virtual void cleanup();
	virtual void is_symmetric(bool *result) { *result = false; }
	virtual void update_filter(void const *a, void const *b, void const *input) { function_2dae30(a, b, input); }

	void slot0(int flags)
	{
		if (flags & 1)
			delete this;
		else
			this->~indexed_2ef970();
	}
};

typedef char assert_sphere_pair_size[(sizeof(indexed_2ef970) == 0x10) ? 1 : -1];
#endif
