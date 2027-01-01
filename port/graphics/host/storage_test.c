/* Check what the renderer keeps between draws, how it detects changes to queued memory
   and what goes into a window capture.
   This standalone test includes the two private tables to force collisions without relying on
   the order of draws. port/graphics/alone_tests.py builds and runs it.
   Add -fsanitize=thread to that build to check concurrent cache hits. */

#include "../graphics_census.c"
#include "../graphics_combiners_eight.c"
#include "../graphics_draw_internal.h"
#include "../graphics_present.h"
#include "../graphics_queue_state.c"
#include <pthread.h>
#include <unistd.h>

/* Count only the recorder's own removals. port_file_replace in graphics_files.c
   does its own cleanup if the rename fails. */
static int record_removals, fail_close;

static int record_remove(char const *path)
{
	++record_removals;
	return remove(path);
}

static int record_close_file(FILE *file)
{
	int result = fclose(file);
	return fail_close ? EOF : result;
}

#define remove record_remove
#define fclose record_close_file
#include "../graphics_record.c"
#undef fclose
#undef remove

#define TEST_NAME "storage"
#include "host_test.h"

/* Capture the queue check's diagnostics and give each byte its offset as a device address. */
static FILE *changes;
#define fprintf(stream, ...) fprintf(changes, __VA_ARGS__)
#include "../graphics_calls_check.c"
#undef fprintf

struct port_graphics_state port_graphics;
static unsigned char memory[PORT_KEPT_LINES + 3];

DWORD port_video_physical(void const *pointer)
{
	return (DWORD)((unsigned char const *)pointer - memory);
}

/* A target write and an unchanged byte consume no lines. Changes beyond the limit still count. */
static void test_changed_ranges(void)
{
	char *text = NULL;
	size_t size;
	unsigned lines = 0;
	unsigned long counts[2];
	changes = open_memstream(&text, &size);
	if (!changes)
	{
		test_check("open the queue check's report", 0);
		return;
	}
	port_kept_targets[0].bytes = 1;
	port_kept_target_count = 1;
	for (unsigned i = 0; i < sizeof(memory); i++)
		port_kept_add(&memory[i], 1, "a byte");
	memset(memory, 1, sizeof(memory) - 1);
	port_calls_check_done();
	fclose(changes);
	port_calls_check_counts(counts);
	for (size_t i = 0; i < size; i++)
		lines += text[i] == '\n';
	test_check("all ranges are compared and only changes outside targets count",
		counts[0] == sizeof(memory) && counts[1] == PORT_KEPT_LINES + 1);
	test_check("only the first changes are reported", lines == PORT_KEPT_LINES &&
		strstr(text, "a byte at 00000001") && !strstr(text, "a byte at 00000000"));
	free(text);

	changes = open_memstream(&text, &size);
	port_kept_changed = ~0ul;
	for (unsigned i = 1; i <= 2; i++)
	{
		port_kept_add(memory + i, 1, "after the limit");
		memory[i]++;
	}
	port_calls_check_done();
	fclose(changes);
	test_check("two changes at the counter limit give no more lines", size == 0);
	free(text);
}

/* Check the initial vertex capacity, how it grows and whether it stays usable after a rejected request.
   A rejected request must also preserve the vertices. This test checks capacity only. */
static void test_vertices(void)
{
	test_check("zero vertices need no allocation", port_draw_room_for(0) && !port_draw_room);
	test_check("a single vertex reserves 256 places", port_draw_room_for(1) && port_draw_room == 256);
	test_check("one past capacity doubles it", port_draw_room_for(257) && port_draw_room == 512);
	test_check("an oversized request leaves the buffer usable", !port_draw_room_for(~0u) &&
		port_draw_room == 512 && port_draw_room_for(512));
}

