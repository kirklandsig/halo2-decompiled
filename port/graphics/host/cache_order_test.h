/* Included by vulkan_test.c. Run python3 -B port/graphics/host/vulkan_test.py.

   A missing or damaged driver file lets the device start with an empty cache.
   Only intact, matching files reach the driver. A failed write leaves the last
   good copy and a working disk gets another try. Closing the cache limits the
   wait for its writer. A draw can stop waiting for a worker.

   Start, refuse a file, change cards, write, break a write, lose the device
   or start again. Append complete or damaged shapes and try to repair
   the list at the next start. Separately, put a saved shape on a level's
   list, start or finish work, draw, leave or stop.
   Search breadth first through the step limit. Try each step from a copy
   of the state before merging. Print the first path to each broken rule. */
/* Shortest orders left for a decision                         Why
   Read bad file, rival publishes, delete by name              Removing only the file read needs coordination across processes.
   Driver refuses saved and empty caches, restart              Both calls can fail for lack of memory even with good bytes.
   Read matching header and hash, driver fails inside open     Only the driver knows the body.
   Worker hangs in compiler, leave level or quit               Reclaiming a worker's live slot or device is unsafe.
   Load huge shapes file                                      The reader in graphics_shapes.c sets no file size limit.
   Fill the 4096 slots, then repeat another shape              The append filter in pipelines.h can no longer remember it.
   Load a shape with a valid hash but impossible fields        The reader trusts records written by this program.
*/
#include <assert.h>
#include <errno.h>
#include <sys/wait.h>

enum cache_action
{
	start_cache, refuse_cache, change_card, cut_cache, zero_tail,
	save_cache, rival_save, save_small, sync_invalid, sync_bad_fd, sync_missing,
	fail_open, fail_head, fail_body, fail_sync, fail_close, fail_replace, empty_cache, long_header, lose_cache, quit_cache,
	shape_for_list, ask_shape, worker_begins, worker_finishes, take_shape, leave_level, stop_workers,
	append_one, append_two, torn_entry, zero_entry, repair, rival_repair, short_repair, close_repair, replace_repair, action_count
};
static char const *const cache_words[] = {
	"start", "refuse", "change card", "cut", "zero tail",
	"save", "save / rival opens and stops", "save one word", "sync EINVAL", "sync EBADF", "sync ENOSYS",
	"open fails", "header fails", "half written", "sync fails", "close fails", "replace fails",
	"empty", "33-byte header", "lose card", "quit",
	"level", "ask", "worker starts", "worker finishes", "draw", "leave", "stop workers",
	"append 1", "append 2", "short append", "zero append", "repair", "repair / rival opens and stops", "short repair", "repair close fails",
	"repair rename fails"
};
enum { cache_depth = 9 };
struct cache_path { int length; enum cache_action step[cache_depth]; };
static struct cache_path cache_path;

/* Report only the shortest example of each failure. */
static void cache_check(int good, char const *rule)
{
	static char const *failed[32];
	static int count;
	if (good)
		return;
	for (int i = 0; i < count; i++)
		if (!strcmp(failed[i], rule))
			return;
	assert(count < 32);
	failed[count++] = rule;
	fprintf(stderr, "FAIL vulkan %s", rule);
	for (int i = 0; i < cache_path.length; i++)
		fprintf(stderr, " / %s", cache_words[cache_path.step[i]]);
	fputc('\n', stderr);
	test_failures++;
}

/* The IDs and UUID start at zero. Changing cards sets deviceID to 1.
   A one-word payload can grow, so a failed save has an old file to preserve. */
static struct port_code_card const cache_card;
static uint32_t const cache_old[] = { 32, 1, 0, 0, 0, 0, 0, 0, 77 };
static uint32_t const cache_new[] = { 32, 1, 0, 0, 0, 0, 0, 0, 88, 99 };
static enum cache_action cache_fault;
static int cache_part, cache_given;

static void PORT_VKAPI cache_properties(VkPhysicalDevice device, port_vk_physical_device_properties *p)
{
	test_device_properties(device, p);
	p->deviceID = cache_fault == change_card;
}

static VkResult PORT_VKAPI cache_create(VkDevice device, VkPipelineCacheCreateInfo const *info,
	void const *allocator, VkPipelineCache *out)
{
	if (info->initialDataSize)
	{
		cache_given++;
		if (cache_fault == refuse_cache)
			return VK_ERROR_OUT_OF_DEVICE_MEMORY;
	}
	*out = TEST_CODE_CACHE;
	return VK_SUCCESS;
}

