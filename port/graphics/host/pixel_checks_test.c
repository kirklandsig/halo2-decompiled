/* This standalone host test checks two subjects. The first is how the present
   step grows its gamma correction buffer and prepares pictures for the frame writer. The second is
   how the software renderer's pixel plan predicts zero alpha, wraps texture
   coordinates, reports pixel comparisons and retires cached texels
   (graphics_plan.c, graphics_plan_unchanged.c and graphics_kept.c). port/graphics/alone_tests.py builds and runs it. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#define TEST_NAME "pixel checks"
#include "host_test.h"

static int refuse, attempts;

/* Fail a chosen growth without relying on the host running out of memory. */
static void *test_resize(void *old, size_t bytes)
{
	attempts++;
	return refuse ? NULL : realloc(old, bytes);
}

#define realloc test_resize
#define PORT_ANDROID_APP 1
void port_android_shown(unsigned long, const void *, unsigned, unsigned, unsigned);
#define port_window_frame_file observe_capture
#include "../graphics_present.c"
#undef port_window_frame_file
#undef PORT_ANDROID_APP
#include "../graphics_frame_file.c"
#undef realloc

#include "../graphics_plan_unchanged.c"

/* Check port_gamma_picture, which returns a frame with its gamma ramp applied.
   Its last argument is the frame's number. Frame 0 has no ramp, and frame 1 has the one set here.
   A failed resize must preserve both the input pitch and the previous allocation. */
static void test_picture(void)
{
	unsigned char pixels[16] = { 1, 2, 3, 4, 0, 0, 0, 0, 1, 2, 3, 5 };
	unsigned char const expected[8] = { 9, 0, 0, 4, 9, 0, 0, 5 };
	void const *shown;
	DWORD pitch = 8;
	port_gamma_kept[1].bent = 1;
	port_gamma_kept[1].ramp.blue[1] = 9;
	test_check("no curve needs no buffer", port_gamma_picture(pixels, 1, 2, &pitch, 0) == pixels && !attempts);
	shown = port_gamma_picture(pixels, 1, 2, &pitch, 1);
	test_check("the curve removes row padding", pitch == 4 && attempts == 1 && !memcmp(shown, expected, sizeof(expected)));
	refuse = 1;
	pitch = 8;
	test_check("failed growth leaves the input intact",
		port_gamma_picture(pixels, 2, 2, &pitch, 1) == pixels && pitch == 8 && attempts == 2);
	test_check("the smaller picture still fits",
		port_gamma_picture(pixels, 1, 2, &pitch, 1) == shown && pitch == 4 && attempts == 2);
	refuse = 0;
	test_check("the next growth can succeed", port_gamma_picture(pixels, 2, 2, &pitch, 1) != pixels && attempts == 3);
}

/* Observe the presenting thread without starting a writer or a drawing queue. */
struct port_graphics_state port_graphics;
struct port_target_counts port_target_counts;

/* Deliver an earlier frame while the current ramp gives a different blue.
   A capture and the first visible frame still need the corrected rows after
   show. The other frames can borrow the source rows until show returns. */
static int waiting, queued, loan, order, blue, borrowed, observed;
static unsigned char source[] = {1, 2, 3, 4};

int port_android_waiting_for_picture(void) { return waiting; }
unsigned long port_frame_requested_number(void) { return 3; }
int port_second_here(void) { return queued; }
void port_time_enter(int part) { (void)part; }
void port_time_leave(void) {}
void port_second_show_window(void (*show)(void *), void *picture)
{
	loan = 1;
	show(picture);
	loan = 0;
}

int port_android_present(const void *pixels, unsigned w, unsigned h, unsigned pitch, unsigned format,
	const struct port_curve *curve)
{
	(void)format;
	borrowed = pixels == source && curve;
	blue = curve ? port_curve_rgb(curve, pixels) & 255 : *(const unsigned char *)pixels;
	order = (loan == queued && w == 1 && h == 1 && pitch == 4);
	return 1;
}

int PORT_WINDOW_CALL port_window_present(const void *pixels, unsigned w, unsigned h, unsigned pitch, unsigned format)
{
	return port_android_present(pixels, w, h, pitch, format, NULL);
}

void port_android_shown(unsigned long frame, const void *pixels, unsigned w, unsigned h, unsigned pitch)
{
	(void)frame;
	observed = *(const unsigned char *)pixels;
	order = order == 1 && !loan && w == 1 && h == 1 && pitch == 4 ? 2 : 0;
}