/* The size and lookup of the last cube face must agree even when the level count is zero. */
static void test_levels(void)
{
	struct D3DPixelContainer cube = {0};
	struct port_level level;
	struct D3DPixelContainer row = {0};
	for (DWORD width = 1; width <= 2; width++)
	{
		DWORD pitch = port_linear_layout(0x12, width, 1, &row.Format, &row.Size);
		test_check("a single linear row keeps its pitch even for a zero size word",
			port_container_level(&row, 0, 0, &level) && level.pitch == pitch && port_container_bytes(&row) == pitch);
	}
	cube.Format = PORT_FORMAT_CUBEMAP | (D3DFMT_A8R8G8B8 << 8) | (3u << 20) | (3u << 24);
	test_check("six 8 by 8 faces with one level each", port_container_bytes(&cube) == 6 * 256 &&
		port_container_level(&cube, 5, 0, &level) && level.offset == 5 * 256 &&
		!port_container_level(&cube, 5, 1, &level) && !port_container_level(&cube, 6, 0, &level));
	cube.Format |= 2u << 16;
	test_check("the 4 by 4 level takes 128 bytes with padding on each face",
		port_container_bytes(&cube) == 6 * 384 && port_container_level(&cube, 5, 1, &level) &&
		level.offset == 5 * 384 + 256 && level.size == 64);
	cube.Format |= 15u << 16;
	test_check("the smallest levels keep all three dimensions at one",
		port_container_level(&cube, 5, 14, &level) && level.width == 1 && level.height == 1 && level.depth == 1 &&
		level.size == 4 && !port_container_level(&cube, 0, 15, &level));
}

/* Repeated keys must still find their own rows after another key fills the same bucket. */
static void test_census(void)
{
	struct port_census_key key = {0};
	struct port_census_row *first = port_census_row_of(&key), *second;
	unsigned const bucket = port_hash32(PORT_HASH32, &key, sizeof(key)) % PORT_CENSUS_ROWS;
	do
		key.width++;
	while (key.width < 65536 && port_hash32(PORT_HASH32, &key, sizeof(key)) % PORT_CENSUS_ROWS != bucket);
	second = port_census_row_of(&key);
	test_check("colliding shapes use distinct rows", first && second && first == &port_census_rows[bucket] &&
		key.width < 65536 && first != second && port_census_row_of(&key) == second);
	key.width = 0;
	test_check("the first shape still has its row", port_census_row_of(&key) == first);
}

/* Write two shapes with different costs, one without a pixel stage. */
static void test_census_report(void)
{
	char path[] = "build/storage-test-census-XXXXXX";
	int fd;
	struct port_census_key key = {0};
	struct port_census_row *row;
	char line[512];
	FILE *file;
	free(port_census_rows);
	port_census_rows = NULL;
	key.width = 4;
	key.height = 2;
	row = port_census_row_of(&key);
	if (!row)
	{
		test_check("allocate census rows", 0);
		return;
	}
	row->cpu_ns = 1000000;
	key.pixel = key.program = key.stages = 1;
	key.modes[2] = 3;
	key.kinds[2] = 5;
	key.filters[2] = 0x101;
	key.layouts[2] = 4;
	key.fog = key.stencil = 1;
	row = port_census_row_of(&key);
	row->cpu_ns = 3000000;
	row->shaded = 1000;
	fd = mkstemp(path);
	if (fd < 0)
	{
		test_check("create a census report", 0);
		return;
	}
	close(fd);
	setenv("HALO2_PORT_RASTER_CENSUS", path, 1);
	port_census_write();
	file = fopen(path, "r");
	test_check("the costliest shape comes first with its share, time per pixel and sampler",
		file && fgets(line, sizeof(line), file) && line[0] == '#' && fgets(line, sizeof(line), file) &&
		!strcmp(line, "3.0\t75.00%\t0\t0\t0\t1000\t0\t0\t0\t0\t0\t0\t3000\ttarget 4x2 mask 00000000 "
			"program 1 stages 1 t2 mode 3 kind 4 filter 101 layout 04 fog stencil\n"));
	test_check("an unshaded shape has zero time per pixel and ends its own line",
		file && fgets(line, sizeof(line), file) &&
		!strcmp(line, "1.0\t25.00%\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\ttarget 4x2 mask 00000000 no pixel stage\n") &&
		fgetc(file) == EOF);
	if (file)
		fclose(file);
	remove(path);
}