static VkResult PORT_VKAPI cache_data(VkDevice device, VkPipelineCache cache, size_t *size, void *out)
{
	if (cache_fault == empty_cache)
	{
		*size = 0;
		return VK_SUCCESS;
	}
	size_t const bytes = cache_fault == save_small ? sizeof(cache_old) : sizeof(cache_new);
	if (out)
	{
		assert(*size >= bytes);
		memcpy(out, cache_fault == save_small ? cache_old : cache_new, bytes);
		if (cache_fault == long_header)
			*(uint32_t *)out = 33;
	}
	*size = bytes;
	return VK_SUCCESS;
}

/* A short write really writes half. The reader below sees what reached disk. */
FILE *__real_fopen(char const *, char const *);
size_t __real_fwrite(void const *, size_t, size_t, FILE *);
int __real_fclose(FILE *);
int __real_fsync(int);
int __real_port_file_replace(char const *, char const *);

/* A child can disappear after each of the five steps before publication. */
static int interrupted, reached;
static void interrupt_write(void)
{
	if (interrupted > 0 && ++reached == interrupted)
		_exit(7);
}

FILE *__wrap_fopen(char const *name, char const *mode)
{
	if (cache_fault == fail_open && *mode == 'w')
	{
		errno = EACCES;
		return NULL;
	}
	FILE *f = __real_fopen(name, mode);
	if (f && *mode == 'w' && interrupted < 0)
		_exit(7);
	if (f && *mode == 'w')
		interrupt_write();
	return f;
}

size_t __wrap_fwrite(void const *p, size_t size, size_t count, FILE *f)
{
	if (cache_fault == fail_head || cache_fault == fail_body)
	{
		int const body = cache_part++;
		if ((!body && cache_fault == fail_head) || (body && cache_fault == fail_body))
			count /= 2;
	}
	size_t put = __real_fwrite(p, size, count, f);
	interrupt_write();
	return put;
}

int __wrap_fsync(int fd)
{
	switch (cache_fault)
	{
	case fail_sync: errno = EIO; return -1;
	case sync_invalid: errno = EINVAL; return -1;
	case sync_bad_fd: errno = EBADF; return -1;
	case sync_missing: errno = ENOSYS; return -1;
	default: break;
	}
	int result = __real_fsync(fd);
	interrupt_write();
	return result;
}

int __wrap_fclose(FILE *f)
{
	int result = __real_fclose(f);
	interrupt_write();
	return cache_fault == fail_close ? EOF : result;
}

int __wrap_port_file_replace(char const *from, char const *to)
{
	/* Interrupt another process just as it opens its work file. The closed
	   file we are about to publish must still contain our own bytes. */
	if (cache_fault == rival_save || cache_fault == rival_repair)
	{
		int status;
		pid_t child = fork();
		assert(child >= 0);
		if (!child)
		{
			interrupted = -1;
			if (cache_fault == rival_save)
				port_code_write(&cache_card, cache_old, sizeof(cache_old));
			else
				port_shapes_open(sizeof(int), 2);
			_exit(1);
		}
		assert(waitpid(child, &status, 0) == child && WIFEXITED(status) && WEXITSTATUS(status) == 7);
	}
	if (cache_fault != fail_replace)
		return __real_port_file_replace(from, to);
	remove(from);
	return 0;
}

/* Distinguish the two complete files, absence and a damaged file. */
enum saved_code { absent, older, newer, damaged };
static enum saved_code cache_saved(void)
{
	size_t size;
	if (access(PORT_CODE_FILE, F_OK))
		return absent;
	void *bytes = port_code_read(&cache_card, &size);
	enum saved_code result = size == sizeof(cache_old) && !memcmp(bytes, cache_old, size) ? older :
		size == sizeof(cache_new) && !memcmp(bytes, cache_new, size) ? newer : damaged;
	free(bytes);
	return result;
}

struct cache_state
{
	enum saved_code disk;
	int open, loaded, last;
	int shape, level, asked, stopped;
	/* The complete small shape file, including any damaged tail, and
	   the expected order of its two distinct records at the next start. */
	unsigned char file[128];
	int length, torn, first, second;
};

/* Recreate the visible file and the writer's two size markers before one step.
   The two damage steps include a restart before the observer reads the file. */
