/* port/graphics/host/vulkan_watch.c supplies a stand-in for the host's Vulkan loader (libvulkan.so.1)
   for the backend's tests. The watch normally forwards calls to the host's loader and reports violations
   of the public Vulkan specification. It can simulate other cards, device loss, delays and failed calls.
   README.md lists the rules it checks and the settings.

   Start with watch_start to see how the library opens the loader and reads the settings.
   This file also handles the report, simulated failures and shutdown. While a test runs, it can
   query the watch with watch_ask, request failures with watch_fail and signal shutdown with watch_ended. */

#include "vulkan_watch.h"

#define X(name, result, arguments) result (*real_##name) arguments;
PORT_VULKAN_CALLS(X)
PORT_VULKAN_CALLS_ASKED(X)
#undef X
VkResult (*real_version)(uint32_t *);
VkResult (*real_layers)(uint32_t *, VkLayerProperties *);
void (*real_props2)(VkPhysicalDevice, port_vk_physical_device_properties2 *);
void (*real_features2)(VkPhysicalDevice, port_vk_physical_device_features2 *);
pthread_mutex_t watch_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
pthread_mutex_t commands_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
/* held while the report or the failures asked for are read or changed: the program's threads come to both side by side,
   with watch_lock or without it. Nothing is asked of the driver under it */
static pthread_mutex_t lists_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
int no_loader;
int option_lazy, option_one_lock, option_kinds, option_fill, option_float_depth, option_no_order, option_hollow;
int option_least;
int option_no_draw;
int option_joins;
unsigned long driver_pipelines;
double driver_time, driver_longest;
int family_computes[FAMILY_LIMIT], family_open;
int card_played, option_not_coherent;
char const *families_played;
struct memory_kind memory_kinds[8];
uint32_t memory_kind_count, heap_count, image_kinds, buffer_kinds;
double heap_mb[4], heap_live[4];
VkBool32 features_on[PORT_VK_FEATURE_WORDS], last_features_on[PORT_VK_FEATURE_WORDS];
int order_on, last_order_on;
VkFlags order_parts, last_order_parts;
uint32_t asked_version = VK_API_VERSION_1_0;
unsigned long serials_given, samplers_live;
double option_memory_mb, option_seen_mb;
uint32_t option_layers, option_lanes;
/* the calls to fail: COUNT of them from the FIRST on, with this result; and how often each was made */
enum { FAILURES_MOST = 8 };
static struct { char name[64]; long first, count; int result; long seen; } failures_asked[FAILURES_MOST];
static int failure_count;
unsigned long calls_failed, allocations_most, allocations_live, allocations_made, submissions_made;
double megabytes_live, megabytes_most;
long seen_buffers;
unsigned long codes_compiled, codes_found, code_bytes_given, code_requests;
VkPhysicalDevice open_card, last_card;
pthread_t drawing_thread;
int has_submitted;
enum { REPORTS_MOST = 256 };
static struct { char text[200]; unsigned long count; } reports[REPORTS_MOST];
static int report_count;

/* ---- the report ---- */

/* Write the whole report to the file that WATCH_LOG names, or do nothing without that setting. Each call replaces the
   file, so it holds what the program came to at the last write. */
void write_log(void)
{
	char const *path = getenv("WATCH_LOG");
	FILE *f;
	int i;
	if (!path)
		return;
	pthread_mutex_lock(&lists_lock);
	f = fopen(path, "w");
	if (!f)
	{
		pthread_mutex_unlock(&lists_lock);
		return;
	}
	for (i = 0; i < report_count; i++)
		fprintf(f, "REPORT %lu x %s\n", reports[i].count, reports[i].text);
	fprintf(f, "TOTAL reports %d, submissions %lu, allocations live at most %lu (%.0f MB), made %lu, failed calls %lu\n",
		report_count, submissions_made, allocations_most, megabytes_most, allocations_made, calls_failed);
	if (getenv("WATCH_CODE"))
		fprintf(f, "CODE compiled %lu, found %lu, bytes given %lu, asked for %lu times\n", codes_compiled, codes_found,
			code_bytes_given, code_requests);
	if (getenv("WATCH_HALF"))
		fprintf(f, "HALF rounded %lu results\n", halves_rounded);
	if (option_no_draw)
		fprintf(f, "DRIVER made %lu pipelines, %.1f ms each, %.1f the longest\n", driver_pipelines,
			driver_pipelines ? driver_time / (double)driver_pipelines : 0.0, driver_longest);
	fclose(f);
	pthread_mutex_unlock(&lists_lock);
}

