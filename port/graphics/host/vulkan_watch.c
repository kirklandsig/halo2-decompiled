/* port/graphics/host/vulkan_watch.c: a stand-in for the host's Vulkan loader (libvulkan.so.1) for the backend's
   tests, by the public specification. Every call goes on to the host's own loader, and on the way the
   specification's rules are held: what breaks one is reported. It can also stand for cards this PC has
   not, and lose, slow or refuse what it is asked to. README.md has the rules it holds and its settings.

   This file has the settings, the report, the faults asked for, and the library's start and end. */

#include "vulkan_watch.h"

#define X(name, result, arguments) result (*real_##name) arguments;
PORT_VULKAN_CALLS(X)
#undef X
VkResult (*real_version)(uint32_t *);
VkResult (*real_layers)(uint32_t *, VkLayerProperties *);
void (*real_props2)(VkPhysicalDevice, port_vk_physical_device_properties2 *);
void (*real_features2)(VkPhysicalDevice, port_vk_physical_device_features2 *);
VkResult (*real_image_most)(VkPhysicalDevice, uint32_t, uint32_t, uint32_t, VkFlags, VkFlags,
	VkImageFormatProperties *);
VkResult (*real_flush)(VkDevice, uint32_t, const mapped_range *),
	(*real_invalidate)(VkDevice, uint32_t, const mapped_range *);
pthread_mutex_t watch_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
pthread_mutex_t commands_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
int no_loader;
int option_lazy, option_one_lock, option_kinds, option_fill, option_float_depth, option_no_order, option_hollow;
int option_least;
int option_no_draw;
unsigned long driver_pipelines;
double driver_time, driver_longest;
int family_computes[16], family_open;
int card_played, option_not_coherent;
char const *families_played;
struct memory_kind memory_kinds[8];
uint32_t memory_kind_count, heap_count, image_kinds, buffer_kinds;
double heap_mb[4], heap_live[4];
VkBool32 features_on[PORT_VK_FEATURE_WORDS], last_features_on[PORT_VK_FEATURE_WORDS];
int order_on, last_order_on;
uint32_t asked_version = VK_API_VERSION_1_0;
unsigned long serials_given, samplers_live;
double option_memory_mb, option_seen_mb;
uint32_t option_layers, option_lanes;
static struct { char name[64]; long first, count; int result; long seen; } failures_asked[8];
static int failure_count;
unsigned long calls_failed, allocations_most, allocations_live, allocations_made, submissions_made;
double megabytes_live, megabytes_most;
long seen_buffers;
unsigned long codes_compiled, codes_found, code_bytes_given, code_bytes_asked;
VkPhysicalDevice open_card, last_card;
pthread_t drawing_thread;
int has_drawn;
static struct { char text[200]; unsigned long count; } reports[256];
static int report_count;

void write_log(void)
{
	char const *path = getenv("WATCH_LOG");
	FILE *f = path ? fopen(path, "w") : NULL;
	int i;
	if (!f)
		return;
	for (i = 0; i < report_count; i++)
		fprintf(f, "REPORT %lu x %s\n", reports[i].count, reports[i].text);
	fprintf(f, "TOTAL reports %d, submissions %lu, allocations live at most %lu (%.0f MB), made %lu, failed calls %lu\n",
		report_count, submissions_made, allocations_most, megabytes_most, allocations_made, calls_failed);
	if (getenv("WATCH_CODE"))
		fprintf(f, "CODE compiled %lu, found %lu, bytes given %lu, asked for %lu times\n", codes_compiled, codes_found,
			code_bytes_given, code_bytes_asked);
	if (option_no_draw)
		fprintf(f, "DRIVER made %lu pipelines, %.1f ms each, %.1f the longest\n", driver_pipelines,
			driver_pipelines ? driver_time / (double)driver_pipelines : 0.0, driver_longest);
	fclose(f);
}