/* Check that the code generators reject missing products and invalid slots.
   Check that port_mix_make discards a partial eight-pixel list when the buffer is short. */
static void test_program(void)
{
	static struct port_pixel_plan plan;
	struct port_plan_stage *stage = &plan.stages[0];
	struct port_mix_made made;
	struct port_mix_do list[32];
	DWORD modes[PORT_TEXTURE_STAGES] = {0};
	plan.count = 1;
	stage->need_sum = stage->need_cd = 1;
	test_check("a sum needs both products", !port_code_stage_valid(stage, PORT_MIX_REGISTERS));
	stage->need_ab = 1;
	stage->writes = 1;
	stage->write[0].source = PORT_PLAN_SUM;
	stage->write[0].slot = PORT_MIX_REGISTERS;
	test_check("constants cannot be written", !port_code_stage_valid(stage, PORT_MIX_REGISTERS));
	test_check("the four-pixel compiler has room for the same destination",
		port_code_stage_valid(stage, PORT_PLAN_SLOTS));
	stage->write[0].slot = PORT_REG_R0;
	stage->span[3][3].slot = PORT_PLAN_SLOTS;
	test_check("a stage input past the last slot is refused", !port_code_stage_valid(stage, PORT_PLAN_SLOTS));
	stage->span[3][3].slot = 0;
	port_mix_make(&plan, modes, (unsigned char *)list, sizeof(list), &made, PORT_MIX_LIST);
	test_check("a valid stage produces a list", made.bytes && list[made.bytes / sizeof(*list) - 1].work == PORT_DO_END);
	port_mix_make(&plan, modes, (unsigned char *)list, sizeof(*list), &made, PORT_MIX_LIST);
	test_check("a partial list is discarded", !made.bytes && !made.vertex_color_mask);
	/* The slot preceding an empty list belongs to the caller. */
	memset(list, 0xff, sizeof(list));
	port_mix_make(&plan, modes, (unsigned char *)(list + 1), 0, &made, PORT_MIX_LIST);
	test_check("an empty list cannot overwrite the preceding slot",
		!made.bytes && !made.vertex_color_mask && !memcmp(list, list + 1, sizeof(*list)));
	plan.g_lane = 4;
	test_check("the final alpha lane must exist", !port_code_final_inputs_valid(&plan));
	plan.g_lane = 3;
	plan.final[PORT_FINAL_D].slot = PORT_PLAN_SLOTS;
	test_check("an unavailable final input needs a known value", !port_code_final_inputs_valid(&plan));
	plan.final_known[PORT_FINAL_D] = 1;
	test_check("a known final input needs no slot", port_code_final_inputs_valid(&plan));
}

/* The first instruction must fit one byte at a time, even at the end of the region. */
static void test_code_bytes(void)
{
	unsigned char const instruction[] = {0x8b, 0x44, 0x24, 0x04};
	for (unsigned room = 0; room <= sizeof(instruction); room++)
	{
		unsigned char bytes[sizeof(instruction) + 1] = {0};
		struct port_code code = {bytes, bytes + room, 0};
		port_code_u32_le(&code, 0x0424448bu);
		test_check("only the available instruction bytes are written in order",
			code.failed == (room < sizeof(instruction)) && code.at == bytes + room &&
			!memcmp(bytes, instruction, room) && bytes[room] == 0);
	}
}

/* Build a key from the plan, texture modes and program form.
   Return true if it has the same number of words as the original and at least one word differs. */
static int key_changed(struct port_mix_key const *original, struct port_pixel_plan const *plan, DWORD const *modes, int form)
{
	struct port_mix_key changed;
	port_mix_key_of(&changed, plan, modes, form);
	return original->count == changed.count &&
		memcmp(original->word, changed.word, original->count * sizeof(original->word[0]));
}

