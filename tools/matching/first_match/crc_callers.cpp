/* Callers for the functions of crc.cpp, so that the linker keeps them, and the entry point of the program. */

typedef unsigned char byte;

void crc32_begin(unsigned long *crc_reference);
void crc32_add_bytes(unsigned long *crc_reference, void const *buffer, long buffer_size);

byte g_buffer[256];
volatile long g_size;
volatile unsigned long g_out;

void caller_a(void)
{
	unsigned long crc;
	crc32_begin(&crc);
	crc32_add_bytes(&crc, g_buffer, g_size);
	g_out = crc;
}

void caller_b(void)
{
	unsigned long crc;
	crc32_begin(&crc);
	crc32_add_bytes(&crc, g_buffer + 7, g_size - 3);
	crc32_add_bytes(&crc, g_buffer + 9, g_size - 5);
	g_out = crc;
}

void caller_c(void)
{
	unsigned long crc = g_out;
	crc32_add_bytes(&crc, g_buffer + 1, g_size);
	g_out = crc;
}

extern "C" int entry(void)
{
	caller_a();
	caller_b();
	caller_c();
	return 0;
}