static int cache_step(struct cache_state *s, enum cache_action action)
{
	if (s->open != (action > zero_tail) || (!s->disk && (action == cut_cache || action == zero_tail)))
		return 0;
	if (action == save_small && s->last)
		return 0;
	remove(PORT_CODE_FILE);
	if (s->disk)
		assert(port_code_write(&cache_card, s->disk == older ? cache_old : cache_new,
			s->disk == older ? sizeof(cache_old) : sizeof(cache_new)));
	port_vk_code_card = cache_card;
	port_vk_code_counts[0] = s->loaded;
	port_vk_code_size = s->last;
	port_vk_code = s->open ? TEST_CODE_CACHE : VK_NULL_HANDLE;
	cache_given = cache_part = 0;
	cache_fault = action;
	enum saved_code want = s->disk;
	if (!s->open)
	{
		if (action == cut_cache || action == zero_tail)
		{
			FILE *f = fopen(PORT_CODE_FILE, "r+b");
			assert(f && !fseek(f, -4, SEEK_END));
			if (action == cut_cache)
				assert(!ftruncate(fileno(f), ftell(f)));
			else
				assert(fwrite(&(uint32_t){0}, 4, 1, f) == 1);
			fclose(f);
		}
		port_vk_code_open();
		cache_check(cache_given == (s->disk && action <= refuse_cache), "only a whole matching file reaches the driver");
		cache_check(port_vk_code && (port_vk_code_counts[0] != 0) == (s->disk && action == start_cache),
			"the device can start empty");
		s->open = 1;
		if (action != start_cache)
			want = absent;
	}
	else if (action >= lose_cache)
	{
		port_vk_lost = action == lose_cache;
		port_vk_code_close();
		s->open = port_vk_lost = 0;
	}
	else
	{
		unsigned long const saves = port_vk_code_counts[2];
		port_vk_code_write(port_vk_device, port_vk_code);
		if (action <= sync_missing)
			want = action == save_small ? older : newer;
		else
			cache_check(port_vk_code_size == s->last && port_vk_code_counts[2] == saves,
				"a failed save does not count");
	}
	cache_fault = start_cache;
	s->disk = cache_saved();
	cache_check(s->disk == want, action == refuse_cache ? "remove refused bytes" :
		action == long_header ? "reject a wrong header length" :
		action == save_cache ? "retry a failed save of the same size" : cache_words[action]);
	s->loaded = s->open ? (int)port_vk_code_counts[0] : 0;
	s->last = s->open ? (int)port_vk_code_size : 0;
	/* After changing cards the open cache is empty. Further steps can
	   use the same card ID as any other empty start. */
	return s->disk == want;
}

/* Expire the draw's wait in one step. Outside this search the real
   condition variables run, including the separate late worker test. */
static int searching_shapes, draw_waits;
int __real_pthread_cond_wait(pthread_cond_t *, pthread_mutex_t *);
int __real_pthread_cond_clockwait(pthread_cond_t *, pthread_mutex_t *, clockid_t, struct timespec const *);

/* Stop at the first unbounded wait and print the path that reached it. */
int __wrap_pthread_cond_wait(pthread_cond_t *condition, pthread_mutex_t *lock)
{
	if (searching_shapes && condition == &port_vk_shapes_put_down)
	{
		cache_check(0, "draw waits without a deadline");
		exit(1);
	}
	return __real_pthread_cond_wait(condition, lock);
}

/* Simulate a timeout while the worker still holds the shape. */
int __wrap_pthread_cond_clockwait(pthread_cond_t *condition, pthread_mutex_t *lock, clockid_t clock,
	struct timespec const *until)
{
	if (!searching_shapes || condition != &port_vk_shapes_put_down)
		return __real_pthread_cond_clockwait(condition, lock, clock, until);
	if (++draw_waits > 1)
	{
		cache_check(0, "draw waits again after timeout");
		exit(1);
	}
	struct timespec limit = port_monotonic_deadline(2000);
	cache_check(clock == CLOCK_MONOTONIC && (until->tv_sec < limit.tv_sec ||
		(until->tv_sec == limit.tv_sec && until->tv_nsec <= limit.tv_nsec)), "draw waits at most two seconds");
	return ETIMEDOUT;
}

/* One saved pipeline. A worker can hold it over both level changes. */
static struct port_vk_shape_record const saved_shape = { .pipeline.write = 7 };