void observe_capture(const unsigned char *pixels, DWORD w, DWORD h, DWORD pitch, unsigned long frame)
{
	order = order == 2 && w == 1 && h == 1 && pitch == 4 && (frame != 3 || pixels[0] == 33) ? 3 : 0;
}

static void test_delivery(void)
{
	setenv("HALO2_PORT_WINDOW_FRAME_FILE", "test", 1);
	for (unsigned i = 1; i <= 4; i++)
	{
		port_gamma_kept[i].bent = i != 4;
		port_gamma_kept[i].ramp.blue[1] = 11 * i;
	}
	waiting = 1;
	port_window_show(source, 1, 1, 4, 0, 1);
	test_check("the first visible frame is checked after correction", order == 3 && blue == 11 && observed == 11);
	waiting = 0;
	queued = 1;
	port_window_show(source, 1, 1, 4, 0, 2);
	test_check("the loan carries the earlier curve and the original pixels", order == 3 && blue == 22 && borrowed);
	port_window_show(source, 1, 1, 4, 0, 3);
	test_check("the requested window capture follows delivery with corrected pixels", order == 3 && blue == 33 && !borrowed);
	queued = 0;
	port_window_show(source, 1, 1, 4, 0, 4);
	test_check("the identity frame has no table and the source is unchanged", order == 3 && blue == 1 && !borrowed);
}

static unsigned long waited_for;
static int write_errors;

void port_raster_copy_wait(unsigned long ticket)
{
	waited_for = ticket;
}

int port_vulkan_on(void)
{
	return 0;
}

void port_graphics_note(char const *message)
{
	write_errors += !strcmp(message, "graphics: the frame file could not be written");
}

void port_frame_notes(struct port_notes *notes, struct port_target const *target)
{
	(void)notes;
	(void)target;
}

/* Both paths have counted the frame by the time they try to grow the picture. */
static void test_frame_handoff(void)
{
	static unsigned char pixel[4] = {1, 2, 3, 4};
	struct port_target target = {0};
	target.bits = pixel;
	target.width = target.height = 1;
	target.pitch = sizeof(pixel);
	refuse = 1;
	port_frame_file_writer(&target, 0, sizeof(pixel));
	test_check("a failed direct picture cancels its count and reports the failure",
		!port_frame_handed && !port_target_counts.frames_written && write_errors == 1);
	port_frame_queued.width = port_frame_queued.height = 1;
	port_frame_queued.pixels = pixel;
	port_frame_queued.ticket = 7;
	port_frame_queued.queued = 1;
	port_target_counts.frames_written++;
	port_frame_queued_hand();
	test_check("a failed queued picture finishes its ticket and cancels its count",
		waited_for == 7 && !port_frame_queued.queued && !port_frame_handed &&
		!port_target_counts.frames_written && write_errors == 2);
	refuse = 0;
	port_frame_file_writer(&target, 0, sizeof(pixel));
	test_check("the next picture goes to the writer once",
		port_frame_handed && port_target_counts.frames_written == 1 && write_errors == 2);
}

/* Check when a stage result written to alpha is guaranteed to be zero.
   Each set bit marks a channel known to be zero, from red at bit 0 to alpha
   at bit 3. A write from blue moves bit 2 into the alpha position. */
static void test_zero_alpha(void)
{
	static struct port_pixel_plan plan;
	struct port_plan_stage *stage = &plan.stages[0];
	unsigned source, ab, cd;
	int good = 1;
	plan.count = 1;
	plan.g_slot = PORT_REG_R1;
	plan.g_lane = 3;
	stage->writes = 1;
	stage->write[0].slot = PORT_REG_R1;
	stage->write[0].lanes[3] = -1;
	for (int k = 0; k < 4; k++)
		for (int p = 0; p < 4; p++)
		{
			stage->span[k][p].slot = k < 2 ? PORT_REG_V0 : PORT_REG_V1;
			stage->span[k][p].part = p;
		}
	for (ab = 0; ab < 16; ab++)
		for (cd = 0; cd < 16; cd++)
			for (source = PORT_PLAN_AB; source <= PORT_PLAN_CD_BLUE; source++)
			{
				unsigned const masks[] = { ab, cd, ab & cd, ab << 1, cd << 1 };
				unsigned got;
				stage->write[0].source = source;
				got = port_plan_dark_of(&plan, PORT_REG_V0, ab, PORT_REG_V1, cd);
				good &= (got & 8) == (masks[source] & 8);
			}
	test_check("both products, their sum and both blue writes use the right channels", good);
}

