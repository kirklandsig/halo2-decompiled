#ifndef QUERY_FILTER_30D1B0_H
#define QUERY_FILTER_30D1B0_H

#include "reference_counted_2d88a0.h"

class listeners_30d1b0;

// The world's default filter has four query interfaces after its reference header.
class part_a_30d250
{
public:
	part_a_30d250() : reference_count(1) {}
	virtual listeners_30d1b0 *function_30d250(unsigned int flags) = 0;
#if GAME_BUILD
	/* Retail's table 0x4138dc goes on with the four slots every reference-counted object has. The checker's build
	   leaves them out, so nothing it compiles changes. verified at 0x4138dc */
	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3();
	virtual void v4(dword) {}
#endif
	unsigned short memory_size;
	unsigned short reference_count;
};

class listener_a_30d1b0
{
public:
	virtual void function_30d220(bool *, long, long) = 0;
};

class listener_b_30d1b0
{
public:
	virtual void function_30d200(bool *, long, long, long, long, long) = 0;
	virtual listeners_30d1b0 *function_30d250(unsigned int flags);
};

class listener_c_30d1b0
{
public:
	virtual void function_30d210(bool *, long, long, long) = 0;
	virtual listeners_30d1b0 *function_30d250(unsigned int flags);
};

class listener_d_30d1b0
{
public:
	virtual void accept_ray(bool *, long, long) = 0;
};

class listeners_30d1b0 : public part_a_30d250, public listener_a_30d1b0,
	public listener_b_30d1b0, public listener_c_30d1b0, public listener_d_30d1b0
{
public:
	REFERENCED_NEW_2D88A0(0x22)
	listeners_30d1b0();
	virtual listeners_30d1b0 *function_30d250(unsigned int flags);
	virtual void function_30d220(bool *, long, long);
	virtual void function_30d200(bool *, long, long, long, long, long);
	virtual void function_30d210(bool *, long, long, long);
	virtual void accept_ray(bool *, long, long);
};

#endif
