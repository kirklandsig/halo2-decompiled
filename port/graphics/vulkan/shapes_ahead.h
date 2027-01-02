/* port/graphics/vulkan/shapes_ahead.h: Worker threads build pipelines before their first draw.
   Start at port_vk_shapes_begin, which lists shapes from earlier runs. level_shapes.h adds a level's shapes.
   port_vk_shapes_main takes work from the list in turn order. A draw in pipelines.h calls port_vk_shapes_take
   to claim a pipeline. At a level change, port_vk_shapes_level_off sets unused pipelines aside for reuse.
   Part of graphics_vulkan.c. */

/* ---- the list ----

   Entries from earlier runs occupy the first slots. When the pixel stage starts,
   graphics_shapes.c reads the last run's shapes first, in the order draws used them.
   At the first clear with a depth buffer, port_vk_own_begin can add the game's
   passes that need no material (graphics_own.c). These have room of their own even on
   the first run. A pass already in the file keeps its slot. Level materials and
   requests from draws share the remaining slots.

   Workers choose the waiting entry with the lowest turn (port_vk_shapes_next).
   The game's own passes take priority over the remaining file entries. Level
   shapes take priority over both. Workers start them during loading and continue
   while the game runs. A draw can give an existing entry turn zero or request
   a new shape at turn zero. If the list is full, port_vk_shapes_ask can reuse
   a vacant slot in the level's part of the list.

   A draw takes a ready pipeline from the list (port_vk_shapes_take). If its pipeline is missing,
   it can draw with an open shape (port_vk_open_shape) and ask a worker to build its own pipeline.
   It waits up to two seconds for a worker making the open pipeline. Without an open shape,
   the draw can wait that long for its own pipeline too. If it still needs to build one,
   it cancels a request that has not started and leaves work in progress to the worker.
   The tables of shapes and of pipelines are the drawing thread's alone: the other threads only fill the list, under
   a lock of its own and never the backend's. HALO2_PORT_SHAPES_WAIT=1 (tests and timing) waits for the file's shapes
   at the start and the game's own at the clear. */
#define PORT_VK_SHAPES_ROOM 512          /* the most of the file's (each pipeline keeps driver memory) */
#ifndef PORT_VK_LEVEL_ROOM               /* (a test has fewer places) */
#define PORT_VK_LEVEL_ROOM 1536          /* Room for a level's new entries. This also caps HALO2_PORT_LEVEL_SHAPES_MOST.
                                            Some previously drawn shapes do not count toward that limit.
                                            The game's levels have 800 to 1,220. */
#define PORT_VK_ASKED_ROOM 512           /* extra room for shapes draws ask for and pipelines kept from earlier levels */
#endif
#define PORT_VK_OWN_ROOM 256             /* and of the game's own passes */
#define PORT_VK_SHAPES_THREADS 8         /* the most threads that make them */
#define PORT_VK_SHAPES_LATER 0x40000000u /* a turn after every one of a level's */
#define PORT_VK_LEVEL_LATER 0x10000000u  /* and one after those of a level that are sure to be drawn */
#define PORT_VK_LEVEL_SETTLED 0x20000000u /* and one the wait does not wait for (HALO2_PORT_SHAPES_OPEN_FIRST) */

struct port_vk_shape_record
{
	struct port_shader_key shape;
	struct port_vulkan_pipeline_key pipeline;   /* its shader's entry 0 */
};

/* A shape waits for a worker, is being made by one, or has a pipeline ready for a draw.
   From GONE on there is no pipeline and none is coming. A shape is GONE when a draw
   takes it, its pipeline is given back or the worker skips it to save address space.
   A level change removes the level's own entries and clears the level flag on shared entries.
   It is REFUSED if it does not fit the device or settings, or if the
   worker fails to make its pipeline. */
enum { PORT_VK_SHAPE_WAITS, PORT_VK_SHAPE_IN_HAND, PORT_VK_SHAPE_MADE, PORT_VK_SHAPE_GONE, PORT_VK_SHAPE_REFUSED };