/* Keep the reports in memory so the test can check their words and order. */
static FILE *reports;
#define fprintf(stream, ...) fprintf(reports, __VA_ARGS__)
#include "../graphics_plan.c"
#undef fprintf

/* Count releases of the retired level even if the cache clears its pointer. */
static uint32_t texel;
static unsigned releases;

static void release_level(void *memory)
{
	if (memory == &texel)
		releases++;
	else
		free(memory);
}

#define free release_level
#include "../graphics_kept.c"
#undef free

/* Retire with two readers outstanding across the queue counter's wrap.
   Try every order of queuing another draw and finishing one, up to three
   steps. Only the two counters distinguish states after each cleanup. */
static void test_retirement(void)
{
	struct port_kept_level *level = &port_kept_levels[0];
	enum { limit = 3 };
	struct path { unsigned length, queue[limit]; } paths[16] = {0};
	int seen[limit + 1][limit + 1] = {0};
	unsigned count = 1;
	for (unsigned i = 0; i < count; i++)
	{
		struct path path = paths[i];
		unsigned queued = 0, drawn = 0;
		releases = 0;
		*level = (struct port_kept_level){ .memory = &texel, .texels = &texel, .room = sizeof(texel) };
		port_kept_bytes = sizeof(texel);
		port_kept_beats += PORT_KEPT_UNREAD + 1;
		port_kept_crowded = 1;
		port_pixel_kept_tidy(0, 0ul - 2);
		for (unsigned j = 0; j < path.length; j++)
		{
			if (path.queue[j])
				queued++;
			else
				drawn++;
			port_pixel_kept_tidy(queued, (unsigned long)drawn - 2);
		}
		unsigned done = drawn >= 2;
		if (releases != done || level->memory != (done ? NULL : &texel) ||
			level->texels != level->memory || port_kept_bytes != (done ? 0 : sizeof(texel)))
		{
			printf("FAIL pixel checks retire with two readers");
			for (unsigned j = 0; j < path.length; j++)
				printf(" -> %s", path.queue[j] ? "queue" : "finish");
			printf(" (%u releases)\n", releases);
			test_failures++;
			return;
		}
		port_pixel_kept_tidy(queued, queued);
		if (path.length < limit && !seen[queued][drawn]++)
		{
			path.length++;
			if (drawn < queued + 2)
				paths[count++] = path;
			path.queue[path.length - 1] = 1;
			paths[count++] = path;
		}
	}
	test_check("cleanup releases a retired level exactly once after its last reader", seen[0][2] && releases == 1);
}

/* Select check mode (2) so the report includes generated pixel code comparisons. */
int port_pixel_code_mode(void)
{
	enum { TEST_PIXEL_CODE_CHECK = 2 };
	return TEST_PIXEL_CODE_CHECK;
}

/* Only a power-of-two dimension with wrapping can use a smaller mask. */
static void test_wrap(void)
{
	struct port_plan_level level = {0};
	level.s.width = 8;
	level.s.height = 3;
	level.s.depth = 4;
	level.s.address_u = level.s.address_v = D3DTADDRESS_WRAP;
	level.s.address_w = D3DTADDRESS_BORDER;
	port_plan_level_finish(&level, 1);
	test_check("a non-power-of-two height and a border keep every bit",
		level.wrap_u == 7 && level.wrap_v == ~(DWORD)0 && level.limits_and_wrap_w[3] == -1);
	test_check("an odd level uses the second tile", level.tile == 1);
	level.s.width = 0;
	level.s.height = 1;
	level.s.address_w = D3DTADDRESS_WRAP;
	port_plan_level_finish(&level, 2);
	test_check("empty and single texel masks differ and depth wraps too",
		level.wrap_u == ~(DWORD)0 && !level.wrap_v && level.limits_and_wrap_w[3] == 3);
	test_check("the next level returns to the first tile", level.tile == 0);
}

/* A border read must leave the output coordinate alone, including on an empty level. */
static void test_border(void)
{
	DWORD at = 9;
	test_check("the border excludes both ends and an empty level",
		!port_address(D3DTADDRESS_BORDER, -1, 4, &at) && !port_address(D3DTADDRESS_BORDER, 4, 4, &at) &&
		!port_address(D3DTADDRESS_BORDER, 0, 0, &at) && at == 9);
	test_check("the first and last texels keep their coordinates",
		port_address(D3DTADDRESS_BORDER, 0, 4, &at) && at == 0 &&
		port_address(D3DTADDRESS_BORDER, 3, 4, &at) && at == 3);
}

