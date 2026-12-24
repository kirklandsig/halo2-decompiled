// @flags /O2 /GL-
// Havok (third-party physics library): an object that keeps the object it
// was made for, with one reference.
#include "owned_reference_318b90.h"

// @retail 0x319080
class_319080::class_319080(void *owner)
	: owner(owner)
{
}

class c_kind_319230
{
public:
	virtual ~c_kind_319230();
	virtual void slot_1() = 0;
	virtual void slot_2() = 0;
	virtual void slot_3() = 0;
	virtual void slot_4() = 0;
	virtual void slot_5() = 0;
	virtual long slot_6() = 0;
};

struct s_owner_319230
{
	char unknown0[0x3c];
	c_kind_319230 *field_3c;
	unsigned char field_40;
};

struct s_operand_319230
{
	char unknown0[0x20];
	s_owner_319230 const *owner;
};

struct s_result_319230
{
	unsigned char value;
	s_result_319230(unsigned char v) : value(v) {}
};

class c_query_319230
{
public:
	s_result_319230 function_319230(s_operand_319230 const *a, s_operand_319230 const *b) const;
};

// @retail 0x319230
s_result_319230 c_query_319230::function_319230(s_operand_319230 const *a, s_operand_319230 const *b) const
{
	s_owner_319230 const *first = a->owner;
	s_owner_319230 const *&first_owner = first;
	s_owner_319230 const *second = b->owner;
	unsigned char flag = first_owner->field_40;
	unsigned char &set = flag;
	if (set || second->field_40)
	{
		return s_result_319230(1);
	}
	if (first_owner->field_3c->slot_6() == 6 || second->field_3c->slot_6() == 6)
	{
		return s_result_319230(1);
	}
	return s_result_319230(0);
}