/* Record a broken rule. The report has one line per distinct text after truncation to 199 bytes, with its count.
   A new text also writes the report out. After REPORTS_MOST different texts, new ones are dropped. */
void report(char const *format, ...)
{
	char text[sizeof(reports[0].text)];
	va_list args;
	int i;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	pthread_mutex_lock(&lists_lock);
	for (i = 0; i < report_count && strcmp(reports[i].text, text);)
		i++;
	if (i < report_count)
		reports[i].count++;
	else if (report_count < REPORTS_MOST)
	{
		strcpy(reports[report_count].text, text);
		reports[report_count++].count = 1;
		write_log();
	}
	pthread_mutex_unlock(&lists_lock);
}

/* ---- a call that fails, a card that is lost, slow or silent ---- */

int device_is_lost, openings_to_refuse;
double first_loss_at;

double milliseconds(void)
{
	struct timespec clock;
	clock_gettime(CLOCK_MONOTONIC, &clock);
	return clock.tv_sec * 1000.0 + clock.tv_nsec / 1e6;
}

/* the open device is lost from here on (WATCH_LOST, or a call that WATCH_FAIL has say so) */
void device_lose(void)
{
	if (!device_is_lost)
		openings_to_refuse = getenv("WATCH_GONE") ? atoi(getenv("WATCH_GONE")) : 0;
	if (!first_loss_at)
		first_loss_at = milliseconds();
	device_is_lost = 1;
}

/* Count one more call of this name. Return 1 and set *result if it is one of those to fail, else return 0.
   A result of VK_ERROR_DEVICE_LOST also loses the open device. */
int call_fails(char const *name, int *result)
{
	int i, hit = 0;
	/* After an unanswered wait, report creation and allocation calls on the drawing thread except for
	   vkCreateInstance and vkCreateDevice. */
	if (device_given_up && pthread_equal(pthread_self(), drawing_thread) &&
		(!strncmp(name, "vkCreate", 8) || !strncmp(name, "vkAllocate", 10)) && strcmp(name, "vkCreateInstance") &&
		strcmp(name, "vkCreateDevice"))
		report("%s on a device that hangs", name);
	pthread_mutex_lock(&lists_lock);
	for (i = 0; i < failure_count; i++)
		if (!strcmp(failures_asked[i].name, name))
		{
			long n = ++failures_asked[i].seen;
			if (n >= failures_asked[i].first && n < failures_asked[i].first + failures_asked[i].count)
			{
				*result = failures_asked[i].result;
				calls_failed++;
				hit = 1;
				if (*result == VK_ERROR_DEVICE_LOST)
					device_lose();
			}
		}
	pthread_mutex_unlock(&lists_lock);
	return hit;
}

/* Sleep for the simulated delay, resuming the remaining time after an interruption. */
void sleep_milliseconds(long ms)
{
	struct timespec rest = { ms / 1000, ms % 1000 * 1000000 };
	while (nanosleep(&rest, &rest))
		;
}

/* Sleep for the number of milliseconds in WATCH_SLOW if it names this call. */
void call_slow(char const *name)
{
	char const *v = getenv("WATCH_SLOW");
	size_t n = strlen(name);
	if (v && !strncmp(v, name, n) && v[n] == ':')
		sleep_milliseconds(atol(v + n + 1));
}

int device_hangs, device_given_up;
long waits_unanswered;
double device_hangs_from;

/* whether the device that hangs still says nothing: for good, or until WATCH_HANG_MS are over */
int device_silent(void)
{
	char const *v = getenv("WATCH_HANG_MS");
	return device_hangs && !(v && milliseconds() - device_hangs_from >= atof(v));
}

