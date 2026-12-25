/* port/compat/console_results/one_object.h: the game's pool of objects with one object in it, of zeros but for what
   a test sets. */

s_record_pool *g_object_headers;
static long port_object[0x400], port_header[3], port_pool[0x60 / sizeof(long)];

static void port_make_object(void)
{
	port_header[2] = (long)port_object;
	g_object_headers = (s_record_pool *)port_pool;
	g_object_headers->data = (byte *)port_header;
}