/* Each section of the key must distinguish programs with different inputs. */
static void test_program_key(void)
{
	static struct port_pixel_plan plan;
	DWORD modes[PORT_TEXTURE_STAGES] = {1};
	struct port_mix_key original;
	plan.count = 1;
	plan.alike = 1;
	plan.final_known[PORT_FINAL_D] = 1;
	port_mix_key_of(&original, &plan, modes, PORT_MIX_LIST);
	test_check("a list and machine code of the same program have keys of their own",
		key_changed(&original, &plan, modes, PORT_MIX_CODE));
	plan.fog_color[0] = 1;
	test_check("the key includes fog color", key_changed(&original, &plan, modes, PORT_MIX_LIST));
	plan.fog_color[0] = 0;
	plan.alike_value[0][1] = 1;
	test_check("the key includes uniform texels", key_changed(&original, &plan, modes, PORT_MIX_LIST));
	plan.alike_value[0][1] = 0;
	plan.stages[0].span_bias[2][3][0] = 1;
	test_check("the key includes stage input biases", key_changed(&original, &plan, modes, PORT_MIX_LIST));
	plan.stages[0].span_bias[2][3][0] = 0;
	plan.span_final[PORT_FINAL_D][2][0] = 1;
	test_check("the key includes known final inputs", key_changed(&original, &plan, modes, PORT_MIX_LIST));
}

/* The last usable key must round trip. A full or overlong key must be ignored. */
static void test_key_limit(void)
{
	struct port_mix_set set = {0};
	struct port_mix_key key = {0};
	struct port_mix_made made = {0}, found;
	unsigned char byte = 0;
	for (unsigned i = 0; i < PORT_MIX_KEY_WORDS - 1; i++)
		port_mix_key_word(&key, i);
	port_mix_remember(&set, &key, 1, &byte, &made);
	test_check("one word short of the limit is cacheable", port_mix_find(&set, &key, 1, &byte, &found));
	port_mix_key_word(&key, 7);
	port_mix_remember(&set, &key, 2, &byte, &made);
	port_mix_key_word(&key, 8);
	port_mix_key_word(&key, 9);
	test_check("a full key stops growing and stays out of the cache",
		key.count == PORT_MIX_KEY_WORDS && key.word[PORT_MIX_KEY_WORDS - 1] == 7 &&
		!set.entries[1].words && !port_mix_find(&set, &key, 2, &byte, &found));
}

static struct port_mix_set program_cache;

/* Look up the requested program repeatedly. Return its key if a hit gives
   the wrong program, or NULL if no hit does. A busy entry can be skipped. */
static void *read_program(void *arg)
{
	struct port_mix_key const *key = arg;
	struct port_mix_made found;
	unsigned char out;
	for (int i = 0; i < 10000; i++)
		if (port_mix_find(&program_cache, key, 1, &out, &found) && (found.bytes != 1 || out != key->word[0]))
			return arg;
	return NULL;
}

/* Check that concurrent cache hits return the right programs and that
   a new entry replaces the older of two entries with the same hash.
   Read the first entry again before inserting the third key so the
   second entry gives way to the cached fallback. */
static void test_replacement(void)
{
	struct port_mix_key a = {{1}, 1}, b = {{2}, 1}, c = {{3}, 1};
	struct port_mix_made made = {0}, found;
	unsigned char bytes[] = {1, 2}, out;
	pthread_t reader;
	void *error = NULL;
	made.bytes = 1;
	port_mix_remember(&program_cache, &a, 1, bytes, &made);
	port_mix_remember(&program_cache, &b, 1, bytes + 1, &made);
	if (pthread_create(&reader, NULL, read_program, &b) == 0)
	{
		void *first = read_program(&a);
		pthread_join(reader, &error);
		test_check("concurrent hits on different entries return their own programs", !first && !error);
	}
	else
		test_check("start the second cache reader", 0);
	test_check("a hit copies the program", port_mix_find(&program_cache, &a, 1, &out, &found) && found.bytes == 1 && out == 1);
	made.bytes = 0;
	port_mix_remember(&program_cache, &c, 1, bytes, &made);
	test_check("the older entry gives way to a cached fallback", !port_mix_find(&program_cache, &b, 1, &out, &found) &&
		port_mix_find(&program_cache, &a, 1, &out, &found) &&
		port_mix_find(&program_cache, &c, 1, &out, &found) && !found.bytes);
}