/* Simulate a wait of t nanoseconds on a device that does not answer.
   Sleep for at most one second because no answer will come.
   Treat a wait longer than a minute as unlimited. Report it and return without sleeping. */
void wait_that_hangs(char const *name, uint64_t t)
{
	struct timespec const rest = { t < 1000000000u ? 0 : 1, t < 1000000000u ? (long)t : 0 };
	if (t > 60000000000ull)
		report("%s without a limit on a device that hangs", name);
	else
		nanosleep(&rest, NULL);
}

int devices_opened;
long device_submits;

/* Returns the submission number that WATCH_LOST or WATCH_HANG selects for the open device.
   The setting lists one number per device in opening order, separated by commas.
   Only devices for which the backend calls vkGetDeviceQueue count.
   Returns zero if the setting gives no number for this device. */
long submission_asked(char const *setting)
{
	char const *v = getenv(setting);
	int i;
	for (i = 1; v && i < devices_opened; i++)
		if ((v = strchr(v, ',')) != NULL)
			v++;
	return v ? atol(v) : 0;
}

/* ---- WATCH_NODRAW: what the driver is not asked ---- */

/* Skip a driver call that has no output to fill. Ignore all arguments.
   Calls that expect a result get VK_SUCCESS. */
static VkResult driver_not_asked(void)
{
	return 0;
}

/* Give a simulated fence, image, image view, framebuffer or memory allocation
   a unique handle and return VK_SUCCESS. */
static VkResult own_handle(VkDevice d, const void *i, const void *a, uint64_t *handle)
{
	static uint64_t last;
	*handle = __atomic_add_fetch(&last, 1, __ATOMIC_SEQ_CST);
	return 0;
}

/* Replace the driver's vkCmd calls and the calls listed here for WATCH_NODRAW. The commands, the submissions, the images
   and the memory are then this library's own. The shaders and pipelines stay the driver's. */
