/* port/graphics/vulkan/driver_code.h: saves the driver's Vulkan pipeline cache for the next start.
   Start at port_vk_code_open. port_vk_code_more starts the writer when the cache has data.
   port_vk_code_main runs the writer and port_vk_code_close stops it.
   Part of graphics_vulkan.c.

   Pipelines are normally asked for with the interface's cache object, which
   several threads may use at once. The driver can keep what it compiles there.
   The object's bytes go to a file, and the next run's object begins with them
   (graphics_code.c has the file, and which bytes a driver is given at all).
   So a second start may wait less for the compiler.

   A separate thread reads and saves the cache because the driver may take a while
   to return several megabytes. It normally waits 20 seconds after the first
   unsaved pipeline. At device close it tries to save pending changes immediately unless
   the device is lost or hung.
   The backend checks for data beyond the cache header after each of the first
   PORT_VK_CODE_TRIES graphics pipelines it successfully creates with the cache,
   until it finds some. It then tries once to start the writer, even if the attempt fails.
   The driver that draws on the processor keeps its code in a folder of its own
   and puts nothing in the cache (port_code_folder). In that case the backend
   starts no writer and writes no file. */
#ifndef PORT_VK_CODE_REST                /* (a test's build has shorter ones) */
#define PORT_VK_CODE_REST 20000          /* milliseconds from the first pipeline not written yet to the writing */
#endif
#define PORT_VK_CODE_TRIES 16            /* the first pipelines, after each of which an empty object is looked at again */
static VkPipelineCache port_vk_code;
static struct port_code_card port_vk_code_card;
static pthread_mutex_t port_vk_code_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_vk_code_signal = PTHREAD_COND_INITIALIZER;
static pthread_t port_vk_code_thread;
static int port_vk_code_runs;            /* the thread: 0 none, 1 begun, 2 none to be had */
static int port_vk_code_ends;            /* it is to end: 1 once it has written what is left, 2 at once */
static int port_vk_code_alive;           /* the thread has not ended yet */
static int port_vk_gone;                 /* the open device was lost, also where it is not opened again (port_vk_broke) */
/* pipelines made, and how many there were when the thread last began to write (also where the writing failed) */
static unsigned long port_vk_code_made, port_vk_code_taken;
static size_t port_vk_code_size;         /* the object's bytes when they were last asked for (the thread's) */
/* for the notes: the bytes this cache began with, those written last, how often */
static unsigned long port_vk_code_counts[3];

void port_vulkan_code_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vk_code_lock);
	memcpy(counts, port_vk_code_counts, sizeof(port_vk_code_counts));
	pthread_mutex_unlock(&port_vk_code_lock);
}

/* the object of a device just opened, with the bytes kept of its card and driver
   where there are any */
static void port_vk_code_open(void)
{
	static port_vk_physical_device_properties properties;
	VkPipelineCacheCreateInfo info;
	void *bytes;
	size_t size;
	port_vk_code = VK_NULL_HANDLE;
	if (!port_code_wanted())
		return;
#ifdef __APPLE__
	/* On a Mac, only HALO2_PORT_DRIVER_CODE=1 enables driver-code.bin.
	   MoltenVK caches Metal source here. Metal keeps the compiled code separately.
	   MoltenVK holds the cache lock through translation and compilation and
	   recompiles saved sources one at a time when it opens the cache. */
	{
		char const *v = getenv("HALO2_PORT_DRIVER_CODE");
		if (!v || v[0] != '1' || v[1])
			return;
	}
#endif
	memset(&properties, 0, sizeof(properties));
	vkGetPhysicalDeviceProperties(port_vk_physical, &properties);
	port_vk_code_card.vendor = properties.vendorID;
	port_vk_code_card.device = properties.deviceID;
	port_vk_code_card.driver = properties.driverVersion;
	memcpy(port_vk_code_card.mark, properties.pipelineCacheUUID, sizeof(port_vk_code_card.mark));
	bytes = port_code_read(&port_vk_code_card, &size);
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
	info.initialDataSize = size;
	info.pInitialData = bytes;
	if (vkCreatePipelineCache(port_vk_device, &info, NULL, &port_vk_code) != VK_SUCCESS)
	{
		/* Retry with an empty cache. If that fails, build pipelines without one. */
		info.initialDataSize = size = 0;
		info.pInitialData = NULL;
		if (vkCreatePipelineCache(port_vk_device, &info, NULL, &port_vk_code) != VK_SUCCESS)
			port_vk_code = VK_NULL_HANDLE;
	}
	free(bytes);
	port_vk_code_counts[0] = (unsigned long)size;
	port_vk_code_made = port_vk_code_taken = 0;
	port_vk_code_size = size;
	port_vk_code_runs = port_vk_code_ends = 0;
}