void report(char const *format, ...)
{
	char text[200];
	va_list args;
	int i;
	va_start(args, format);
	vsnprintf(text, sizeof(text), format, args);
	va_end(args);
	for (i = 0; i < report_count; i++)
		if (!strcmp(reports[i].text, text))
		{
			reports[i].count++;
			return;
		}
	if (report_count == 256)
		return;
	strcpy(reports[report_count].text, text);
	reports[report_count++].count = 1;
	write_log();
}

int device_is_lost, openings_to_refuse;
double first_loss_at;

double milliseconds(void)
{
	struct timespec clock;
	clock_gettime(CLOCK_MONOTONIC, &clock);
	return clock.tv_sec * 1000.0 + clock.tv_nsec / 1e6;
}

void device_lose(void)
{
	if (!device_is_lost)
		openings_to_refuse = getenv("WATCH_GONE") ? atoi(getenv("WATCH_GONE")) : 0;
	if (!first_loss_at)
		first_loss_at = milliseconds();
	device_is_lost = 1;
}

int call_fails(char const *name, int *result)
{
	int i, hit = 0;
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
	return hit;
}

/* WATCH_SLOW's call, a rest before it */
void call_slow(char const *name)
{
	char const *v = getenv("WATCH_SLOW");
	size_t n = strlen(name);
	struct timespec rest;
	long ms;
	if (!v || strncmp(v, name, n) || v[n] != ':')
		return;
	ms = atol(v + n + 1);
	rest.tv_sec = ms / 1000;
	rest.tv_nsec = ms % 1000 * 1000000;
	while (nanosleep(&rest, &rest))
		;
}

int device_hangs;
double device_hangs_from;

int device_silent(void)
{
	char const *v = getenv("WATCH_HANG_MS");
	return device_hangs && !(v && milliseconds() - device_hangs_from >= atof(v));
}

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

long submission_asked(char const *setting)
{
	char const *v = getenv(setting);
	int i;
	for (i = 1; v && i < devices_opened; i++)
		if ((v = strchr(v, ',')) != NULL)
			v++;
	return v ? atol(v) : 0;
}

/* WATCH_NODRAW: what the driver is not asked. (A call with any arguments may
   end in one that reads none of them, or the first few) */
static VkResult driver_not_asked(void)
{
	return 0;
}

static VkResult own_handle(VkDevice d, const void *i, const void *a, uint64_t *handle)
{
	static uint64_t last;
	*handle = __atomic_add_fetch(&last, 1, __ATOMIC_SEQ_CST);
	return 0;
}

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
	OWN(vkGetQueryPoolResults, own_counts);
#undef OWN
}

__attribute__((constructor)) static void watch_start(void)
{
	/* the host's own loader, where hosts keep a 32-bit program's (by its
	   whole name: the bare one is this file's) */
	static char const *const places[] = { "/usr/lib/i386-linux-gnu/", "/usr/lib32/", "/lib/i386-linux-gnu/",
		"/usr/lib/", "/lib/" };
	void *l = NULL;
	char *v;
	unsigned k;
	for (k = 0; !l && k < sizeof(places) / sizeof(places[0]); k++)
	{
		char path[80];
		snprintf(path, sizeof(path), "%slibvulkan.so.1", places[k]);
		l = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	}
	if (!l)
	{
		/* every call then answers that there is no device */
		fprintf(stderr, "vulkan_watch: no loader of the host's own found\n");
		no_loader = 1;
		return;
	}
#define X(name, result, arguments) real_##name = (result (*) arguments)dlsym(l, #name);
	PORT_VULKAN_CALLS(X)
#undef X
	real_version = (VkResult (*)(uint32_t *))dlsym(l, "vkEnumerateInstanceVersion");
	*(void **)&real_layers = dlsym(l, "vkEnumerateInstanceLayerProperties");
	real_props2 = (void (*)(VkPhysicalDevice, port_vk_physical_device_properties2 *))dlsym(l,
		"vkGetPhysicalDeviceProperties2");
	*(void **)&real_features2 = dlsym(l, "vkGetPhysicalDeviceFeatures2");
	*(void **)&real_image_most = dlsym(l, "vkGetPhysicalDeviceImageFormatProperties");
	*(void **)&real_flush = dlsym(l, "vkFlushMappedMemoryRanges");
	*(void **)&real_invalidate = dlsym(l, "vkInvalidateMappedMemoryRanges");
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
	option_no_draw = getenv("WATCH_NODRAW") != NULL;
	if (option_no_draw)
	{
		option_kinds = 1;                       /* (the driver counts none without its card) */
		driver_ask_less();
	}
	card_played = card_named(getenv("WATCH_CARD"));
	option_not_coherent = getenv("WATCH_STALE") != NULL;
	kinds_set();
	families_played = getenv("WATCH_FAMILIES") ? getenv("WATCH_FAMILIES") :
		card_played ? made_cards[card_played].families : NULL;
	v = getenv("WATCH_FAIL");
	while (v && *v && failure_count < 8)
	{
		failures_asked[failure_count].count = 1;
		failures_asked[failure_count].result = -2;
		if (sscanf(v, "%63[^:]:%ld:%ld:%d", failures_asked[failure_count].name, &failures_asked[failure_count].first,
			&failures_asked[failure_count].count,
			&failures_asked[failure_count].result) >= 2)
			failure_count++;
		v = strchr(v, ',');
		if (v)
			v++;
	}
}