static pthread_mutex_t port_vk_shapes_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_vk_shapes_signal = PTHREAD_COND_INITIALIZER;     /* to the workers: a shape to make, or the end */
static pthread_cond_t port_vk_shapes_put_down = PTHREAD_COND_INITIALIZER;   /* to the drawing thread: a worker is done with one */
static pthread_t port_vk_shapes_threads[PORT_VK_SHAPES_THREADS];
static int port_vk_shapes_started;       /* threads begun and not joined yet */
static int port_vk_shapes_end;           /* they are to end, each after the shape in its hand */
static int port_vk_shapes_count;         /* entries on the list */
static int port_vk_shapes_filed;         /* of them the file's, the first */
static int port_vk_shapes_first;         /* how many shapes from the file start in the waiting state */
static int port_vk_own_turn;             /* how many of the game's own passes have a turn before the file's */
static int port_vk_shapes_listed;        /* the file's and the game's own passes' together: the level's begin at this place */
static int port_vk_own_done;             /* port_vk_own_begin has run for this device */
static int port_vk_own_rank = -1;        /* it took the game's own passes of at most this rank (port_vk_own_rank_read; -1 none) */
static struct port_vk_shape_record port_vk_own_records[PORT_VK_OWN_ROOM];
/* of the game's own passes: put on the list, made by a thread, taken by a draw */
static unsigned long port_vk_own_counts[3];
static int port_vk_shapes_hurry;         /* all workers may take shapes, even beside the game */
static struct
{
	uint32_t record_hash;
	unsigned turn;                       /* the lowest is made first */
	int state;
	int level;                           /* one of the level's (a file's that the level's materials have too, as well) */
	VkPipeline pipeline;
	uint64_t second, shown;              /* second and present count from which port_vk_pipelines_give_back measures age */
	int asked;                           /* a draw requested it. Its age starts when port_vk_pipelines_held first counts it as ready. */
	uint32_t open_shape_hash;            /* file entries only (port_vk_level_known) */
	struct port_vk_shape_record const *record;
} port_vk_shapes[PORT_VK_SHAPES_ROOM + PORT_VK_OWN_ROOM + PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM];
static struct port_vk_shape_record *port_vk_level_records;
static void port_vk_pipeline_room_read(void);
static int port_vk_pipeline_room = -1;   /* not read yet */
/* [0] shapes read from the file, [1] of them made by a thread, [2] of those taken by a draw,
   [3] waits of a draw for a shape of any kind in a thread's hand, [4] attempts to make a
   pipeline at a draw */
static unsigned long port_vk_shapes_counts[5];
/* the level's (port_vulkan_level_counts) */
static struct port_vulkan_level_counts port_vk_level_now;

/* whether this run's shapes are made as the record's was: a run with
   another host device or other switches has keys of its own */
static int port_vk_shapes_fits(struct port_shader_key const *shape)
{
	int stage;
	/* With port_vk_open_only draws use open shapes alone. A fixed shape that an earlier run
	   left in the file is of no use then */
	for (stage = 0; port_vk_open_only && stage < PORT_TEXTURE_STAGES; stage++)
		if ((shape->fixed[stage] & PORT_FIXED_SET) && !(shape->fixed[stage] & PORT_FIXED_LEVELS_OPEN))
			return 0;
	/* (the lighter way's shaders never read from the first lane, and its keys say 0) */
	return shape->light == (port_vk_light ? PORT_LIGHT_VERSION : 0) &&
		(shape->light || shape->first_lane == (DWORD)port_vk_first_lane) &&
		(!shape->blend || port_vk_blend_reads) &&
		(!shape->depth_read || port_vk_depth_reads);
}

/* How many workers can take shapes when port_vk_shapes_hurry is clear.
   At 50 ms a pipeline, one thread would need 35 seconds for 700 shapes.
   A draw before its turn may have to make its own pipeline. With a card
   the limit is half the processors rounded down, minus one, with a minimum
   of one and a maximum of eight. Where the processor draws it is one. */
static int port_vk_shapes_stay = 1;
static void port_vk_shapes_stay_set(void)
{
	int const threads = (int)port_raster_processors() / 2 - 1;
	port_vk_shapes_stay = port_vk_processor || threads < 1 ? 1 : threads < PORT_VK_SHAPES_THREADS ? threads :
		PORT_VK_SHAPES_THREADS;
}

/* Returns the index of the waiting shape with the lowest turn for this worker.
   Returns -1 if none waits or the worker exceeds the limit while port_vk_shapes_hurry is clear.
   The caller holds the list's lock. */
