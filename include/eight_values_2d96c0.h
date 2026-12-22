#ifndef EIGHT_VALUES_2D96C0_H
#define EIGHT_VALUES_2D96C0_H
// Havok (third-party physics library): a reference-counted object holding
// eight values, built from a structure or from eight arguments.
#include "kind_object_3192b0.h"

struct s_2da050;
void __cdecl function_2da050(s_2da050 *block);

typedef void (__cdecl *descriptor_callback)();

struct values_2d96c0
{
	long value_0;
	descriptor_callback const *value_4;
	long value_8;
	long value_c;
	long value_10;
	long value_14;
	long value_18;
	long value_1c;
};

struct object_4801ac;
struct s_2d95e0_entry;

// Both constructors install the ten-slot descriptor table at 0x411e40.
class eight_values_2d96c0 : public kind_reference_3192b0
{
public:
	REFERENCED_NEW_WITH_RELEASE(0x19, s_2da050, function_2da050)

	virtual unsigned int v1(char *buffer, unsigned int size) { return function_2d95a0(buffer, size); }
	virtual void v2(char const *) {}
	virtual void *v3() { return function_2da040(); }
	virtual void v4(dword) {}
	virtual long function_2d95d0() const;
	virtual long item_at(int index);
	virtual int get_item_count();
	virtual s_2d95e0_entry *get_entry(int index);
	virtual int get_entry_count();

	unsigned int function_2d95a0(char *buffer, unsigned int size) const;
	object_4801ac *function_2da040();

	union { long field_8; char const *text; };
	union { long field_c; eight_values_2d96c0 *parent; };
	descriptor_callback const *field_10;
	long field_14;
	union { long field_18; long *items; };
	union { long field_1c; int item_count; };
	union { long field_20; s_2d95e0_entry *entries; };
	union { long field_24; int entry_count; };

	eight_values_2d96c0(values_2d96c0 const &values);
	eight_values_2d96c0(long a, long b, descriptor_callback const *c, long d, long e, long f, long g, long h);
};

struct s_2d95e0_entry
{
	char const *name;
	void const *type_info;
	unsigned short type;
	unsigned short element_type;
	unsigned short flags;
	unsigned short offset;
};

typedef char assert_descriptor_entry_size[sizeof(s_2d95e0_entry) == 16 ? 1 : -1];

#endif