/* Saves the pipeline cache when its size changes. The cache only grows and can
   still contain entries from earlier versions of the port and other settings.
   If a cache loaded from disk exceeds PORT_CODE_BYTES, delete the file so the
   next run starts with an empty cache. If a cache that starts empty exceeds
   the same limit, save as much as fits. Vulkan guarantees that the driver can
   use the partial data too.
   Both calls of vkGetPipelineCacheData get the device and the cache as they were when this
   function began. A driver that hangs may hold the first call for so long that the game's thread
   gives up the card meanwhile and clears port_vk_code (port_vk_code_close) and port_vk_device
   (port_vk_release_device). A device that hung is never destroyed, so the old handles still count. */
static void port_vk_code_write(void)
{
	VkDevice const device = port_vk_device;
	VkPipelineCache const code = port_vk_code;
	size_t size = 0;
	void *bytes;
	VkResult got;
	if (vkGetPipelineCacheData(device, code, &size, NULL) != VK_SUCCESS || !size)
		return;
	/* Use a change in cache size as the signal to write. */
	if (size == port_vk_code_size)
		return;
	port_vk_code_size = size;
	if (size > PORT_CODE_BYTES && port_vk_code_counts[0])
	{
		port_code_forget();
		return;
	}
	/* (some room more: another thread may be adding to it) */
	size = size + size / 16 < PORT_CODE_BYTES ? size + size / 16 : PORT_CODE_BYTES;
	bytes = malloc(size);
	if (!bytes)
		return;
	got = vkGetPipelineCacheData(device, code, &size, bytes);
	if ((got == VK_SUCCESS || got == VK_INCOMPLETE) && port_code_write(&port_vk_code_card, bytes, size))
	{
		pthread_mutex_lock(&port_vk_code_lock);
		port_vk_code_counts[1] = (unsigned long)size;
		port_vk_code_counts[2]++;
		pthread_mutex_unlock(&port_vk_code_lock);
	}
	free(bytes);
}

/* Advances a monotonic deadline by the requested milliseconds, carrying any whole second. */
static void port_vk_add_milliseconds(struct timespec *until, long milliseconds)
{
	until->tv_sec += milliseconds / 1000;
	until->tv_nsec += milliseconds % 1000 * 1000000;
	if (until->tv_nsec >= 1000000000)
	{
		until->tv_nsec -= 1000000000;
		until->tv_sec++;
	}
}

#ifdef PORT_ANDROID_APP
/* port_android_keep_programs asks the writer to save everything made so
   far and waits for that before the app acknowledges a pause. A paused
   app can disappear without a normal device close.
   The writer waits for the driver, and one that does not answer would
   keep the app from pausing. After PORT_APP_PAUSE_MS the pause goes
   on without it, and the app leaves its screen alone until it answers.
   port_vk_code_requested: a pause asks for a write that has not begun.
   port_vk_code_writing: the writer is writing.
   port_vk_code_late: a pause goes on without the writer, which has not
   yet signaled completion. */