static int port_vk_shapes_next(int thread)
{
	int i, next = -1;
	if (thread >= port_vk_shapes_stay && !port_vk_shapes_hurry)
		return -1;
	for (i = 0; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS && (next < 0 || port_vk_shapes[i].turn < port_vk_shapes[next].turn))
			next = i;
	return next;
}

/* Returns 1 if the game draws on a graphics card and the estimated free address
   space falls below the requested limit. In a 32-bit build the driver shares the
   program's address space. How much it keeps per pipeline varies from about a tenth
   of a megabyte on some drivers to 2.5 MB on the software driver. If addresses run
   out, a driver may write to an unmapped address and crash the game.
   Workers check periodically before making pipelines that no draw has requested.
   Below the limit they leave those pipelines to the first draw.
   HALO2_PORT_VULKAN_ADDRESSES sets the limit in megabytes. The default is 512.
   Zero disables the check. */
#define PORT_VK_ADDRESSES 512
static unsigned long port_vk_addresses_left_out;         /* shapes not made ahead for it */
static int port_vk_addresses_few(void)
{
	static int wanted = -1;
	if (wanted < 0)
	{
		char const *v = getenv("HALO2_PORT_VULKAN_ADDRESSES");
		wanted = v && *v >= '0' && *v <= '9' ? atoi(v) : PORT_VK_ADDRESSES;
	}
	return !port_vk_processor && wanted > 0 && !port_addresses_left((unsigned)wanted);
}

/* Build one pipeline with a temporary module. Workers keep this time out of the drawing thread's totals. */
static VkPipeline port_vk_make_shape_pipeline(struct port_vk_shape_record const *record,
	VkShaderModuleCreateInfo const *info)
{
	VkShaderModule module;
	VkPipeline pipeline = VK_NULL_HANDLE;
	if (port_vk_unresponsive() || vkCreateShaderModule(port_vk_device, info, NULL, &module) != VK_SUCCESS)
		return VK_NULL_HANDLE;
	if (!port_vk_make_key_pipeline(module, &record->shape, &record->pipeline, &pipeline))
		pipeline = VK_NULL_HANDLE;
	__atomic_load_n(&vkDestroyShaderModule, __ATOMIC_ACQUIRE)(port_vk_device, module, NULL);
	return pipeline;
}

/* Make the worker's pipeline for this shape, or return VK_NULL_HANDLE if compilation fails. */
static VkPipeline port_vk_shapes_make(struct port_vk_shape_record const *record)
{
	VkPipeline pipeline;
	VkShaderModuleCreateInfo info;
	size_t count = 0;
	uint32_t *words = port_shader_fragment(&record->shape, &count);
	if (!words)
		return VK_NULL_HANDLE;
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = count * sizeof(uint32_t);
	info.pCode = words;
	port_vk_warm_pipeline(record, &info);
	pipeline = port_vk_make_shape_pipeline(record, &info);
	free(words);
	return pipeline;
}

/* Sets the state of a shape, for a worker that holds the list's lock. A worker has to store it this way, since the drawing
   thread reads it without that lock (port_vk_shapes_state). The drawing thread's own changes are plain stores under the lock. */
static void port_vk_shapes_tell(int index, int state)
{
	__atomic_store_n(&port_vk_shapes[index].state, state, __ATOMIC_RELEASE);
}

static int port_vk_shapes_alive;         /* threads begun that have not ended */
/* A worker thread. It makes the pipelines on the list one after another, the lowest turn first,
   and sleeps while there is none for it. It ends when port_vk_shapes_end is set. Workers
   beyond port_vk_shapes_stay also end when port_vk_shapes_hurry clears. NUMBER is the
   worker's place among the threads. */
