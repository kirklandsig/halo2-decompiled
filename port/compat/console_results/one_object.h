/* Give the damage tests a pool with one object at index 0. Each test fills in the fields it needs. */

#include "object_regions.h"

s_record_pool *g_object_headers;
enum { port_object_words = 0x400 };
static long port_object[port_object_words];

static void port_make_object(void)
{
	static s_object_header header;
	static s_record_pool pool;

	header.object = (s_object *)port_object;
	pool.data = (byte *)&header;
	g_object_headers = &pool;
}
