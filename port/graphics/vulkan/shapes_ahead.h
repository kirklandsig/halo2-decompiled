/* port/graphics/vulkan/shapes_ahead.h: pipelines made before their first draw, on threads of their own */

/* ---- the shapes of the run before (graphics_shapes.c has the file) ----

   The key of every pipeline a draw needed is written to a list, and the next run's thread
   (port_vk_shapes_main) makes the list's from when the backend first draws, the last run's first,
   in the order it used them. A draw that needs a pipeline the first time asks the list
   (port_vk_shapes_take): made already, it takes it; being made at that moment, it waits for that
   one; not begun, the draw makes it itself and the thread passes it by. The tables of shapes and
   pipelines stay the drawing thread's alone: the thread only fills its own list, under a lock of
   its own, never the backend's. HALO2_PORT_SHAPES_WAIT=1 (tests and timing): the first draw waits
   until the whole list is made.

   The shapes worked out from a level's own materials go on the same list, after the file's
   (level_shapes.h). They are made first, by several threads, while the game waits for them behind
   its loading screen; what the time was too short for is made after it, beside the game. A later
   level's take their places. Those are open shapes (port_vk_open_shape): a draw takes one at once,
   and its own shape goes on the list too, after the level's.

   What the game draws with no material comes from its own code and is known before it has loaded
   anything (graphics_own.c). Those shapes go on the list between the file's and the level's, at the
   first clear (port_vk_own_begin), so that a computer's very first start has them made while the
   game still reads its files. They are made before the file's and have their places kept free of
   it: every map draws them, and a file with more shapes than the room would leave them none. */
#define PORT_VK_SHAPES_ROOM 512          /* the most made ahead of their draws (each keeps the host device's memory) */
#ifndef PORT_VK_LEVEL_ROOM               /* (a test has fewer places) */
#define PORT_VK_LEVEL_ROOM 1536          /* and of a level's (HALO2_PORT_LEVEL_SHAPES_MOST: as many as asked, up to it):
                                            the game's have 800 to 1,110 */
#define PORT_VK_ASKED_ROOM 512           /* and of those draws have asked for since the level came */
#endif
#define PORT_VK_OWN_ROOM 192             /* and of the game's own passes */
#define PORT_VK_SHAPES_THREADS 8         /* the most threads that make them */
#define PORT_VK_SHAPES_LATER 0x40000000u /* a turn after every one of a level's */
#define PORT_VK_LEVEL_LATER 0x10000000u  /* and one after those of a level that are sure to be drawn */
#define PORT_VK_LEVEL_SETTLED 0x20000000u /* and one the wait does not wait for (HALO2_PORT_SHAPES_OPEN_FIRST) */

struct port_vk_shape_record
{
	struct port_shader_key shape;
	struct port_vulkan_pipeline_key pipeline;   /* its shader's entry 0 */
};

/* (from GONE on there is no pipeline and none is coming: gone is
   one that a draw took, that was given back or whose level went; refused is
   one that the host device did not make for the thread) */
enum { PORT_VK_SHAPE_WAITS, PORT_VK_SHAPE_IN_HAND, PORT_VK_SHAPE_MADE, PORT_VK_SHAPE_GONE, PORT_VK_SHAPE_REFUSED };