static void *port_vk_shapes_main(void *number)
{
	static unsigned looks;
	static int few;
	int thread = (int)(intptr_t)number;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (;;)
	{
		struct port_vk_shape_record record;
		VkPipeline pipeline;
		int i = -1;
		/* Workers beyond port_vk_shapes_stay exit when port_vk_shapes_hurry
		   clears. Their stacks take scarce address space in a 32-bit program. */
		while (!port_vk_shapes_end && (i = port_vk_shapes_next(thread)) < 0 &&
			!(thread >= port_vk_shapes_stay && !port_vk_shapes_hurry))
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		if (port_vk_shapes_end || i < 0)
			break;
		record = *port_vk_shapes[i].record;
		if (!port_vk_shapes_fits(&record.shape) || (record.pipeline.pass && !port_vk_depth_format))
		{
			port_vk_shapes_tell(i, PORT_VK_SHAPE_REFUSED);
			pthread_cond_broadcast(&port_vk_shapes_put_down);
			continue;
		}
		if (!port_vk_shapes[i].asked)
		{
			if (looks++ % 16 == 0)
				few = port_vk_addresses_few();
			if (few)
			{
				if (!port_vk_addresses_left_out++)
					port_graphics_note("graphics: this program is short of addresses: shaders that nothing has drawn with yet are "
						"left to their first draw");
				port_vk_shapes_tell(i, PORT_VK_SHAPE_GONE);
				pthread_cond_broadcast(&port_vk_shapes_put_down);
				continue;
			}
		}
		/* (an entry in a thread's hand stays where it is) */
		port_vk_shapes_tell(i, PORT_VK_SHAPE_IN_HAND);
		pthread_mutex_unlock(&port_vk_shapes_lock);
		pipeline = port_vk_shapes_make(&record);
		pthread_mutex_lock(&port_vk_shapes_lock);
		if (port_vk_shapes_detached)
			break;
		port_vk_shapes[i].pipeline = pipeline;
		port_vk_shapes_tell(i, pipeline ? PORT_VK_SHAPE_MADE : PORT_VK_SHAPE_REFUSED);
		/* A failed pipeline is marked refused even when the device is lost.
		   On failure, stop taking shapes if pipeline creation reported a loss.
		   The drawing thread can report the loss through port_vk_broke. */
		if (!pipeline && __atomic_load_n(&port_vk_make_lost, __ATOMIC_RELAXED))
		{
			port_vk_shapes_end = 1;
			pthread_cond_broadcast(&port_vk_shapes_signal);
		}
		if (pipeline && i < port_vk_shapes_filed)
			port_vk_shapes_counts[1]++;
		else if (pipeline && i < port_vk_shapes_listed)
			port_vk_own_counts[1]++;
		if (pipeline && port_vk_shapes[i].level)
			port_vk_level_now.made++;
		pthread_cond_broadcast(&port_vk_shapes_put_down);
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	__atomic_sub_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELEASE);
	return NULL;
}

/* Starts workers up to the requested total, counting only successful starts. */
static void port_vk_start_workers(int wanted)
{
	while (port_vk_shapes_started < wanted && port_vk_shapes_started < PORT_VK_SHAPES_THREADS)
	{
		__atomic_add_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELAXED);
		if (pthread_create(&port_vk_shapes_threads[port_vk_shapes_started], NULL, port_vk_shapes_main,
			(void *)(intptr_t)port_vk_shapes_started) != 0)
		{
			__atomic_sub_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELAXED);
			break;
		}
		port_vk_shapes_started++;
	}
}

/* Starts threads for the list until there are WANTED of them, PORT_VK_SHAPES_THREADS at most.
   Returns how many have started, 0 when the system gives none. A request for more than
   one (port_vk_level_hurry) sets port_vk_shapes_hurry so all can work. */
static int port_vk_shapes_start(int wanted)
{
	/* (those of the last level have ended, or end after the one in hand) */
	while (wanted > 1 && port_vk_shapes_started > port_vk_shapes_stay)
		pthread_join(port_vk_shapes_threads[--port_vk_shapes_started], NULL);
	if (wanted > 1)
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		port_vk_shapes_hurry = 1;
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
	port_vk_start_workers(wanted);
	return port_vk_shapes_started;
}

#ifdef __APPLE__
/* On a Mac the threads that stay beside the game all begin with the first, not only when a level comes: they make
   shapes side by side (no cache object by default, vulkan/driver_code.h), and what is listed before the first level is made
   sooner. (Not port_vk_shapes_start with their number: that is the level's hurry) */
static void port_vk_shapes_start_stay(void)
{
	if (port_vk_shapes_started)
		port_vk_start_workers(port_vk_shapes_stay);
}
#endif

/* how many of the list the threads are still to make (its lock held): of those of
   the level that the game waits for (port_vk_level_settled_later puts the others off),
   or of all. None once the threads end, as they do at a lost card: whoever waits for
   the list goes on then */