/* The first queued draw with a pixel stage chooses how to copy state. Change the setting
   before the second draw to check that the queue remembers that choice. */
static void test_state_copy(void)
{
	struct port_pixel_state source = {0}, taken;
	struct port_pixel_state __attribute__((aligned(64))) slot;
	static char const *const settings[] = { "0", "1", "check" };
	static char const *const checks[] = {
		"both copies keep every level when skipping is off",
		"both copies leave unused levels alone when skipping is on",
		"both copies mark unused levels in check mode"
	};
	static unsigned char const expected[] = { 0, 0x33, 0xa5 };
	for (int i = 0; i < 3; i++)
	{
		port_raster_keep_mode = -1;
		setenv("HALO2_PORT_RASTER_KEEP", settings[i], 1);
		port_raster_state_keep(&slot, &source);
		setenv("HALO2_PORT_RASTER_KEEP", settings[(i + 1) % 3], 1);
		memset(&slot, 0x33, sizeof(slot));
		port_raster_state_keep(&slot, &source);
		memset(&taken, 0x33, sizeof(taken));
		port_raster_state_take(&taken, &slot);
		test_check(checks[i],
			port_raster_state_same(&source, &taken) &&
			*(unsigned char *)&slot.samplers[0].mips[PORT_SAMPLER_LEVELS / 2] == expected[i] &&
			*(unsigned char *)&taken.samplers[0].mips[PORT_SAMPLER_LEVELS / 2] == expected[i]);
	}
}

/* Two one-pixel rows with four padding bytes between them must become eight bytes in reverse row order. */
static void test_window_rows(void)
{
	char const *path = "build/storage-test.bmp";
	unsigned char const pixels[] = {1, 2, 3, 4, 99, 99, 99, 99, 5, 6, 7, 8};
	enum { BMP_HEADER_BYTES = 54 };
	unsigned char bmp[BMP_HEADER_BYTES + 8];
	FILE *file;
	setenv("HALO2_PORT_WINDOW_FRAME_FILE", path, 1);
	setenv("HALO2_PORT_FRAME_NUMBER", "2", 1);
	remove(path);
	port_window_frame_file(pixels, 1, 2, 8, 1);
	file = fopen(path, "rb");
	test_check("the preceding frame is skipped", !file);
	if (file)
		fclose(file);
	port_window_frame_file(pixels, 1, 2, 8, 2);
	file = fopen(path, "rb");
	test_check("the BMP omits padding and preserves each fourth byte", file &&
		fread(bmp, 1, sizeof(bmp), file) == sizeof(bmp) && fgetc(file) == EOF &&
		!memcmp(bmp + BMP_HEADER_BYTES, pixels + 8, 4) && !memcmp(bmp + BMP_HEADER_BYTES + 4, pixels, 4));
	if (file)
		fclose(file);
	remove(path);
}

/* A directory as the destination lets the table write succeed but forces the rename to fail. */
static void test_record_cleanup(void)
{
	char path[] = "build/record-XXXXXX", temporary[sizeof path + 4];
	if (!mkdtemp(path))
	{
		test_check("create a directory for the recorder", 0);
		return;
	}
	strcpy(port_record.path, path);
	snprintf(temporary, sizeof temporary, "%s.new", path);
	port_record_write();
	test_check("only the replacement removes the temporary table after a failed rename",
		!record_removals && access(temporary, F_OK) != 0);
	record_removals = 0;
	fail_close = 1;
	port_record_write();
	fail_close = 0;
	test_check("the recorder removes the temporary table after a failed close",
		record_removals == 1 && access(temporary, F_OK) != 0);
	rmdir(path);
}

int main(void)
{
	test_changed_ranges();
	test_record_cleanup();
	test_vertices();
	test_levels();
	test_census();
	test_census_report();
	test_program();
	test_code_bytes();
	test_program_key();
	test_key_limit();
	test_replacement();
	test_state_copy();
	test_window_rows();
	return test_done();
}
