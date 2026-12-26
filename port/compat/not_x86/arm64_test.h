/* Both sides of the ARM64 test use these records and argument lists.
   Game code stores pointers directly. Native C stores the same four
   bytes as an unsigned integer. */
#ifndef PORT_ARM64_TEST_H
#define PORT_ARM64_TEST_H

#ifdef __cplusplus
#define ADDRESS(type) type *
#define SIDE extern "C"
#else
#define ADDRESS(type) unsigned int
#define SIDE extern
#endif

struct test_record
{
	int key;
	ADDRESS(struct test_record) next;
	ADDRESS(const char) text;
};

/* Both sides collect the 13 TEST_VALUES arguments here for comparison.
   The call passes some arguments in registers and others on the stack. */
struct test_values
{
	double real8;
	long long whole8;
	int whole, before_last;
	unsigned int count;
	float real4;
	ADDRESS(const void) address;
	int narrow[5]; /* bool, signed char, unsigned char, short, unsigned short, each widened */
	int last;
};

/* bool is _Bool in C */
#ifdef __cplusplus
#define TEST_BOOL bool
#else
#define TEST_BOOL _Bool
#endif
#define TEST_VALUES TEST_BOOL a, signed char b, float c, unsigned char d, short e, long long f, \
	unsigned short g, double h, int i, unsigned int j, const void *k, int l, int m

struct test_three { float x, y, z; };
struct test_two { int a, b; };
struct test_ten { int a[10]; };

#endif