static pthread_mutex_t port_vk_shapes_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t port_vk_shapes_signal = PTHREAD_COND_INITIALIZER;
static pthread_t port_vk_shapes_threads[PORT_VK_SHAPES_THREADS];
static int port_vk_shapes_started, port_vk_shapes_end, port_vk_shapes_count;
static int port_vk_shapes_filed;         /* of them the file's, the first */
static int port_vk_shapes_first;         /* and of those the ones made at the start */
static int port_vk_own_turn;             /* of the game's own passes, those given a turn before the file's */
static int port_vk_shapes_listed;        /* those and the game's own passes'; the rest are the level's */
static int port_vk_own_done;             /* the game's own are on the list, */
static int port_vk_own_rank = -1;        /* those of at most this rank (-1 none) */
static struct port_vk_shape_record port_vk_own_records[PORT_VK_OWN_ROOM];
static unsigned long port_vk_own_counts[3];
static int port_vk_shapes_hurry;         /* the game waits: every thread works, else the first alone */
static struct
{
	uint32_t hash;                       /* the whole record's */
	unsigned turn;                       /* the lowest is made first */
	int state;
	int level;                           /* one of the level's (a file's that the level's materials have too, as well) */
	VkPipeline pipeline;
	uint64_t second, shown;              /* when it came on the list (port_vk_pipelines_give_back) */
	int asked;                           /* a draw asked for it and has not had it: its time counts from when it is made */
	uint32_t open;                       /* the file's: its open shape's hash (port_vk_level_known) */
	struct port_vk_shape_record const *record;
} port_vk_shapes[PORT_VK_SHAPES_ROOM + PORT_VK_OWN_ROOM + PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM];
static struct port_vk_shape_record *port_vk_level_records;
static void port_vk_pipeline_room_read(void);
static int port_vk_pipeline_room = -1;   /* not read yet */
static uint64_t port_vk_nanoseconds(void);
static uint64_t port_vk_shown, port_vk_second;
/* read from the list, made by the thread, of them taken by a draw, waited
   for by one, and pipelines a draw made itself */
static unsigned long port_vk_shapes_counts[5];
/* the level's (port_vulkan_level_counts) */
static struct port_vulkan_level_counts port_vk_level_now;

/* whether this run's shapes are made as the record's was: a run with
   another host device or other switches has keys of its own */
static int port_vk_shapes_fits(struct port_shader_key const *shape)
{
	int stage;
	/* (the file of a run that made each state its own: no draw comes to them) */
	for (stage = 0; port_vk_open_only && stage < PORT_TEXTURE_STAGES; stage++)
		if ((shape->fixed[stage] & PORT_FIXED_SET) && !(shape->fixed[stage] & PORT_FIXED_LEVELS_OPEN))
			return 0;
	return shape->light == port_vk_light && shape->first_lane == (DWORD)port_vk_first_lane &&
		(!shape->blend || port_vk_blend_reads) &&
		(!shape->depth_read || port_vk_depth_reads);
}

/* the threads that go on with a level's list when the game no longer waits
   for it. A level has some 700 shapes, and on a computer's first visit a
   card's driver may take 50 ms for each: with one thread the last were made
   half a minute into the level, and a draw that came before its turn stood
   still. So with a card half the processors but one go on, the game's own
   threads have the rest, and with four or fewer it is one. Where the
   processor draws it is one too: the driver needs them all */
static int port_vk_shapes_stay = 1;
static void port_vk_shapes_stay_set(void)
{
	int const some = (int)port_raster_processors() / 2 - 1;
	port_vk_shapes_stay = port_vk_processor || some < 1 ? 1 : some < PORT_VK_SHAPES_THREADS ? some : PORT_VK_SHAPES_THREADS;
}

/* the next to be made for a thread, or -1 (the list's lock held) */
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

/* Whether the program has addresses to spare. It is a 32-bit one, a
   card's driver lives in it too, and what that keeps of a pipeline is not
   known: a tenth of a megabyte with some, and 2.5 on the software one. With
   none left a driver may write to where nothing is, and the game is gone. So
   on a card a thread asks, now and then, whether so many megabytes would
   still fit before it makes what no draw has asked for; where they do not,
   that is left to its first draw. HALO2_PORT_VULKAN_ADDRESSES: the
   megabytes, 0 not asked; unset 512 */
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

/* a shape's pipeline made, on a thread of the list's (not with
   port_vk_shader: its time is the drawing thread's); 0 when the host device
   refused it */