__attribute__((destructor)) static void watch_finish(void);
int threads_in_driver;
long pipelines_asked;
static int driver_data_made, driver_data_gone;

static void driver_data_goes(void)
{
	__atomic_store_n(&driver_data_gone, 1, __ATOMIC_SEQ_CST);
}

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

static void watch_finish(void)
{
	if (open_device && !device_hangs)
		report("the program ends with its device open");
	if (__atomic_load_n(&threads_in_driver, __ATOMIC_SEQ_CST))
		report("the program ends while a thread makes a pipeline");
	if (submission_recorded > submission_finished + 1 && !device_hangs)
		report("the program ends while its commands are out");
	write_log();
}

int backend_ended, instances_making;

EXPORT void watch_ended(void)
{
	__atomic_store_n(&backend_ended, 1, __ATOMIC_SEQ_CST);
	if (__atomic_load_n(&instances_making, __ATOMIC_SEQ_CST))
		report("the backend's end was over with a thread in vkCreateInstance");
}

/* what the program asks while it runs: the allocations live, the pipelines asked for so far,
   the buffers in the fourth kind of memory (WATCH_SEEN), the device's memory live in MB; and
   calls that fail from now on, COUNT of them */
/* "inside": the threads that make a pipeline now; "silent": whether the device
   still hangs; "rest": the host's own driver comes to the end of what it was
   given before the pretended hang (its compiler would crash as the program
   ends) */
EXPORT long watch_ask(char const *what)
{
	if (!strcmp(what, "inside"))
		return __atomic_load_n(&threads_in_driver, __ATOMIC_SEQ_CST);
	if (!strcmp(what, "silent"))
		return device_silent();
	if (!strcmp(what, "rest"))
		return open_device ? real_vkDeviceWaitIdle(open_device) : 0;
	return !strcmp(what, "live") ? (long)allocations_live : !strcmp(what, "asked") ? __atomic_load_n(&pipelines_asked,
		__ATOMIC_SEQ_CST) :
		!strcmp(what, "seen") ? seen_buffers : !strcmp(what, "mb") ? (long)megabytes_live : -1;
}

EXPORT void watch_fail(char const *name, long count, int result)
{
	int i;
	pthread_mutex_lock(&watch_lock);
	for (i = 0; i < failure_count && strcmp(failures_asked[i].name, name);)
		i++;
	if (i < 8)
	{
		if (i == failure_count)
		{
			snprintf(failures_asked[i].name, sizeof(failures_asked[i].name), "%s", name);
			failures_asked[i].seen = 0;
		}
		failures_asked[i].first = failures_asked[i].seen + 1;
		failures_asked[i].count = count;
		failures_asked[i].result = result;
		failure_count += i == failure_count;
	}
	pthread_mutex_unlock(&watch_lock);
}