static int port_vk_shapes_to_come(int level)
{
	int i, coming = 0;
	for (i = 0; !port_vk_shapes_end && i < port_vk_shapes_count; i++)
		coming += (!level || (port_vk_shapes[i].level && port_vk_shapes[i].turn < PORT_VK_LEVEL_SETTLED)) &&
			(port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS || port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND);
	return coming;
}

/* the room for pipelines (pipelines.h) */
static int port_vk_pipelines_most(void);

/* which of the game's own passes are made ahead: HALO2_PORT_OWN_SHAPES, 0
   none of them, 1 those of nearly every run, 2 all; unset: all on a graphics
   card, and where the host device is the processor those of nearly every run.
   Their rank at most, -1 for none. HALO2_PORT_SHAPES=0 disables them all. */
static int port_vk_own_rank_read(void)
{
	char const *some = getenv("HALO2_PORT_OWN_SHAPES");
	if (!port_shapes_wanted())
		return -1;
	if (some && *some >= '0' && *some <= '2')
		return *some - '1';
	return port_vk_processor ? 0 : 1;
}

/* an entry of the list filled again */
static void port_vk_shapes_set(int i, struct port_vk_shape_record const *record, uint32_t hash, unsigned turn, int state,
	VkPipeline pipeline)
{
	memset(&port_vk_shapes[i], 0, sizeof(port_vk_shapes[i]));
	port_vk_shapes[i].record = record;
	port_vk_shapes[i].record_hash = hash;
	port_vk_shapes[i].turn = turn;
	port_vk_shapes[i].state = state;
	port_vk_shapes[i].pipeline = pipeline;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
}

/* Put the file's shapes on the list once per device when the backend is ready to draw.
   If the list has entries, try to start one worker, or up to port_vk_shapes_stay
   on macOS. The backend's lock is held. */
static void port_vk_shapes_begin(void)
{
	char const *wait = getenv("HALO2_PORT_SHAPES_WAIT");
	int i, most;
	port_vk_pipeline_room_read();
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	port_vk_second = port_vk_nanoseconds() / 1000000000u;
	port_vk_shapes_listed = port_shapes_open(sizeof(struct port_vk_shape_record), PORT_VK_SHAPES_ROOM);
	/* no more are made at the start than there is room for beside the game's
	   own passes. The rest stay on the list as gone: a level that may draw
	   with them has them made with its own (port_vk_level_known) */
	most = port_vk_pipelines_most() - port_own_count(port_vk_own_rank_read());
	port_vk_shapes_first = most < 0 ? 0 : most < port_vk_shapes_listed ? most : port_vk_shapes_listed;
	port_vk_shapes_counts[0] = (unsigned long)port_vk_shapes_listed;
	for (i = 0; i < port_vk_shapes_listed; i++)
	{
		struct port_vk_shape_record const *record = port_shapes_at(i);
		port_vk_shapes_set(i, record, port_vk_key_hash(record, sizeof(*record)), PORT_VK_SHAPES_LATER + (unsigned)i,
			i < port_vk_shapes_first ? PORT_VK_SHAPE_WAITS : PORT_VK_SHAPE_GONE, VK_NULL_HANDLE);
	}
	port_vk_shapes_count = port_vk_shapes_filed = port_vk_shapes_listed;
	port_vk_own_done = 0;
	port_vk_own_rank = -1;
	port_vk_own_turn = 0;
	port_vk_shapes_end = 0;
	port_vk_shapes_hurry = 0;
	port_vk_shapes_stay_set();
	port_vk_make_lost = 0;
#ifdef __APPLE__
	if (port_vk_shapes_count && port_vk_shapes_start(1))
		port_vk_shapes_start_stay();
#endif
	if (port_vk_shapes_count && port_vk_shapes_start(1) && wait && *wait == '1')
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		while (port_vk_shapes_to_come(0))
			pthread_cond_wait(&port_vk_shapes_put_down, &port_vk_shapes_lock);
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
}

/* Returns 1 if this place of the list holds the requested shape, a struct port_vk_shape_record (port_vk_find). */
PORT_VK_INLINE int port_vk_shapes_matches(int index, void const *record, uint32_t hash)
{
	return port_vk_shapes[index].record_hash == hash &&
		!memcmp(port_vk_shapes[index].record, record, sizeof(*port_vk_shapes[index].record));
}