static void driver_ask_less(void)
{
#define X(name, result, arguments) \
	if (!strncmp(#name, "vkCmd", 5)) \
		real_##name = (result (*) arguments)(void (*)(void))driver_not_asked;
	PORT_VULKAN_CALLS(X)
#undef X
#define OWN(name, call) real_##name = (__typeof__(real_##name))(void (*)(void))call
	OWN(vkCreateFence, own_handle);
	OWN(vkDestroyFence, driver_not_asked);
	OWN(vkResetFences, driver_not_asked);
	OWN(vkWaitForFences, driver_not_asked);
	OWN(vkGetFenceStatus, driver_not_asked);
	OWN(vkQueueSubmit, driver_not_asked);
	OWN(vkBeginCommandBuffer, driver_not_asked);
	OWN(vkEndCommandBuffer, driver_not_asked);
	OWN(vkCreateImage, own_handle);
	OWN(vkDestroyImage, driver_not_asked);
	OWN(vkBindImageMemory, driver_not_asked);
	OWN(vkCreateImageView, own_handle);
	OWN(vkDestroyImageView, driver_not_asked);
	OWN(vkCreateFramebuffer, own_handle);
	OWN(vkDestroyFramebuffer, driver_not_asked);
	OWN(vkUpdateDescriptorSets, driver_not_asked);
	OWN(vkAllocateMemory, own_handle);
	OWN(vkFreeMemory, driver_not_asked);
	OWN(vkUnmapMemory, driver_not_asked);
	OWN(vkBindBufferMemory, driver_not_asked);
	OWN(vkGetImageMemoryRequirements, own_image_size);
	OWN(vkMapMemory, own_bytes);
	/* check_ranges still tracks visibility when there is no driver call. */
	real_vkFlushMappedMemoryRanges = NULL;
	real_vkInvalidateMappedMemoryRanges = NULL;
	OWN(vkGetQueryPoolResults, own_counts);
#undef OWN
}

/* ---- the library's start ---- */

/* Read the settings only if the host's loader opens. */
__attribute__((constructor)) static void watch_start(void)
{
	/* Use the system loader's full name. The bare name is this library's. */
	static char const *const places[] = {
#if defined(__x86_64__)
		"/usr/lib/x86_64-linux-gnu/", "/usr/lib64/", "/lib/x86_64-linux-gnu/",
#else
		"/usr/lib/i386-linux-gnu/", "/usr/lib32/", "/lib/i386-linux-gnu/",
#endif
		"/usr/lib/", "/lib/" };
	void *loader = NULL;
	char *v;
	unsigned k;
	for (k = 0; !loader && k < sizeof(places) / sizeof(places[0]); k++)
	{
		char path[80];
		snprintf(path, sizeof(path), "%slibvulkan.so.1", places[k]);
		loader = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	}
	if (!loader)
	{
		/* (vkCreateInstance then says that there is no driver) */
		fprintf(stderr, "vulkan_watch: no loader of the host's own found\n");
		no_loader = 1;
		return;
	}
#define X(name, result, arguments) real_##name = (result (*) arguments)dlsym(loader, #name);
	PORT_VULKAN_CALLS(X)
	PORT_VULKAN_CALLS_ASKED(X)
#undef X
	real_version = (VkResult (*)(uint32_t *))dlsym(loader, "vkEnumerateInstanceVersion");
	*(void **)&real_layers = dlsym(loader, "vkEnumerateInstanceLayerProperties");
	real_props2 = (void (*)(VkPhysicalDevice, port_vk_physical_device_properties2 *))dlsym(loader,
		"vkGetPhysicalDeviceProperties2");
	*(void **)&real_features2 = dlsym(loader, "vkGetPhysicalDeviceFeatures2");
	/* the settings (README.md) */
	option_lazy = getenv("WATCH_LAZY") != NULL;
	option_one_lock = getenv("WATCH_LOCK") != NULL;
	option_kinds = getenv("WATCH_KINDS") != NULL;
	option_fill = getenv("WATCH_FILL") != NULL;
	option_float_depth = getenv("WATCH_FLOAT") != NULL;
	option_no_order = getenv("WATCH_NOORDER") != NULL;
	option_memory_mb = getenv("WATCH_MB") ? atof(getenv("WATCH_MB")) : 0;
	option_hollow = getenv("WATCH_HOLLOW") != NULL;
	option_seen_mb = getenv("WATCH_SEEN") ? atof(getenv("WATCH_SEEN")) : 0;
	option_least = getenv("WATCH_LEAST") != NULL;
	option_layers = getenv("WATCH_LAYERS") ? (uint32_t)atol(getenv("WATCH_LAYERS")) : 0;
	option_lanes = getenv("WATCH_LANES") ? (uint32_t)atol(getenv("WATCH_LANES")) : 0;
	option_joins = getenv("WATCH_JOINS") != NULL;
	option_no_draw = getenv("WATCH_NODRAW") != NULL;
	if (option_no_draw)
	{
		option_kinds = 1;                       /* Use simulated types for the watch's own memory. */
		driver_ask_less();
	}
	card_played = card_named(getenv("WATCH_CARD"));
	option_not_coherent = getenv("WATCH_STALE") != NULL;
	kinds_set();
	families_played = getenv("WATCH_FAMILIES") ? getenv("WATCH_FAMILIES") :
		card_played ? made_cards[card_played].families : NULL;
	/* call:first:count:result, one after another; FIRST is the first call to fail, counted from 1. Without the last two
	   one call fails, for want of memory */
	v = getenv("WATCH_FAIL");
	while (v && *v && failure_count < FAILURES_MOST)
	{
		failures_asked[failure_count].count = 1;
		failures_asked[failure_count].result = VK_ERROR_OUT_OF_DEVICE_MEMORY;
		if (sscanf(v, "%63[^:]:%ld:%ld:%d", failures_asked[failure_count].name, &failures_asked[failure_count].first,
			&failures_asked[failure_count].count, &failures_asked[failure_count].result) >= 2)
			failure_count++;
		v = strchr(v, ',');
		if (v)
			v++;
	}
}

/* ---- the program's end ---- */

int threads_in_driver, threads_allocating;
long pipelines_asked;
static int driver_data_made, driver_data_gone;

static void driver_data_goes(void)
{
	__atomic_store_n(&driver_data_gone, 1, __ATOMIC_SEQ_CST);
}

/* Stand in for the data that a layer or a driver makes at the first graphics pipeline asked for. There is no real data:
   the first call registers driver_data_goes, which marks it as gone at exit. That runs before every exit-time function
   registered earlier, so those must leave the driver alone. */
void driver_data_make(void)
{
	if (!__atomic_exchange_n(&driver_data_made, 1, __ATOMIC_SEQ_CST))
		atexit(driver_data_goes);
}

void check_driver_data(char const *call)
{
	if (__atomic_load_n(&driver_data_gone, __ATOMIC_SEQ_CST))
		report("%s in an exit-time function, after the library's own data is gone", call);
}

/* Report what is still open or under way once the exit-time functions have run, and write the report for the last time.
   A device that hangs is left open on purpose, so neither it nor its commands are reported. */
__attribute__((destructor)) static void watch_finish(void)
{
	if (open_device && !device_hangs)
		report("the program ends with its device open");
	if (__atomic_load_n(&threads_in_driver, __ATOMIC_SEQ_CST))
		report("the program ends while a thread makes a pipeline");
	if (submission_recorded > submission_finished + 1 && !device_hangs)
		report("the program ends while its commands are out");
	write_log();
}

/* ---- what a test program tells and asks while it runs (watch_bridge.c, watch_test.cpp) ---- */

int backend_ended, instances_making;

/* A test program calls this when the backend's end is over. It reports any vkCreateInstance calls
   it finds in progress. Each vkCreateInstance that sees the flag also reports itself. */
EXPORT void watch_ended(void)
{
	__atomic_store_n(&backend_ended, 1, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&instances_making, __ATOMIC_SEQ_CST))
		report("the backend's end was over with a thread in vkCreateInstance");
}

/* Answers a test program's requests by name. Returns -1 for an unknown request.
   "live" counts current memory allocations and "mb" gives the whole MiB charged against WATCH_MB.
   "asked" counts graphics pipeline requests so far and "inside" counts threads now creating pipelines or
   requesting memory.
   "seen" counts buffer bindings to simulated device-local, host-visible memory before the driver answers.
   "silent" returns 1 while the simulated hang makes fence waits time out.
   After WATCH_HANG_MS it returns 0, but the watch still holds back submissions and reports fences as not ready.
   "unanswered" counts fence waits that time out during a hang.
   "rest" waits for the host driver to finish work it received before the hang, since its compiler can crash at
   exit. It returns the driver's result or 0 if no device is open. */
EXPORT long watch_ask(char const *what)
{
	if (!strcmp(what, "inside"))
		return __atomic_load_n(&threads_in_driver, __ATOMIC_SEQ_CST) + __atomic_load_n(&threads_allocating, __ATOMIC_SEQ_CST);
	if (!strcmp(what, "silent"))
		return device_silent();
	if (!strcmp(what, "unanswered"))
		return waits_unanswered;
	if (!strcmp(what, "rest"))
		return open_device ? real_vkDeviceWaitIdle(open_device) : 0;
	if (!strcmp(what, "live"))
		return (long)allocations_live;
	if (!strcmp(what, "asked"))
		return __atomic_load_n(&pipelines_asked, __ATOMIC_SEQ_CST);
	if (!strcmp(what, "seen"))
		return seen_buffers;
	return !strcmp(what, "mb") ? (long)megabytes_live : -1;
}

/* Set the first matching entry to fail the next COUNT calls with this result.
   A count of zero cancels failures from that entry. Other entries for the same name still apply.
   If the name is new, add an entry unless the table is full. */
EXPORT void watch_fail(char const *name, long count, int result)
{
	int i;
	pthread_mutex_lock(&lists_lock);
	for (i = 0; i < failure_count && strcmp(failures_asked[i].name, name);)
		i++;
	if (i < FAILURES_MOST)
	{
		if (i == failure_count)
		{
			snprintf(failures_asked[i].name, sizeof(failures_asked[i].name), "%s", name);
			failures_asked[i].seen = 0;
			failure_count++;
		}
		failures_asked[i].first = failures_asked[i].seen + 1;
		failures_asked[i].count = count;
		failures_asked[i].result = result;
	}
	pthread_mutex_unlock(&lists_lock);
}
