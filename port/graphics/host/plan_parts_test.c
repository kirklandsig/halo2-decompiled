/* Host checks for the plan made before any generated code runs.
   One case left for a decision
   Steps                                                      Why left
   Filter alpha to 0.5 / 255, kill explicitly, then by byte   The paths disagree and the console tie rule is unknown.

   clang --target=x86_64-linux-gnu -O0 -Wno-psabi -ffunction-sections -fdata-sections -Wl,--gc-sections -Iport/platform -Wno-ignored-attributes \
       -fms-extensions port/graphics/host/plan_parts_test.c port/graphics/graphics_formats.c -lm -pthread -o build/plan_parts_test
 */
#include <sys/wait.h>
#include <unistd.h>
#include "../graphics_combiners.h"
#undef PORT_CODE_HOST
#define PORT_CODE_HOST 1
static unsigned char pool[2][PORT_CODE_REGION_BYTES];
static int results, attempts;
static void *port_host_code_memory(size_t size, char const *name);
static void port_host_code_memory_free(void *p) {}
#include "../graphics_combiners.c"
struct port_pixel_plan port_plan_pool[PORT_PLAN_POOL];

/* Pause one allocation while a second completes. Either may fail. */
static void *port_host_code_memory(size_t size, char const *name)
{
	int const which = attempts++;
	if (!which)
		port_code_region(port_plan_pool);
	return results & (1 << which) ? pool[which] : NULL;
}

/* The fallback needs the first texture register. A coordinate stage needs no sampler. */
#include "../graphics_wide.c"
int port_pixel_spread_together(void) { return 0; }
unsigned port_plan_registers_of(struct port_pixel_plan const *p) { return 1u << PORT_REG_T0; }
void port_plan_level_of(struct port_plan_level *l, struct port_sampler const *s, DWORD level) { abort(); }
struct port_kept_level const port_kept_nothing;
struct port_kept_level const *port_kept_of(struct port_plan_level const *l) { return port_kept_none; }
#include "../graphics_passed.c"

/* A fresh process gives each allocation order an empty region. Check the first published block stays visible. */
static int try_order(int bits)
{
	static struct port_pixel_state state;
	struct port_pixel_plan *plan = port_plan_pool;
	int bad = 0;
	results = bits;
	port_code_region(plan);
	if (port_code_region(plan) != (results & 2 ? pool[1] : results ? pool[0] : NULL))
		bad = fprintf(stderr, "FAIL allocate / second %s / first %s / look up region\n",
			results & 2 ? "succeeds" : "fails", results & 1 ? "succeeds" : "fails");
	plan->spans = plan->nearest = plan->used_count = 1;
	state.texture_modes[0] = PORT_MODE_COORDINATES;
	port_plan_wide_of(plan, &state);
	if (!plan->wide || plan->textures[0].held != 15)
		bad = fprintf(stderr, "FAIL coordinate stage lost components\n");
	int names = 0;
	for (unsigned i = 0; i < sizeof(port_passed_stage_rules) / sizeof(*port_passed_stage_rules); i++)
		names += strstr(port_passed_stage_rules[i].name, "BUMPENVL") != NULL;
	if (names != 2)
		bad = fprintf(stderr, "FAIL missing bump environment names\n");
	return !!bad;
}

/* Try all four outcomes. Exchanging the thread names gives the same orders. */
int main(void)
{
	for (int bits = 0; bits < 4; bits++)
	{
		int status;
		pid_t child = fork();
		if (!child)
			_exit(try_order(bits));
		if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status) || WEXITSTATUS(status))
			return 1;
	}
	return 0;
}