static int shape_step(struct cache_state *s, enum cache_action action)
{
	VkPipeline pipeline = 0;
	port_vk_shapes_set(0, port_shapes_at(0), port_vk_key_hash(&saved_shape, sizeof(saved_shape)),
		s->asked ? 0 : 1, s->shape, s->shape == PORT_VK_SHAPE_MADE ? 17 : 0);
	port_vk_shapes[0].level = s->level;
	port_vk_shapes[0].asked = s->asked;
	port_vk_shapes_end = s->stopped;
	port_vk_level_now.told = 0;
	switch (action)
	{
	case shape_for_list:
		if (s->level || s->stopped)
			return 0;
		port_vk_level_listed(0, 1);
		break;
	case ask_shape:
		cache_check(port_vk_shapes_ask(&saved_shape, 0) == !s->stopped, "no request after workers stop");
		break;
	case worker_begins:
		if (s->stopped || port_vk_shapes_next(0) < 0)
			return 0;
		port_vk_shapes_tell(0, PORT_VK_SHAPE_IN_HAND);
		break;
	case worker_finishes:
		if (s->shape != PORT_VK_SHAPE_IN_HAND)
			return 0;
		port_vk_shapes[0].pipeline = 17;
		port_vk_shapes_tell(0, PORT_VK_SHAPE_MADE);
		break;
	case take_shape:
		draw_waits = 0;
		cache_check(!port_vk_shapes_take(&(struct port_vk_shape_record){0}, &pipeline), "different draw takes nothing");
		cache_check(port_vk_shapes_take(&saved_shape, &pipeline) == (s->shape == PORT_VK_SHAPE_MADE) &&
			pipeline == (s->shape == PORT_VK_SHAPE_MADE ? 17 : 0), "only the matching draw takes the result once");
		if (s->shape == PORT_VK_SHAPE_IN_HAND)
			cache_check(draw_waits == 1 && port_vk_shapes[0].state == PORT_VK_SHAPE_IN_HAND,
				"timeout leaves the shape with its worker");
		break;
	case leave_level:
		port_vk_shapes_level_off(0);
		cache_check(!port_vk_shapes[0].level && port_vk_shapes[0].state == s->shape, "a saved entry survives a level");
		break;
	case stop_workers:
		port_vk_shapes_no_more();
		break;
	default:
		return 0;
	}
	s->shape = port_vk_shapes[0].state;
	s->level = port_vk_shapes[0].level;
	s->asked = port_vk_shapes[0].asked;
	s->stopped = port_vk_shapes_end;
	cache_check(!s->stopped || !port_vk_shapes_to_come(0), "no wait for a stopped list");
	return 1;
}

/* Restore the actual file before every step. The observer opens a fresh
   run after saving the bytes for the queue, so its repair cannot hide the
   difference between an interrupted and a successful replacement. */
static int list_step(struct cache_state *s, enum cache_action action)
{
	char const *name = "shapes.bin";
	int number = action == append_two ? 2 : 1;
	if (action >= repair && !s->torn)
		return 0;
	remove(name);
	if (s->length)
	{
		FILE *f = fopen(name, "wb");
		assert(f && fwrite(s->file, 1, s->length, f) == s->length && !fclose(f));
	}
	cache_part = 0;
	cache_fault = action == rival_repair ? rival_repair : action == short_repair ? fail_head : action == close_repair ? fail_close :
		action == replace_repair ? fail_replace : start_cache;
	port_shapes_open(sizeof(number), 2);
	if (action < repair)
	{
		if (action == torn_entry)
			cache_fault = fail_head;
		port_shapes_add(&number);
		if (action == append_one || action == append_two)
		{
			if (number != s->first)
				s->second = s->first;
			s->first = number;
		}
	}
	port_shapes_close();
	cache_fault = start_cache;
	if (action == zero_entry)
	{
		FILE *f = fopen(name, "r+b");
		assert(f && !fseek(f, -4, SEEK_END) && fwrite(&(int){0}, 4, 1, f) == 1 && !fclose(f));
	}
	FILE *f = fopen(name, "rb");
	assert(f);
	unsigned char file[sizeof(s->file)] = { 0 };
	int length = (int)fread(file, 1, sizeof(file), f);
	assert(feof(f) && !fclose(f));
	if (action > rival_repair)
		cache_check(length == s->length && !memcmp(file, s->file, sizeof(file)), "a failed repair keeps the file");
	else
		s->torn = action == torn_entry || action == zero_entry;
	s->length = length;
	memcpy(s->file, file, sizeof(file));
	int count = port_shapes_open(sizeof(number), 2);
	cache_check(count == (s->second ? 2 : s->first ? 1 : 0) &&
		(!count || !memcmp(port_shapes_at(0), &s->first, sizeof(number))) &&
		(count < 2 || !memcmp(port_shapes_at(1), &s->second, sizeof(number))), "keep every complete shape in order");
	port_shapes_close();
	return 1;
}