static VkPipeline port_vk_shapes_make(struct port_vk_shape_record const *record)
{
	VkPipeline pipeline = VK_NULL_HANDLE;
	VkShaderModule module = VK_NULL_HANDLE;
	VkShaderModuleCreateInfo info;
	size_t count = 0;
	uint32_t *words = port_shader_fragment(&record->shape, &count);
	memset(&info, 0, sizeof(info));
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = count * sizeof(uint32_t);
	info.pCode = words;
#ifdef __APPLE__
	/* (a module of its own: one keeps what it compiled without the object) */
	if (words && port_vk_mac_warm() && port_vk_code &&
		vkCreateShaderModule(port_vk_device, &info, NULL, &module) == VK_SUCCESS)
	{
		VkPipeline warm = VK_NULL_HANDLE;
		port_vk_code_none = 1;
		if (port_vk_make_key_pipeline(module, record->shape.depth_read != 0, &record->pipeline, &warm))
			vkDestroyPipeline(port_vk_device, warm, NULL);
		port_vk_code_none = 0;
		vkDestroyShaderModule(port_vk_device, module, NULL);
		module = VK_NULL_HANDLE;
	}
#endif
	if (words && vkCreateShaderModule(port_vk_device, &info, NULL, &module) == VK_SUCCESS)
	{
		if (!port_vk_make_key_pipeline(module, record->shape.depth_read != 0, &record->pipeline, &pipeline))
			pipeline = VK_NULL_HANDLE;
		vkDestroyShaderModule(port_vk_device, module, NULL);
	}
	free(words);
	return pipeline;
}

static int port_vk_shapes_alive;         /* threads begun that have not ended */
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
		/* (the threads beside the first end with the game's wait
		   for a level: eight stacks are much in a program of 32 bits) */
		while (!port_vk_shapes_end && (i = port_vk_shapes_next(thread)) < 0 &&
			!(thread >= port_vk_shapes_stay && !port_vk_shapes_hurry))
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		if (port_vk_shapes_end || i < 0)
			break;
		record = *port_vk_shapes[i].record;
		if (!port_vk_shapes_fits(&record.shape) || (record.pipeline.pass && !port_vk_depth_format))
		{
			port_vk_shapes[i].state = PORT_VK_SHAPE_REFUSED;
			pthread_cond_broadcast(&port_vk_shapes_signal);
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
				port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;
				pthread_cond_broadcast(&port_vk_shapes_signal);
				continue;
			}
		}
		/* (an entry in a thread's hand stays where it is) */
		port_vk_shapes[i].state = PORT_VK_SHAPE_IN_HAND;
		pthread_mutex_unlock(&port_vk_shapes_lock);
		pipeline = port_vk_shapes_make(&record);
		pthread_mutex_lock(&port_vk_shapes_lock);
		port_vk_shapes[i].pipeline = pipeline;
		port_vk_shapes[i].state = pipeline ? PORT_VK_SHAPE_MADE : PORT_VK_SHAPE_REFUSED;
		/* the device is lost, not this one refused: the rest is
		   not tried. (The game's thread hears of it at its own next call) */
		if (!pipeline && __atomic_load_n(&port_vk_make_lost, __ATOMIC_RELAXED))
			port_vk_shapes_end = 1;
		if (pipeline && i < port_vk_shapes_filed)
			port_vk_shapes_counts[1]++;
		else if (pipeline && i < port_vk_shapes_listed)
			port_vk_own_counts[1]++;
		if (pipeline && port_vk_shapes[i].level)
			port_vk_level_now.made++;
		pthread_cond_broadcast(&port_vk_shapes_signal);
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	__atomic_sub_fetch(&port_vk_shapes_alive, 1, __ATOMIC_RELEASE);
	return NULL;
}

/* threads for the list: one, or as many as the level's hurry is for
   (port_vk_level_hurry); 0 when there is none at all */
static int port_vk_shapes_start(int wanted)
{
	/* (those of the last level have ended, or end after the one
	   in hand) */
	while (wanted > 1 && port_vk_shapes_started > port_vk_shapes_stay)
		pthread_join(port_vk_shapes_threads[--port_vk_shapes_started], NULL);
	if (wanted > 1)
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		port_vk_shapes_hurry = 1;
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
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
	return port_vk_shapes_started;
}