/* a shape's place on the list, -1 with none (the drawing thread alone puts
   entries on the list and takes them off) */
static int port_vk_shapes_find(struct port_vk_shape_record const *record)
{
	static unsigned short hints[PORT_VK_HINTS];
	return port_vk_find(port_vk_shapes_matches, record, port_vk_key_hash(record, sizeof(*record)), hints, port_vk_shapes_count);
}

/* Returns the state of the shape at this place to the drawing thread, or GONE for no place (-1). It does not take the
   list's lock: every draw asks whose own pipeline is still to come, and a worker that lost its processor while it
   held the lock would hold up the picture. */
static int port_vk_shapes_state(int index)
{
	return index < 0 ? PORT_VK_SHAPE_GONE : __atomic_load_n(&port_vk_shapes[index].state, __ATOMIC_ACQUIRE);
}

/* Puts a gone or refused shape back in the waiting state. Reuse its slot so each shape has only one entry.
   With duplicates, port_vk_shapes_find can return either the hinted entry or the first match in list order.
   The caller holds the list's lock. */
static void port_vk_shapes_once_more(int i)
{
	port_vk_shapes[i].state = PORT_VK_SHAPE_WAITS;
	port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	port_vk_shapes[i].asked = 0;
}

/* Requests a pipeline without making the draw wait. Returns 1 if the list holds the request
   and 0 if the request cannot be made. Pass the shape's index or -1 if it is absent.
   A waiting shape gets first priority. A worker already building it continues. */
