/* Give the damage and aiming tests a pool with one object at index 0. Each test fills in the fields it needs. */

s_record_pool *g_object_headers;
static long port_object[0x400], port_header[3], port_pool[0x60 / sizeof(long)];

static void port_make_object(void)
{
	port_header[2] = (long)port_object;
	g_object_headers = (s_record_pool *)port_pool;
	g_object_headers->data = (byte *)port_header;
}