#ifdef __APPLE__
/* On a Mac the threads that stay beside the game all begin with the first, not only when a level comes: they make
   shapes side by side (no cache object, vulkan/driver_code.h), and what is listed before the first level is then made
   sooner. (Not port_vk_shapes_start with their number: that is the level's hurry) */
static void port_vk_shapes_start_stay(void)
{
	while (port_vk_shapes_started && port_vk_shapes_started < port_vk_shapes_stay)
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
#endif

/* how many are waiting or in a thread's hand (the list's lock held); the
   level's alone, or all */
static int port_vk_shapes_open(int level)
{
	int i, open = 0;
	for (i = 0; i < port_vk_shapes_count; i++)
		open += (!level || (port_vk_shapes[i].level && port_vk_shapes[i].turn < PORT_VK_LEVEL_SETTLED)) &&
			(port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS || port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND);
	return open;
}

/* the most pipelines kept that no draw has asked for */
static int port_vk_pipelines_most(void);

/* which of the game's own passes are made ahead: HALO2_PORT_OWN_SHAPES, 0
   none of them, 1 those of nearly every run, 2 all; unset: all on a graphics
   card, and where the host device is the processor those of nearly every run.
   Their rank at most, -1 none */
static int port_vk_own_rank_read(void)
{
	char const *some = getenv("HALO2_PORT_OWN_SHAPES");
	if (!port_shapes_wanted())
		return -1;
	if (some && *some >= '0' && *some <= '2')
		return *some - '1';
	return port_vk_processor ? 0 : 1;
}

/* an entry of the list filled anew */
static void port_vk_shapes_set(int i, struct port_vk_shape_record const *record, uint32_t hash, unsigned turn, int state,
	VkPipeline pipeline)
{
	memset(&port_vk_shapes[i], 0, sizeof(port_vk_shapes[i]));
	port_vk_shapes[i].record = record;
	port_vk_shapes[i].hash = hash;
	port_vk_shapes[i].turn = turn;
	port_vk_shapes[i].state = state;
	port_vk_shapes[i].pipeline = pipeline;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
}

/* the list read and its thread begun, once, when the backend is ready to
   draw (the lock held) */
static void port_vk_shapes_begin(void)
{
	char const *wait = getenv("HALO2_PORT_SHAPES_WAIT");
	int i, most;
	port_vk_pipeline_room_read();
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	port_vk_second = port_vk_nanoseconds() / 1000000000u;
	port_vk_shapes_listed = port_shapes_open(sizeof(struct port_vk_shape_record), PORT_VK_SHAPES_ROOM);
	/* no more are made at the start than are kept, with the game's own
	   passes, whose places are left free. (Those behind them stay on the
	   list as shapes that are gone: a level that may draw with them has
	   them made with its own, port_vk_level_known, and a draw finds them
	   where they stand) */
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
		while (port_vk_shapes_open(0))
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		pthread_mutex_unlock(&port_vk_shapes_lock);
	}
}

/* a shape's place on the list, -1 with none (the drawing thread alone puts
   entries on the list and takes them off) */
static int port_vk_shapes_find(struct port_vk_shape_record const *record)
{
	uint32_t hash;
	int i;
	if (!port_vk_shapes_count)
		return -1;
	hash = port_vk_key_hash(record, sizeof(*record));
	for (i = 0; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].hash == hash && !memcmp(port_vk_shapes[i].record, record, sizeof(*record)))
			return i;
	return -1;
}

static int port_vk_shapes_state(int index)
{
	int state;
	if (index < 0)
		return PORT_VK_SHAPE_GONE;
	pthread_mutex_lock(&port_vk_shapes_lock);
	state = port_vk_shapes[index].state;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return state;
}

/* an entry whose pipeline was given back, or taken and given back, to be made once more: where it
   stands, as a second entry of the same shape would never be found (port_vk_shapes_find has the
   first). The list's lock is held */
