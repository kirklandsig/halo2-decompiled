/* port/graphics/vulkan/driver_code.h: the driver's finished code, kept for the
   next start.

   Every pipeline is asked for with the interface's cache object, which several
   threads may use at once. The driver looks there first and puts what it had to
   compile there. The object's bytes go to a file, and the next run's object
   begins with them (graphics_code.c has the file, and which bytes a driver is
   given at all). So a second start waits for no compiler.

   The bytes are asked for and written on a thread of their own, some seconds
   after a pipeline was made and once more when the device goes, as the driver may
   take a while over them and they are megabytes. The first pipeline after which
   the object holds more than its head begins that thread. The driver that draws
   on the processor keeps its code in a folder of its own and gives the object
   nothing (port_code_folder): there no thread is begun and no file written. */
#ifndef PORT_VK_CODE_REST                /* (a test's build has shorter ones) */
#define PORT_VK_CODE_REST 20000          /* milliseconds from a pipeline to the writing of its code */
#endif
#define PORT_VK_CODE_TRIES 16            /* the pipelines after which an object without a word is looked at again */
static VkPipelineCache port_vk_code;
static struct port_code_card port_vk_code_card;
static pthread_mutex_t port_vk_code_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_vk_code_signal = PTHREAD_COND_INITIALIZER;
static pthread_t port_vk_code_thread;
static int port_vk_code_runs;            /* the thread: 0 none, 1 begun, 2 none to be had */
static int port_vk_code_ends;            /* it is to end: 1 with what is not written yet, 2 without */
static int port_vk_code_alive;           /* the thread has not ended yet */
static int port_vk_gone;                 /* the open device was lost, also where it is not opened again (port_vk_broke) */
static unsigned long port_vk_code_made, port_vk_code_kept;   /* pipelines made, and of them those whose code is written */
static size_t port_vk_code_size;         /* the object's bytes when they were last asked for (the thread's) */
/* for the notes: the bytes this run began with, those written last, how often */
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
	/* No cache object on a Mac, and so no driver-code.bin, unless HALO2_PORT_DRIVER_CODE=1. MoltenVK's holds Metal
	   source alone, no compiled code (Metal keeps that in a cache of its own, with or without the object). It costs
	   much: one lock of the object is held over a shader's translation and compile, so the threads that make shapes
	   ahead, and a draw behind them, take turns; and every source read from the file is compiled again, one after
	   another, as the object is made. Without it each shape is made once, beside the others */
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
		/* (the driver has no use for them, or no memory: from nothing) */
		info.initialDataSize = size = 0;
		info.pInitialData = NULL;
		if (vkCreatePipelineCache(port_vk_device, &info, NULL, &port_vk_code) != VK_SUCCESS)
			port_vk_code = VK_NULL_HANDLE;
	}
	free(bytes);
	port_vk_code_counts[0] = (unsigned long)size;
	port_vk_code_made = port_vk_code_kept = 0;
	port_vk_code_size = size;
	port_vk_code_runs = port_vk_code_ends = 0;
}

/* The object's bytes to the file. An object only grows, and it still holds what
   earlier versions of the port and other settings asked for. So once it is past
   the file's most the file goes, and the next start begins from nothing. Where
   an object that began from nothing is past it, as much is kept as there is room
   for, which the interface promises is of use to the driver too */
static void port_vk_code_write(void)
{
	size_t size = 0;
	void *bytes;
	VkResult got;
	if (vkGetPipelineCacheData(port_vk_device, port_vk_code, &size, NULL) != VK_SUCCESS || !size)
		return;
	/* (as many as last time: every pipeline since was found there) */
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
	got = vkGetPipelineCacheData(port_vk_device, port_vk_code, &size, bytes);
	if ((got == VK_SUCCESS || got == VK_INCOMPLETE) && port_code_write(&port_vk_code_card, bytes, size))
	{
		pthread_mutex_lock(&port_vk_code_lock);
		port_vk_code_counts[1] = (unsigned long)size;
		port_vk_code_counts[2]++;
		pthread_mutex_unlock(&port_vk_code_lock);
	}
	free(bytes);
}

#ifdef PORT_ANDROID_APP
/* A paused app can disappear without a normal device close. Ask the
   writer for everything made so far before acknowledging the pause. */
static int port_vk_code_requested, port_vk_code_writing;