static int port_vk_shapes_ask(struct port_vk_shape_record const *record, int index)
{
	if (!port_vk_shapes_started || !port_vk_level_records)
		return 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes_end)
	{
		pthread_mutex_unlock(&port_vk_shapes_lock);
		return 0;
	}
	if (index >= 0)
	{
		if (port_vk_shapes[index].state >= PORT_VK_SHAPE_GONE)
		{
			port_vk_shapes_once_more(index);
			port_vk_shapes[index].level = 0;
		}
		port_vk_shapes[index].turn = 0;
	}
	else
	{
		/* a new place; with none left, that of a shape which is gone (a draw
		   took it, mostly: what is gone is as if it was never on the list) */
		index = port_vk_shapes_count;
		if (index - port_vk_shapes_listed >= PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM)
			for (index = port_vk_shapes_listed;
				index < port_vk_shapes_count && port_vk_shapes[index].state != PORT_VK_SHAPE_GONE;
				index++)
			{
			}
		if (index - port_vk_shapes_listed >= PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM)
		{
			pthread_mutex_unlock(&port_vk_shapes_lock);
			return 0;
		}
		port_vk_level_records[index - port_vk_shapes_listed] = *record;
		port_vk_shapes_set(index, &port_vk_level_records[index - port_vk_shapes_listed],
			port_vk_key_hash(record, sizeof(*record)), 0, PORT_VK_SHAPE_WAITS, VK_NULL_HANDLE);
		port_vk_shapes_count += index == port_vk_shapes_count;
	}
	port_vk_shapes[index].asked = 1;
	/* (one shape needs one worker. If all of them woke, they would hold the lock when the game next asks) */
	pthread_cond_signal(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

/* Takes the pipeline that a thread made for this shape, at a draw's first use of it. Returns 1
   with it in *OUT, the caller's from here on, or 0 where there is none. It waits while a thread
   has the shape in hand. The entry is gone afterwards: one that no thread has begun is canceled,
   even on 0. If the worker takes more than two seconds, its entry stays in hand
   and the draw can make its own pipeline. */
static int port_vk_shapes_take(struct port_vk_shape_record const *record, VkPipeline *out)
{
	int i = port_vk_shapes_find(record), taken = 0;
	if (i < 0)
		return 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
	{
		struct timespec const until = port_monotonic_deadline(2000);
		port_vk_shapes_counts[3]++;
		while (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
			if (pthread_cond_clockwait(&port_vk_shapes_put_down, &port_vk_shapes_lock, CLOCK_MONOTONIC, &until))
				break;
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
		{
			pthread_mutex_unlock(&port_vk_shapes_lock);
			return 0;
		}
	}
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE)
	{
		*out = port_vk_shapes[i].pipeline;
		port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
		if (i < port_vk_shapes_filed)
			port_vk_shapes_counts[2]++;
		else if (i < port_vk_shapes_listed)
			port_vk_own_counts[2]++;
		taken = 1;
	}
	if (port_vk_shapes[i].level && port_vk_shapes[i].state < PORT_VK_SHAPE_GONE)
	{
		port_vk_level_now.met++;
		port_vk_level_now.taken += (unsigned long)taken;
	}
	port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;   /* the draw's from here on, made or not */
	port_vk_shapes[i].asked = 0;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return taken;
}

/* ---- from level to level ----

   A player can go back to the menus between games, so what was made ahead of a
   level and not drawn yet is often on the next level's list, or on that of the
   one after it. (In 25 minutes of short games, nine pipelines of ten would else
   be made for the second time or more.) So those are put aside while the new
   list is made. A shape on it takes the pipeline that is there
   (port_vk_aside_take). After reserving room for the entire new level,
   port_vk_aside_settle appends as many of the remaining pipelines as
   will fit, newest first. */
#define PORT_VK_ASIDE_ROOM 512
static struct port_vk_aside
{
	struct port_vk_shape_record record;
	uint32_t hash;
	unsigned turn;
	VkPipeline pipeline;                 /* 0: taken */
	uint64_t second, shown;
} *port_vk_aside;
static int port_vk_aside_count;
static unsigned long port_vk_aside_counts[2];    /* for the notes: taken by the next level, kept for a later one */

void port_vulkan_level_handed(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	memcpy(counts, port_vk_aside_counts, sizeof(port_vk_aside_counts));
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* the level's part of the list taken off it. What no draw took is put aside for
   the next level, or destroyed (aside 0, or no place for it): no command names
   it */
static void port_vk_shapes_level_off(int aside)
{
	int i;
	if (aside && !port_vk_aside)
		port_vk_aside = malloc(PORT_VK_ASIDE_ROOM * sizeof(*port_vk_aside));
	pthread_mutex_lock(&port_vk_shapes_lock);
	/* (all that wait are called off first: a thread that ends one takes the
	   next before the wait below has the lock again) */
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS)
			port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
	{
		while (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
			pthread_cond_wait(&port_vk_shapes_put_down, &port_vk_shapes_lock);
		if (!port_vk_shapes[i].pipeline)
			continue;
		if (aside && port_vk_aside && port_vk_aside_count < PORT_VK_ASIDE_ROOM)
		{
			struct port_vk_aside *kept = &port_vk_aside[port_vk_aside_count++];
			kept->record = *port_vk_shapes[i].record;
			kept->hash = port_vk_shapes[i].record_hash;
			kept->turn = port_vk_shapes[i].turn;
			kept->pipeline = port_vk_shapes[i].pipeline;
			kept->second = port_vk_shapes[i].second;
			kept->shown = port_vk_shapes[i].shown;
		}
		else
		{
			vkDestroyPipeline(port_vk_device, port_vk_shapes[i].pipeline, NULL);
			port_vk_level_now.unused++;
		}
		port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
	}
	for (i = 0; i < port_vk_shapes_listed; i++)
		port_vk_shapes[i].level = 0;
	port_vk_shapes_count = port_vk_shapes_listed;
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* a pipeline put aside for this shape, the caller's from here on; or none */
static VkPipeline port_vk_aside_take(struct port_vk_shape_record const *record, uint32_t hash)
{
	VkPipeline pipeline = VK_NULL_HANDLE;
	int i;
	for (i = 0; i < port_vk_aside_count && !pipeline; i++)
		if (port_vk_aside[i].pipeline && port_vk_aside[i].hash == hash &&
			!memcmp(&port_vk_aside[i].record, record, sizeof(*record)))
		{
			pipeline = port_vk_aside[i].pipeline;
			port_vk_aside[i].pipeline = VK_NULL_HANDLE;
			port_vk_aside_counts[0]++;
		}
	return pipeline;
}

/* Counts drawing table entries that own a pipeline or use an open one while waiting. */
static int port_vk_drawing_pipelines(void)
{
	int i, held = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		held += port_vk_pipeline_table[i].made || port_vk_pipeline_table[i].stands;
	return held;
}

/* Adds unused pipelines from earlier levels to the end of the new level's list.
   Keeps the newest first, breaking ties by the earliest turn. Destroys the rest
   when the pipeline budget or the space reserved for these entries runs out. */
static void port_vk_aside_settle(void)
{
	int i, held = port_vk_drawing_pipelines();
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
		held += port_vk_shapes[i].state < PORT_VK_SHAPE_GONE;
	for (;;)
	{
		struct port_vk_aside *newest = NULL;
		int const at = port_vk_shapes_count - port_vk_shapes_listed;
		for (i = 0; i < port_vk_aside_count; i++)
			if (port_vk_aside[i].pipeline && (!newest || port_vk_aside[i].second > newest->second ||
				(port_vk_aside[i].second == newest->second && port_vk_aside[i].turn < newest->turn)))
				newest = &port_vk_aside[i];
		if (!newest)
			break;
		if (held < port_vk_pipelines_most() && port_vk_level_records && at < PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM / 2)
		{
			i = port_vk_shapes_count;
			port_vk_level_records[at] = newest->record;
			port_vk_shapes_set(i, &port_vk_level_records[at], newest->hash,
				PORT_VK_SHAPES_LATER + newest->turn % PORT_VK_SHAPES_LATER, PORT_VK_SHAPE_MADE, newest->pipeline);
			port_vk_shapes[i].second = newest->second;
			port_vk_shapes[i].shown = newest->shown;
			port_vk_shapes_count++;
			port_vk_aside_counts[1]++;
			held++;
		}
		else
		{
			vkDestroyPipeline(port_vk_device, newest->pipeline, NULL);
			port_vk_level_now.unused++;
		}
		newest->pipeline = VK_NULL_HANDLE;
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	port_vk_aside_count = 0;
}

/* the backend is off, for good or until the card is open again: the threads
   end after the shape in each one's hand, and are not waited for here */
static void port_vk_shapes_no_more(void)
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_end = 1;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	pthread_cond_broadcast(&port_vk_shapes_put_down);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* Stops the workers and destroys pipelines that no draw took before the backend
   releases its shaders and passes. Each worker finishes its current shape first.
   If the device hangs and workers remain stuck after two seconds, detach the
   threads and skip the call to port_vk_shapes_level_off. */
static void port_vk_shapes_stop(void)
{
	int i;
	port_vk_shapes_no_more();
	/* the driver of a device that hangs may keep a thread too:
	   two seconds for them to end, then they are left where they are, and
	   the device is not opened again (port_vk_release) */
	if (port_vk_hung)
	{
		struct timespec const rest = { 0, 5000000 };
		for (i = 0; __atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) > 0 && i < 400; i++)
			nanosleep(&rest, NULL);
		/* Until detachment, level_off still needs each worker to return its slot. */
		pthread_mutex_lock(&port_vk_shapes_lock);
		if (__atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) > 0)
		{
			port_vk_shapes_detached = 1;
			__atomic_store_n(&port_vk_hung, 2, __ATOMIC_RELEASE);
		}
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
	for (i = 0; i < port_vk_shapes_started; i++)
		if (port_vk_hung == 2)
			pthread_detach(port_vk_shapes_threads[i]);
		else
			pthread_join(port_vk_shapes_threads[i], NULL);
	port_vk_shapes_started = 0;
	if (port_vk_hung != 2)
		port_vk_shapes_level_off(0);
	for (i = 0; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].pipeline)
		{
			vkDestroyPipeline(port_vk_device, port_vk_shapes[i].pipeline, NULL);
			port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
		}
	port_vk_shapes_count = port_vk_shapes_listed = port_vk_shapes_filed = 0;
	port_shapes_close();
}

void port_vulkan_shapes_counts(unsigned long counts[5])
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	memcpy(counts, port_vk_shapes_counts, sizeof(port_vk_shapes_counts));
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

void port_vulkan_own_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	memcpy(counts, port_vk_own_counts, sizeof(port_vk_own_counts));
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

void port_vulkan_level_counts(struct port_vulkan_level_counts *out)
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	pthread_mutex_lock(&port_vk_shapes_lock);
	*out = port_vk_level_now;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	out->standing = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		out->standing += port_vk_pipeline_table[i].stands != 0;
	pthread_mutex_unlock(&port_vulkan_lock);
}