/* Open the stream used by the redirected fprintf calls. Report a failure and return 0 if it cannot open. */
static int open_report_stream(char **text, size_t *bytes, char const *check)
{
	reports = open_memstream(text, bytes);
	if (!reports)
		test_check(check, 0);
	return reports != NULL;
}

/* Exercise both reports at draw completion and at exit, including a quiet draw in between. */
static void test_reports(void)
{
	static char const format[] =
		"graphics: pixel plan check: %s%lu draws, 30 pixels shaded both ways, 6 different "
		"(color 1, level of detail 2, alpha test and blend 3); 20 pixels' bytes compared, 4 different\n"
		"graphics: pixel span levels: %s15 spans worked out at once, 5 of them redone pixel by pixel\n"
		"graphics: pixel code check: %s8 draws with code (7 left to the combiners), 11 spans run both ways, 9 different\n";
	char expected[1024], *got = NULL;
	size_t bytes;
	int n;
	if (!open_report_stream(&got, &bytes, "open the report buffer"))
		return;
	setenv("HALO2_PORT_PIXEL_PLAN", "check", 1);
	port_plan_last_told = 1;  /* Call the exit report here, before closing the stream. */
	port_plan.check = port_plan.code_check = 1;
	port_plan.draws = 10;
	port_plan_draws_all = 15;
	port_code_draws_all = 8;
	port_code_refused_all = 7;
	port_plan_bands[0].compared = 30;
	port_plan_bands[0].color_different = 1;
	port_plan_bands[1].lod_different = 2;
	port_plan_bands[1].finish_different = 3;
	port_plan_bands[0].bytes_compared = 20;
	port_plan_bands[1].bytes_different = 4;
	port_plan_bands[1].code_compared = 11;
	port_plan_bands[0].code_different = 9;
	port_plan_waits[0].spans = 15;
	port_plan_waits[0].redone = 5;
	port_pixel_plan_end(&port_plan);
	port_plan.draws++;
	port_pixel_plan_end(&port_plan);
	port_plan_last_report();
	fclose(reports);
	n = snprintf(expected, sizeof(expected), format, "", 10ul, "", "");
	snprintf(expected + n, sizeof(expected) - n, format, "at the end, ", 15ul, "at the end, ", "at the end, ");
	test_check("draw and exit reports keep their totals and order", got && !strcmp(got, expected));
	free(got);
}

/* Check that the two reports count draws independently. A new byte
   difference triggers only the plan report.
   Run this after test_reports. The last draw reports are at 10 draws
   for the plan and 8 for generated code. Counts of 509 and 507 put
   both reports one draw short of their next 500-draw interval. */
static void test_report_intervals(void)
{
	struct port_last_report last = {0};
	char *got = NULL;
	size_t bytes;
	test_check("an interval ending at counter wrap starts another full interval",
		port_plan_report_due(&last, 0ul - 500, 0) && port_plan_report_due(&last, 0, 0) &&
		!port_plan_report_due(&last, 1, 0) && port_plan_report_due(&last, 500, 0));
	if (!open_report_stream(&got, &bytes, "open the interval buffer"))
		return;
	port_plan.draws = 9;
	port_pixel_plan_end(&port_plan);
	fflush(reports);
	test_check("a plan numbered before the last report can finish later without another report", !bytes);
	port_plan.draws = 509;
	port_code_draws_all = 507;
	port_pixel_plan_end(&port_plan);
	fflush(reports);
	test_check("both reports stay quiet after 499 more draws", !bytes);
	port_plan_bands[0].bytes_different++;
	port_pixel_plan_end(&port_plan);
	fflush(reports);
	test_check("changed bytes trigger only the plan", strstr(got, "509 draws") && !strstr(got, "code check"));
	port_code_draws_all++;
	port_pixel_plan_end(&port_plan);
	fclose(reports);
	test_check("the code check still reports after 500 draws", strstr(got, "508 draws with code") != NULL);
	free(got);
}

int main(void)
{
	test_picture();
	test_frame_handoff();
	test_delivery();
	test_zero_alpha();
	test_wrap();
	test_border();
	test_reports();
	test_report_intervals();
	test_retirement();
	return test_done();
}
