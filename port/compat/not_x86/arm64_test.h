/* port/compat/not_x86/arm64_test.h: what the two sides of arm64_test.py tell each other. Read by game code (4-byte
   pointers) and by ordinary 64-bit C: an address in a record is a number of 4 bytes for the C side. */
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

/* one value of each kind, more than the processor has registers for */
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
#define TEST_VALUES TEST_BOOL a, signed char b, float c, unsigned char d, short e, long long f, unsigned short g, double h, \
	int i, unsigned int j, const void *k, int l, int m

struct test_three { float x, y, z; };
struct test_two { int a, b; };
struct test_ten { int a[10]; };

#endif