static int port_vk_code_requested, port_vk_code_writing, port_vk_code_late;

void port_android_keep_programs(void)
{
	struct timespec until;
	clock_gettime(CLOCK_MONOTONIC, &until);
	port_vk_add_milliseconds(&until, PORT_APP_PAUSE_MS);
	pthread_mutex_lock(&port_vk_code_lock);
	if (port_vk_code_runs == 1 && !port_vk_code_ends && !port_vk_code_late)
	{
		port_vk_code_requested = port_vk_code_made != port_vk_code_taken;
		pthread_cond_broadcast(&port_vk_code_signal);
		while ((port_vk_code_requested || port_vk_code_writing) && !port_vk_code_late)
			port_vk_code_late = pthread_cond_clockwait(&port_vk_code_signal, &port_vk_code_lock,
				CLOCK_MONOTONIC, &until) != 0;
		if (port_vk_code_late)
		{
			static int told;
			port_android_driver_answers(0);
			if (!told++)
				fprintf(stderr, "graphics: the graphics driver has not answered for %d seconds as the app pauses. "
					"The app goes on without it and shows no picture until it answers\n", PORT_APP_PAUSE_MS / 1000);
		}
	}
	pthread_mutex_unlock(&port_vk_code_lock);
}

/* The writer is back from the driver (with the lock). */
static void port_vk_code_answered(void)
{
	if (port_vk_code_late)
		port_android_driver_answers(1);
	port_vk_code_late = 0;
	pthread_cond_broadcast(&port_vk_code_signal);
}

/* The writer holds port_vk_code_lock when it checks or answers a pause.
   Shorten the first wait and any wait while the app prepares a picture.
   Keep the fractional part of the configured delay. */
static long port_vk_code_delay(void)
{
	if (!port_vk_code_counts[2] || port_android_preparing())
		return 1000 + PORT_VK_CODE_REST % 1000;
	return PORT_VK_CODE_REST;
}

static void port_vk_code_begin_write(void)
{
	port_vk_code_requested = 0;
	port_vk_code_writing = 1;
}

static void port_vk_code_end_write(void)
{
	port_vk_code_writing = 0;
	port_vk_code_answered();
}

static void port_vk_code_cancel_request(void)
{
	/* A pause may still be waiting for a write after device loss. */
	port_vk_code_requested = 0;
	port_vk_code_answered();
}
#else
enum { port_vk_code_requested = 0 };
static long port_vk_code_delay(void) { return PORT_VK_CODE_REST; }
static void port_vk_code_begin_write(void) {}
static void port_vk_code_end_write(void) {}
static void port_vk_code_cancel_request(void) {}
#endif

/* Saves the pipeline cache in batches on a separate thread. After the first
   new pipeline, it waits so that the same save can include more pipelines.
   On Android a pause request ends that wait early.
   When port_vk_code_ends is 1, the writer tries to save pending changes
   before it exits. When it is 2, the writer exits without another save. */
static void *port_vk_code_main(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&port_vk_code_lock);
	for (;;)
	{
		struct timespec until;
		while (!port_vk_code_ends && port_vk_code_made == port_vk_code_taken)
			pthread_cond_wait(&port_vk_code_signal, &port_vk_code_lock);
		clock_gettime(CLOCK_MONOTONIC, &until);
		port_vk_add_milliseconds(&until, port_vk_code_delay());
		while (!port_vk_code_ends && !port_vk_code_requested &&
			pthread_cond_clockwait(&port_vk_code_signal, &port_vk_code_lock, CLOCK_MONOTONIC, &until) == 0)
		{
		}
		if (port_vk_code_ends == 2 || port_vk_code_made == port_vk_code_taken)
			break;
		port_vk_code_taken = port_vk_code_made;
		port_vk_code_begin_write();
		pthread_mutex_unlock(&port_vk_code_lock);
		port_vk_code_write();
		pthread_mutex_lock(&port_vk_code_lock);
		port_vk_code_end_write();
	}
	port_vk_code_cancel_request();
	pthread_mutex_unlock(&port_vk_code_lock);
	__atomic_store_n(&port_vk_code_alive, 0, __ATOMIC_RELEASE);
	return NULL;
}