static void port_vk_shapes_once_more(int i)
{
	port_vk_shapes[i].state = PORT_VK_SHAPE_WAITS;
	port_vk_shapes[i].pipeline = VK_NULL_HANDLE;
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	port_vk_shapes[i].asked = 0;
}

/* a shape a draw wants, for the thread to make beside the game, the next
   it makes: put on the list, or its turn there. 0 where it cannot be */
static int port_vk_shapes_ask(struct port_vk_shape_record const *record, int index)
{
	if (!port_vk_shapes_started || !port_vk_level_records)
		return 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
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
			for (index = port_vk_shapes_listed; index < port_vk_shapes_count && port_vk_shapes[index].state != PORT_VK_SHAPE_GONE;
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
	pthread_cond_broadcast(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

/* a draw's first use of a pipeline: 1 with the one the thread made for it */
static int port_vk_shapes_take(struct port_vk_shape_record const *record, VkPipeline *out)
{
	int i = port_vk_shapes_find(record), taken = 0;
	if (i < 0)
		return 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
		port_vk_shapes_counts[3]++;
	while (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
		pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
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

/* from level to level. What was made ahead of a level and not
   drawn yet was destroyed when the next one came, also what that one has on
   its own list, and what the level after it has: a player goes back to the
   menus after every game, and in 25 minutes of short games 3,600 pipelines
   were made ahead of 30 levels, 3,357 of them for the second time or more.
   So they are put aside while the new list is made: a shape on it
   takes the pipeline that is there (port_vk_aside_take), and of the rest as
   many stay on the list, behind the level's, as the room has place for with
   everything of the new level made, the newest first
   (port_vk_aside_settle): never more memory than before */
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

/* the level's part of the list taken off it: those no draw took are put
   aside, or destroyed where nothing comes after (nothing on the host device
   names them) */
static void port_vk_shapes_level_off(int aside)
{
	int i;
	if (aside && !port_vk_aside)
		port_vk_aside = malloc(PORT_VK_ASIDE_ROOM * sizeof(*port_vk_aside));
	pthread_mutex_lock(&port_vk_shapes_lock);
	/* (all that wait first: the thread that ends one takes the next before
	   the wait below has the lock again, and so made the whole rest) */
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_WAITS)
			port_vk_shapes[i].state = PORT_VK_SHAPE_GONE;
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
	{
		while (port_vk_shapes[i].state == PORT_VK_SHAPE_IN_HAND)
			pthread_cond_wait(&port_vk_shapes_signal, &port_vk_shapes_lock);
		if (!port_vk_shapes[i].pipeline)
			continue;
		if (aside && port_vk_aside && port_vk_aside_count < PORT_VK_ASIDE_ROOM)
		{
			struct port_vk_aside *kept = &port_vk_aside[port_vk_aside_count++];
			kept->record = *port_vk_shapes[i].record;
			kept->hash = port_vk_shapes[i].hash;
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
		if (port_vk_aside[i].pipeline && port_vk_aside[i].hash == hash && !memcmp(&port_vk_aside[i].record, record, sizeof(*record)))
		{
			pipeline = port_vk_aside[i].pipeline;
			port_vk_aside[i].pipeline = VK_NULL_HANDLE;
			port_vk_aside_counts[0]++;
		}
	return pipeline;
}

/* the new level's list is whole: what is still aside goes behind it, or
   goes */
static void port_vk_aside_settle(void)
{
	int i, held = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		held += port_vk_pipeline_table[i].made || port_vk_pipeline_table[i].stands;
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
		if (held < port_vk_pipeline_room && port_vk_level_records && at < PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM / 2)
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
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* the threads ended (after the shape in each one's hand) and what no draw
   took destroyed: the backend's end, before its shaders and passes go */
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
		if (__atomic_load_n(&port_vk_shapes_alive, __ATOMIC_ACQUIRE) > 0)
			port_vk_hung = 2;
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
	int i;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < 5; i++)
		counts[i] = port_vk_shapes_counts[i];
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
