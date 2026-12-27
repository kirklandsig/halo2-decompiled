/* port/graphics/record_test.cpp tests the push recorder in graphics_record.c.
   Check that recording is off by default, then set HALO2_PORT_PUSH_RECORD to the table's file name.
   Imitate the game's five push buffer writers over three frames and check the recorded counts for each. */

#include "test_drawing.h"

#define RECORD_PATH "build/port/graphics/record_test.tsv"      /* (test.py runs this from the tree's root) */

/* ---- the game's writers ----

   Each is a function of its own (noinline), as the recorder tells writers apart by their return addresses.
   The device's first word is the push pointer, its second the limit. */

/* immediate_primitive_end writes a begin/end header and one data word, zero, to end the primitive. */
__declspec(noinline) static void emit_primitive_close(void)
{
	DWORD *device = (DWORD *)D3D__pDevice;
	DWORD *push = (DWORD *)device[0];
	if (push >= (DWORD *)device[1])
		push = D3DDevice_MakeSpace();
	push[0] = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	push[1] = 0;
	device[0] = (DWORD)(push + 2);
}

/* immediate_draw_line_strip's shape: one word at 0x1964, a packed colour */
__declspec(noinline) static void write_colour(DWORD colour)
{
	DWORD *device = (DWORD *)D3D__pDevice;
	DWORD volatile *push = (DWORD *)device[0];
	if (push >= (DWORD *)device[1])
		push = D3DDevice_MakeSpace();
	push[0] = D3DPUSH_ENCODE(0x1964, 1);
	push[1] = colour;
	device[0] = (DWORD)(push + 2);
}

/* visibility_slots_draw writes one header for two data words. The first clears the pixel count at 0x17c8,
   the second enables counting at 0x17cc. */
__declspec(noinline) static void write_visibility(void)
{
	DWORD *device = (DWORD *)D3D__pDevice;
	DWORD volatile *push = (DWORD *)device[0];
	if (push >= (DWORD *)device[1])
	{
		DWORD full_size = D3D::CDevice::m_PushSegmentSize;
		push = D3D::MakeRequestedSpace(full_size >> 1, full_size);
	}
	push[0] = D3DPUSH_ENCODE(0x17c8, 2);
	push[1] = 1;
	push[2] = 1;
	device[0] = (DWORD)(push + 3);
}

/* Imitate push_buffer_draw_vertices. words counts the inline vertex data. The other five words are the
   begin and end pairs and the inline array header. */
__declspec(noinline) static void write_primitive(DWORD primitive, DWORD words)
{
	DWORD *push = D3DDevice_BeginPush(words + 5);
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = primitive;
	*push++ = D3DPUSH_ENCODE(D3DPUSH_INLINE_ARRAY | D3DPUSH_NOINCREMENT_FLAG, words);
	for (DWORD i = 0; i < words; i++)
		*push++ = i;
	*push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
	*push++ = 0;
	D3DDevice_EndPush(push);
}

/* push_buffer_reserve's check, then effect_sprite_draw_quad's first word group: a
   vertex input's four floats */
__declspec(noinline) static void write_vertex_data(long slot)
{
	DWORD *const *fields = (DWORD *const *)D3D__pDevice;
	DWORD *push;
	long count = 5;
	if (fields[0] + count + 1 < fields[1] + 0x80)
		push = fields[0];
	else
		push = (DWORD *)D3D::MakeRequestedSpace(D3D::CDevice::m_PushSegmentSize >> 1, count * 4 + 0x208);
	push[0] = D3DPUSH_ENCODE(0x1a00 + slot * 16, 4);
	((float *)push)[1] = 1.0f;
	((float *)push)[2] = 2.0f;
	((float *)push)[3] = 3.0f;
	((float *)push)[4] = 1.0f;
	D3DDevice_EndPush(push + 5);
}

/* Writes an invalid push buffer header followed by a zero. With the low bit set in the header, the recorder
   counts the rest of the block as unread, including the header and the zero. */
__declspec(noinline) static void write_odd(void)
{
	DWORD *device = (DWORD *)D3D__pDevice;
	DWORD *push = (DWORD *)device[0];
	if (push >= (DWORD *)device[1])
		push = D3DDevice_MakeSpace();
	push[0] = 0x12345671;
	push[1] = 0;
	device[0] = (DWORD)(push + 2);
}

/* ---- the recorder's table ---- */

/* One row per writer, method, subchannel and same_method flag. most is the largest number of occurrences
   in one frame. For one-word methods, bit n of small_values records a value n below 32. */
struct row
{
	unsigned long writer, method, subchannel, count_min, count_max, frames, most, small_values;
	int same_method, large_values;
	unsigned long long times, data_words;
};

static struct row rows[64];
static int row_count;
/* Totals from the "# frames" line, before the column headings. */
static unsigned long frames, requests, unread;

/* Read the totals and up to 64 rows. Return false only if the file cannot be opened.
   The checks in main establish which entries must be present. */