void port_android_keep_programs(void)
{
	pthread_mutex_lock(&port_vk_code_lock);
	if (port_vk_code_runs == 1 && !port_vk_code_ends)
	{
		port_vk_code_requested = port_vk_code_made != port_vk_code_kept;
		pthread_cond_broadcast(&port_vk_code_signal);
		while (port_vk_code_requested || port_vk_code_writing)
			pthread_cond_wait(&port_vk_code_signal, &port_vk_code_lock);
	}
	pthread_mutex_unlock(&port_vk_code_lock);
}

#endif

/* the thread that writes: it waits for a pipeline, then a rest for those that
   come right behind it, writes what the object holds, and begins again. At the
   device's end it writes at once what is not written yet, or nothing, and ends */
static void *port_vk_code_main(void *unused)
{
	(void)unused;
	pthread_mutex_lock(&port_vk_code_lock);
	for (;;)
	{
		struct timespec until;
		while (!port_vk_code_ends && port_vk_code_made == port_vk_code_kept)
			pthread_cond_wait(&port_vk_code_signal, &port_vk_code_lock);
		clock_gettime(CLOCK_MONOTONIC, &until);
#ifdef PORT_ANDROID_APP
		/* The first frame itself can hold up a pause request. */
		if (!port_vk_code_counts[2] || port_android_preparing())
			until.tv_sec++;
		else
#endif
		until.tv_sec += PORT_VK_CODE_REST / 1000;
		until.tv_nsec += PORT_VK_CODE_REST % 1000 * 1000000;
		if (until.tv_nsec >= 1000000000)
		{
			until.tv_nsec -= 1000000000;
			until.tv_sec++;
		}
		while (!port_vk_code_ends &&
#ifdef PORT_ANDROID_APP
			!port_vk_code_requested &&
#endif
			pthread_cond_clockwait(&port_vk_code_signal, &port_vk_code_lock, CLOCK_MONOTONIC, &until) == 0)
		{
		}
		if (port_vk_code_ends == 2 || port_vk_code_made == port_vk_code_kept)
			break;
		port_vk_code_kept = port_vk_code_made;
#ifdef PORT_ANDROID_APP
		port_vk_code_requested = 0;
		port_vk_code_writing = 1;
#endif
		pthread_mutex_unlock(&port_vk_code_lock);
		port_vk_code_write();
		pthread_mutex_lock(&port_vk_code_lock);
#ifdef PORT_ANDROID_APP
		port_vk_code_writing = 0;
		pthread_cond_broadcast(&port_vk_code_signal);
#endif
	}
#ifdef PORT_ANDROID_APP
	/* (a pause may wait for words that a lost device will not give) */
	port_vk_code_requested = 0;
	pthread_cond_broadcast(&port_vk_code_signal);
#endif
	pthread_mutex_unlock(&port_vk_code_lock);
	__atomic_store_n(&port_vk_code_alive, 0, __ATOMIC_RELEASE);
	return NULL;
}

/* a pipeline was made with the object (any thread) */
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
		if (port_vk_code_runs == 1 && port_vk_code_made == port_vk_code_kept + 1)
			pthread_cond_broadcast(&port_vk_code_signal);
	}
	pthread_mutex_unlock(&port_vk_code_lock);
}

/* The device goes. What is not written yet is written, but a device that was lost
   or hangs is not asked for it. One that hangs may keep the thread, which is left
   where it is after two seconds, as those that make shapes are
   (port_vk_shapes_stop) */
static void port_vk_code_close(void)
{
	pthread_mutex_lock(&port_vk_code_lock);
	port_vk_code_ends = port_vk_lost || port_vk_gone || port_vk_hung ? 2 : 1;
	pthread_cond_broadcast(&port_vk_code_signal);
	pthread_mutex_unlock(&port_vk_code_lock);
	if (port_vk_code_runs == 1)
	{
		struct timespec const rest = { 0, 5000000 };
		int i;
		for (i = 0; port_vk_hung && __atomic_load_n(&port_vk_code_alive, __ATOMIC_ACQUIRE) && i < 400; i++)
			nanosleep(&rest, NULL);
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
/* MoltenVK holds one lock of the cache object over a shader's whole compile, so the threads that make shapes ahead
   took turns, and a draw waited behind all of them. Such a thread first makes its pipeline with no object, which
   runs beside the others and leaves the compiled code in Metal's own cache; the second making, with the object (for
   the file), then finds it there and holds the lock for a moment only. HALO2_PORT_MAC_WARM=0: without */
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
#endif
