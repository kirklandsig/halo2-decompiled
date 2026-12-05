#ifndef SINGLE_CONTACT_PAIR_H
#define SINGLE_CONTACT_PAIR_H
#include "shape_pair_queries.h"

struct kept_contact_2f0100;
class contact_owner_2f0100
{
public:
	virtual void slot_0() {}
	virtual unsigned short add_contact(void const *a, void const *b, void const *input, kept_contact_2f0100 *contact) { return 0; }
	virtual void release_id(unsigned short id) {}
};

// Both single-contact agents have their manager at +8 and the contact ID at +0xc.
class class_2f0070
{
public:
	virtual void slot0(int flags) = 0;
	long field_4;
	contact_owner_2f0100 *owner;
	unsigned short id;
	void function_2f0070();
};

class __declspec(novtable) c_single_contact_pair : public c_shape_pair_queries
{
public:
	explicit c_single_contact_pair(long value) : c_shape_pair_queries(value) {}
	virtual void cleanup() { ((class_2f0070 *)this)->function_2f0070(); }
};
#endif