/* Counts a new pipeline and starts or wakes the cache writer as needed.
   Any thread can call this after it makes a pipeline with the cache.
   For the first PORT_VK_CODE_TRIES pipelines, it checks the cache for data
   beyond the header until it finds some. It tries to start the writer only once. */
static void port_vk_code_more(void)
{
	size_t size = 0;
	if (!port_vk_code)
		return;
	pthread_mutex_lock(&port_vk_code_lock);
	if (!port_vk_code_ends)
	{
		port_vk_code_made++;
		if (!port_vk_code_runs && port_vk_code_made <= PORT_VK_CODE_TRIES &&
			vkGetPipelineCacheData(port_vk_device, port_vk_code, &size, NULL) == VK_SUCCESS &&
			size > PORT_CODE_DRIVER_HEAD)
		{
			port_vk_code_alive = 1;
			port_vk_code_runs = pthread_create(&port_vk_code_thread, NULL, port_vk_code_main, NULL) == 0 ? 1 : 2;
		}
		if (port_vk_code_runs == 1 && port_vk_code_made == port_vk_code_taken + 1)
			pthread_cond_broadcast(&port_vk_code_signal);
	}
	pthread_mutex_unlock(&port_vk_code_lock);
}

/* Allow up to two seconds for the cache writer or the device probe (lost_card.h) to leave the driver. */
enum { PORT_VK_STOP_POLLS = 400 };
static struct timespec const port_vk_stop_interval = { 0, 5000000 };

/* Stops the pipeline cache writer when the device closes. It releases the cache unless the device is hung.
   The writer tries to save pending changes unless the device is marked lost or hung.
   If the device is already marked hung, the backend detaches a writer still running after
   two seconds, like the threads that make shapes (port_vk_shapes_stop). Otherwise it waits
   for the writer to exit. */
static void port_vk_code_close(void)
{
	pthread_mutex_lock(&port_vk_code_lock);
	port_vk_code_ends = port_vk_lost || port_vk_gone || port_vk_hung ? 2 : 1;
	pthread_cond_broadcast(&port_vk_code_signal);
	pthread_mutex_unlock(&port_vk_code_lock);
	if (port_vk_code_runs == 1)
	{
		int i;
		for (i = 0; port_vk_hung && __atomic_load_n(&port_vk_code_alive, __ATOMIC_ACQUIRE) && i < PORT_VK_STOP_POLLS; i++)
			nanosleep(&port_vk_stop_interval, NULL);
		if (port_vk_hung && __atomic_load_n(&port_vk_code_alive, __ATOMIC_ACQUIRE))
		{
			port_vk_hung = 2;
			pthread_detach(port_vk_code_thread);
		}
		else
			pthread_join(port_vk_code_thread, NULL);
	}
	port_vk_code_runs = 0;
	if (port_vk_code)
		vkDestroyPipelineCache(port_vk_device, port_vk_code, NULL);
	port_vk_code = VK_NULL_HANDLE;
}

#ifdef __APPLE__
/* With the MoltenVK cache enabled, workers first build each pipeline
   without it. They can compile in parallel and populate Metal's cache.
   The second build records the source for the file and can reuse Metal's
   compiled code while holding the MoltenVK lock.
   HALO2_PORT_MAC_WARM=0 skips the first build. */
static __thread int port_vk_code_none;
static int port_vk_mac_warm(void)
{
	static int wanted = -1;
	if (wanted < 0)
	{
		char const *v = getenv("HALO2_PORT_MAC_WARM");
		wanted = !(v && v[0] == '0' && !v[1]);
	}
	return wanted;
}
#else
enum { port_vk_code_none = 0 };
#endif