/* The queue also holds the full keys of states already seen. */
static void cache_search(char const *name, int first, int end, int depth,
	int (*step)(struct cache_state *, enum cache_action))
{
	struct cache_state states[256] = { 0 };
	struct cache_path paths[256] = { 0 };
	int count = 1, tried = 0;
	for (int i = 0; i < count; i++)
	{
		if (paths[i].length == depth)
			break;
		for (int a = first; a < end; a++)
		{
			struct cache_state next = states[i];
			cache_path = paths[i];
			cache_path.step[cache_path.length++] = a;
			if (!step(&next, a))
				continue;
			tried++;
			int j = 0;
			while (j < count && memcmp(&states[j], &next, sizeof(next)))
				j++;
			if (j == count)
			{
				assert(count < 256);
				states[count] = next;
				paths[count++] = cache_path;
			}
		}
	}
	cache_check(tried > 0, "search exercised cache transitions");
	printf("vulkan %s through %d steps, %d transitions, %d states\n", name, depth, tried, count);
}

/* End a real writer without running any exit functions. Check both the
   existing file and the next successful write over the unfinished file. */
static void interrupted_writes(void)
{
	int good = port_code_write(&cache_card, cache_old, sizeof(cache_old));
	for (int step = 1; step <= 10; step++)
	{
		int status;
		pid_t child = fork();
		assert(child >= 0);
		if (!child)
		{
			interrupted = 1 + (step - 1) % 5;
			port_code_write(&cache_card, cache_new, sizeof(cache_new));
			_exit(1);
		}
		assert(waitpid(child, &status, 0) == child);
		good &= WIFEXITED(status) && WEXITSTATUS(status) == 7 && cache_saved() == older;
	}
	test_check("an interruption at open, header, body, sync or close preserves the previous file",
		good && port_code_write(&cache_card, cache_new, sizeof(cache_new)) && cache_saved() == newer);
}

/* Report a size that would wrap if increased by a sixteenth.
   As in the watch, the driver can return just the records that fit. */
static VkResult PORT_VKAPI large_cache(VkDevice device, VkPipelineCache cache, size_t *size, void *out)
{
	if (!out)
	{
		*size = (SIZE_MAX / 17) * 16 + 1;
		return VK_SUCCESS;
	}
	if (*size != PORT_CODE_BYTES)
		return VK_ERROR_OUT_OF_HOST_MEMORY;
	cache_data(device, cache, size, out);
	return VK_INCOMPLETE;
}

static void cache_growth(void)
{
	int good = 1;
	remove(PORT_CODE_FILE);
	vkGetPipelineCacheData = large_cache;
	for (int run = 0; run < 400; run++)
	{
		port_vk_code_open();
		port_vk_code_write(port_vk_device, port_vk_code);
		port_vk_code_close();
		good &= cache_saved() == (run % 2 ? absent : newer);
	}
	test_check("400 starts bound a growing cache and start over when a loaded one overflows", good);
	vkGetPipelineCacheData = cache_data;
}

/* A worker comes back late. A draw that gave up must leave the slot alone. */
static void *late_shape(void *unused)
{
	usleep(3500000);
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes[0].pipeline = 17;
	port_vk_shapes_tell(0, PORT_VK_SHAPE_MADE);
	pthread_cond_broadcast(&port_vk_shapes_put_down);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return NULL;
}

static void cache_draw(void)
{
	pthread_t worker;
	VkPipeline pipeline = 0;
	port_vk_shapes_end = 0;
	port_vk_shapes_tell(0, PORT_VK_SHAPE_IN_HAND);
	assert(!__real_pthread_create(&worker, NULL, late_shape, NULL));
	int taken = port_vk_shapes_take(&saved_shape, &pipeline);
	test_check("start / worker starts / draw can continue before the worker answers",
		!taken && !pipeline && port_vk_shapes_state(0) == PORT_VK_SHAPE_IN_HAND);
	pthread_join(worker, NULL);
	test_check("the late pipeline still belongs to its own shape",
		port_vk_shapes_take(&saved_shape, &pipeline) && pipeline == 17);
}