static bool read_table(void)
{
	char line[512];
	void *file = fopen(RECORD_PATH, "r");
	row_count = 0;
	if (!file)
		return false;
	while (fgets(line, sizeof line, file) && row_count < 64)
	{
		unsigned long long request_count, blocks, words, unread_words;
		if (sscanf(line, "# frames %lu, space requests %llu, blocks %llu, words read %llu, words not read %llu",
				&frames, &request_count, &blocks, &words, &unread_words) == 5)
		{
			requests = (unsigned long)request_count;
			unread = (unsigned long)unread_words;
			continue;
		}
		struct row *r = &rows[row_count];
		if (sscanf(line, "0x%lx\t0x%lx\t%lu\t%d\t%lu\t%lu\t%llu\t%llu\t%lu\t%lu\t0x%lx\t%d", &r->writer, &r->method,
				&r->subchannel, &r->same_method, &r->count_min, &r->count_max, &r->times, &r->data_words,
				&r->frames, &r->most, &r->small_values, &r->large_values) == 12)
			row_count++;
	}
	fclose(file);
	return true;
}

/* Returns the first row that matches the method, same_method flag and writer address range, or 0 if none matches.
   The recorder stores the return address of the space request. This test accepts an address more than zero
   and less than 0x400 bytes past the function's entry. Nearby functions can have overlapping ranges. */
static struct row *find(void *function, unsigned long method, int same_method)
{
	for (int i = 0; i < row_count; i++)
		if (rows[i].method == method && rows[i].same_method == same_method &&
			rows[i].writer > (unsigned long)function && rows[i].writer < (unsigned long)function + 0x400)
			return &rows[i];
	return 0;
}

int main()
{
	D3DPRESENT_PARAMETERS block = present_parameters(640, 480);
	void *device = 0;

	/* without the setting: the limit leaves room (no request per write) */
	unsetenv("HALO2_PORT_PUSH_RECORD");
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, 0, D3DCREATE_HARDWARE_VERTEXPROCESSING, &block, (D3DDevice **)&device);
	TEST_CHECK("record", "off by default: the push pointer is below the limit",
		device && ((DWORD *)device)[0] < ((DWORD *)device)[1]);
	D3DDevice_Release();

	remove(RECORD_PATH);
	setenv("HALO2_PORT_PUSH_RECORD", RECORD_PATH, 1);
	Direct3D_CreateDevice(0, D3DDEVTYPE_HAL, 0, D3DCREATE_HARDWARE_VERTEXPROCESSING, &block, (D3DDevice **)&device);
	TEST_CHECK("record", "on: the push pointer is at or past the limit, so every space check asks",
		device && ((DWORD *)device)[0] >= ((DWORD *)device)[1]);
	TEST_CHECK("record", "on: push_buffer_reserve's check fails as well (pointer + 6 >= limit + 0x80 words)",
		device && ((DWORD **)device)[0] + 6 >= ((DWORD **)device)[1] + 0x80);

	/* frame 1: the end of a primitive twice, and a colour */
	emit_primitive_close();
	emit_primitive_close();
	write_colour(0xff00ff00);
	D3DDevice_Swap(0);
	/* frame 2: the visibility test and a primitive of 12 words */
	write_visibility();
	write_primitive(D3DPT_TRIANGLELIST, 12);
	D3DDevice_Swap(0);
	/* frame 3: a primitive of 3 words, vertex data on slot 3, the end, a
	   word the game never writes */
	write_primitive(D3DPT_QUADLIST, 3);
	write_vertex_data(3);
	emit_primitive_close();
	write_odd();
	D3DDevice_Swap(0);
	D3DDevice_Release();
	unsetenv("HALO2_PORT_PUSH_RECORD");

	TEST_CHECK("record", "the table is written when the device goes", read_table());
	TEST_CHECK("record", "three frames and nine requests", frames == 3 && requests == 9);
	TEST_CHECK("record", "the word with bit 0 set and the word after it are not read", unread == 2);

	struct row *r = find((void *)&emit_primitive_close, 0x17fc, 0);
	TEST_CHECK("record", "immediate_primitive_end's shape: begin/end, one word, three times in two frames, at most "
		"twice a frame",
		r && r->count_min == 1 && r->count_max == 1 && r->times == 3 && r->frames == 2 && r->most == 2 &&
		r->small_values == 1 && !r->large_values);
	r = find((void *)&write_colour, 0x1964, 0);
	TEST_CHECK("record", "immediate_draw_line_strip's shape: 0x1964, one word, a large value",
		r && r->times == 1 && r->count_max == 1 && r->large_values);
	r = find((void *)&write_visibility, 0x17c8, 0);
	TEST_CHECK("record", "the visibility tests' shape: 0x17c8 with two words (through D3D::MakeRequestedSpace)",
		r && r->times == 1 && r->count_min == 2 && r->data_words == 2);
	r = find((void *)&write_primitive, 0x1818, 1);
	TEST_CHECK("record", "push_buffer_draw_vertices's shape: the inline array, same method, 3 to 12 words, 15 in all",
		r && r->times == 2 && r->count_min == 3 && r->count_max == 12 && r->data_words == 15 && r->frames == 2);
	r = find((void *)&write_primitive, 0x17fc, 0);
	TEST_CHECK("record", "push_buffer_draw_vertices's shape: begin/end with primitives 5 and 8 and the end 0",
		r && r->times == 4 && r->small_values == ((1u << 0) | (1u << 5) | (1u << 8)));
	r = find((void *)&write_vertex_data, 0x1a30, 0);
	TEST_CHECK("record", "push_buffer_reserve's check asks too: slot 3's four floats at 0x1a30",
		r && r->times == 1 && r->count_min == 4);
	TEST_CHECK("record", "no other rows (six)", row_count == 6);
	remove(RECORD_PATH);

	printf("done %d failures\n", test_failures);
	return test_end();
}