/* Run the search with one saved shape and no host worker. */
static void cache_shapes(void)
{
	port_shapes_open(sizeof(saved_shape), 4);
	port_shapes_add(&saved_shape);
	port_shapes_close();
	port_vk_shapes_begin();
	port_vk_level_prepare();
	assert(port_vk_shapes_count == 1 && port_vk_shapes_started == 1);
	searching_shapes = 1;
	cache_search("worker", shape_for_list, append_one, cache_depth, shape_step);
	searching_shapes = 0;
	cache_draw();
	/* The search stepped the worker by hand. Now a real worker takes
	   the same file, with the driver calls from test_worker_pipeline. */
	port_vk_shapes_alive = port_vk_shapes_started = 0;
	port_vk_shapes_stop();
	orders = 1;
	vkCreateShaderModule = create_module;
	vkCreateGraphicsPipelines = create_pipeline;
	vkDestroyShaderModule = destroy_module;
	vkDestroyPipeline = port_vk_leave_one;
	modules_destroyed = 1;
	port_vk_depth_reads = 1;
	setenv("HALO2_PORT_SHAPES_WAIT", "1", 1);
	setenv("HALO2_PORT_VULKAN_ADDRESSES", "0", 1);
	port_vk_shapes_begin();
	test_check("a worker makes the saved pipeline",
		port_vk_shapes[0].state == PORT_VK_SHAPE_MADE && modules_destroyed == 2);
	port_vk_shapes_stop();
}

/* Hold the first size query while another pipeline finishes or the game
   leaves the device with the worker. */
static pthread_barrier_t probe;
static VkResult PORT_VKAPI held_query(VkDevice device, VkPipelineCache code, size_t *size, void *out)
{
	pthread_barrier_wait(&probe);
	pthread_barrier_wait(&probe);
	return cache_data(device, code, size, out);
}

static void *first_pipeline(void *unused)
{
	port_vk_shapes_make(&saved_shape);
	return NULL;
}

static void cache_probe(void)
{
	static char const *const cases[] = {
		"another pipeline can start the writer while the first query waits",
		"the game can close a hung cache and a late answer starts no writer"
	};
	pthread_barrier_init(&probe, NULL, 2);
	for (int close = 0; close < 2; close++)
	{
		pthread_t worker, writer;
		port_vk_code_open();
		vkGetPipelineCacheData = held_query;
		assert(!__real_pthread_create(&worker, NULL, first_pipeline, NULL));
		pthread_barrier_wait(&probe);
		int const available = !pthread_mutex_trylock(&port_vk_code_lock);
		vkGetPipelineCacheData = cache_data;
		if (available)
		{
			pthread_mutex_unlock(&port_vk_code_lock);
			if (close)
			{
				port_vk_hung = 2;
				port_vk_code_close();
			}
			else
			{
				port_vk_code_more();
				writer = port_vk_code_thread;
			}
		}
		pthread_barrier_wait(&probe);
		pthread_join(worker, NULL);
		test_check(cases[close], available && (close ? !port_vk_code_runs :
			port_vk_code_runs == 1 && pthread_equal(writer, port_vk_code_thread) && port_vk_code_made == 2));
		if (port_vk_code)
			port_vk_code_close();
		port_vk_hung = 0;
	}
	pthread_barrier_destroy(&probe);
}

/* The driver answers after the deadline so an unbounded join fails promptly too. */
static VkResult PORT_VKAPI slow_cache(VkDevice d, VkPipelineCache c, size_t *size, void *out)
{
	if (out)
		usleep(3500000);
	return cache_data(d, c, size, out);
}

static void cache_quit(void)
{
	remove(PORT_CODE_FILE);
	port_vk_code_open();
	vkGetPipelineCacheData = slow_cache;
	orders = 1;
	port_vk_code_more();
	assert(port_vk_code_runs == 1);
	double start = test_seconds();
	port_vk_code_close();
	test_check("start / draw / quit with a slow cache writer leaves the device alone after two seconds",
		test_seconds() - start < 3 && port_vk_hung == 2);
	while (__atomic_load_n(&port_vk_code_alive, __ATOMIC_ACQUIRE))
		usleep(1000);
}

static int test_cache_orders(void)
{
	assert(getenv("HALO2_PORT_ROOT") && !chdir(getenv("HALO2_PORT_ROOT")));
	vkGetPhysicalDeviceProperties = cache_properties;
	vkCreatePipelineCache = cache_create;
	vkDestroyPipelineCache = port_vk_leave_one;
	vkGetPipelineCacheData = cache_data;
	cache_search("driver file", start_cache, shape_for_list, cache_depth, cache_step);
	cache_search("shape file", append_one, action_count, 5, list_step);
	remove("shapes.bin");
	interrupted_writes();
	cache_growth();
	cache_shapes();
	cache_probe();
	cache_quit();
	return test_done();
}
