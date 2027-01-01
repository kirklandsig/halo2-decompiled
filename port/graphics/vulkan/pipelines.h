/* port/graphics/vulkan/pipelines.h: Finds or makes a pipeline for each draw's shader shape and drawing state.
   Start at port_vk_pixel_pipeline. It looks in the table, takes a pipeline made ahead (shapes_ahead.h)
   or makes one at the draw. While a worker makes the requested pipeline, the draw can use an open shape.
   Its shader reads the texture level settings from the draw's uniform buffer.
   The table also records refusals so a draw can try again later.
   Start at port_vk_pipelines_give_back to see how unused pipelines leave the table.
   Part of graphics_vulkan.c. */

/* ---- pipelines given back ----

   A pipeline keeps the driver's memory: on llvmpipe 2.5 MB of the program's addresses as made,
   about twice that once it has drawn; a card's driver keeps far less. So those no draw has used for
   long go:

   - above the limit, those longest unused, after twenty seconds by default.
     HALO2_PORT_VULKAN_PIPELINES takes the seconds after a comma. After ten
     minutes the age test passes whatever the setting. The game's own passes
     in their own slots get the full ten minutes.
   - within the limit, only where the processor draws, those unused for ten
     minutes except the current level's undrawn ones.

   Both only after thirty presents without it too, so that a run that shows a frame a minute keeps
   its own. One the card may still be drawing with stays until its submission is finished. What is
   given back is made again if a draw comes for it.

   The room (HALO2_PORT_VULKAN_PIPELINES, 0 disables periodic eviction) defaults to 2,048 on a card.
   A level's list, the game's own passes and what the draws of a long game settle have to be there
   together, or a pipeline the level has not drawn with yet may go and have to be made at its first
   draw in the middle of a fight. The default is 240 where the processor draws, with 120 the usual
   limit for a level's list. */
#define PORT_VK_PIPELINES_PROCESSOR 240
#define PORT_VK_PIPELINES_CARD 2048
#define PORT_VK_PIPELINES_SECONDS 20
#define PORT_VK_PIPELINES_OLD 600
#define PORT_VK_PIPELINES_SHOWN 30
static unsigned port_vk_pipeline_seconds = PORT_VK_PIPELINES_SECONDS;
/* drawing table entries removed, pipelines given back undrawn (made ahead), and
   requests to save a shape whose hash was already recorded this run */
static unsigned long port_vk_given_back[3];

static uint64_t port_vk_nanoseconds(void)
{
	struct timespec now;
	PORT_VK_CLOCK(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000000000u + (uint64_t)now.tv_nsec;
}

/* the setting: how many, and after a comma the seconds unused */
static void port_vk_pipeline_room_read(void)
{
	char const *v = getenv("HALO2_PORT_VULKAN_PIPELINES");
	port_vk_pipeline_room = port_vk_processor ? PORT_VK_PIPELINES_PROCESSOR : PORT_VK_PIPELINES_CARD;
	port_vk_pipeline_seconds = PORT_VK_PIPELINES_SECONDS;
	if (v && *v >= '0' && *v <= '9')
	{
		char *end;
		long room = strtol(v, &end, 10);
		port_vk_pipeline_room = room > PORT_VULKAN_PIPELINES ? PORT_VULKAN_PIPELINES : (int)room;
		if (*end == ',')
			port_vk_pipeline_seconds = (unsigned)strtoul(end + 1, NULL, 10);
	}
}

/* the room for pipelines made ahead, or as many as the table has */
static int port_vk_pipelines_most(void)
{
	return port_vk_pipeline_room > 0 ? port_vk_pipeline_room : PORT_VULKAN_PIPELINES;
}

/* What this run has drawn with: each shape, and the levels that drew it.
   When a level comes again those are the surest to be drawn again, and a
   shape that some other level drew is a likelier one than most
   (port_vulkan_level). The file keeps the shapes for later starts */
static int port_vk_open_shape(struct port_shader_key *shape);
static struct port_vk_drawn
{
	struct port_vk_shape_record record;
	uint32_t record_hash, open_shape_hash;
	uint64_t levels;                     /* a bit for each place of port_vk_levels_seen */
} *port_vk_drawn;
static int port_vk_drawn_count, port_vk_drawn_room;
static int port_vk_level_seen = -1;      /* the level that is there: its place in port_vk_levels_seen */

/* Returns a shape's place in port_vk_drawn, and adds a new shape first. Returns -1 without the room or the memory for it */
static int port_vk_drawn_of(struct port_vk_shape_record const *record)
{
	uint32_t const hash = port_vk_key_hash(record, sizeof(*record));
	struct port_vk_shape_record open;
	int i;
	for (i = 0; i < port_vk_drawn_count; i++)
		if (port_vk_drawn[i].record_hash == hash && !memcmp(&port_vk_drawn[i].record, record, sizeof(*record)))
			return i;
	if (i == port_vk_drawn_room)
	{
		int const room = i ? 2 * i : 256;
		void *more = room > PORT_VULKAN_PIPELINES ? NULL : realloc(port_vk_drawn, (size_t)room * sizeof(*port_vk_drawn));
		if (!more)
			return -1;
		port_vk_drawn = more;
		port_vk_drawn_room = room;
	}
	open = *record;
	port_vk_open_shape(&open.shape);
	port_vk_drawn[i].record = *record;
	port_vk_drawn[i].record_hash = hash;
	port_vk_drawn[i].open_shape_hash = port_vk_key_hash(&open, sizeof(open));
	port_vk_drawn[i].levels = 0;
	port_vk_drawn_count++;
	return i;
}

/* Has this run recorded the same open shape hash, whatever the texture level settings? */
static int port_vk_drawn_before(uint32_t open_shape_hash)
{
	int i;
	for (i = 0; i < port_vk_drawn_count; i++)
		if (port_vk_drawn[i].open_shape_hash == open_shape_hash)
			return 1;
	return 0;
}

/* Notes that the table's entry at index is used now: by the submission being
   recorded, in this second and at this present, and by the level that is there.
   Called for a new entry, for one that draws with its open shape's pipeline, and
   at a draw's end (a long draw may lie in several submissions: the last) */
static void port_vk_pipeline_used(int index)
{
	struct port_vulkan_pipeline *entry = &port_vk_pipeline_table[index];
	entry->number = port_vk_submitted + 1;
	entry->second = port_vk_second;
	entry->shown = port_vk_shown;
	if (entry->drawn && port_vk_level_seen >= 0)
		port_vk_drawn[entry->drawn - 1].levels |= (uint64_t)1 << port_vk_level_seen;
}

/* Destroy an unreferenced shader and make its slot available without moving other entries. */
static void port_vk_shader_destroy(int index)
{
	struct port_vulkan_shader *shader = &port_vk_shaders[index];
	if (shader->module)
		vkDestroyShaderModule(port_vk_device, shader->module, NULL);
	memset(shader, 0, sizeof(*shader));
	shader->gone = 1;
	port_vk_shader_hashes[index] = 0;
	port_vk_shaders_gone++;
}

/* Drop one pipeline's reference and release the shader with the last one. */
static void port_vk_shader_leave(int index)
{
	if (--port_vk_shaders[index].pipelines <= 0)
		port_vk_shader_destroy(index);
}

/* Fills a gap with the last entry and its hash. The caller handles the pipeline and shader. */
static void port_vk_pipeline_remove(int index)
{
	port_vk_pipeline_count--;
	port_vk_pipeline_table[index] = port_vk_pipeline_table[port_vk_pipeline_count];
	port_vk_pipeline_hashes[index] = port_vk_pipeline_hashes[port_vk_pipeline_count];
}

/* the refusals forgotten: what the host device had no room for may have
   some now (pipelines were given back, or a level has gone), and a refusal
   names its shader by a place that another shader may have taken */
static void port_vk_refusals_forget(void)
{
	int i;
	for (i = port_vk_pipeline_count; i-- > 0;)
	{
		struct port_vulkan_pipeline const *entry = &port_vk_pipeline_table[i];
		int const shader = entry->key.shader;
		if (entry->made || entry->stands)
			continue;
		port_vk_pipeline_remove(i);
		/* (a shader of this one alone goes too) */
		if (!port_vk_shaders[shader].gone && !port_vk_shaders[shader].pipelines)
			port_vk_shader_destroy(shader);
	}
}

/* Destroys the pipeline made ahead at index on the list of shapes, which no draw
   took. Returns 1 when it was there, else 0 */
static int port_vk_shapes_give(int index)
{
	VkPipeline pipeline = VK_NULL_HANDLE;
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[index].state == PORT_VK_SHAPE_MADE)
	{
		pipeline = port_vk_shapes[index].pipeline;
		port_vk_shapes[index].pipeline = VK_NULL_HANDLE;
		port_vk_shapes[index].state = PORT_VK_SHAPE_GONE;
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	if (pipeline)
		vkDestroyPipeline(port_vk_device, pipeline, NULL);
	return pipeline != VK_NULL_HANDLE;
}

/* the memory of what was destroyed back to the system: the C library of
   Linux keeps it for the threads that allocated it (a driver on the
   processor does so in every thread that makes pipelines) */
static void port_vk_memory_back(void)
{
#if !defined(_WIN32) && !defined(PORT_APP)
	extern int malloc_trim(size_t);
	if (port_vk_processor)
		malloc_trim(0);
#endif
}

/* Counts a present, which came in this second of the clock. It also notes the
   number of draws so far, for the last seconds and for the last two presents that
   had any. The kept textures' ages are counted by these (port_vk_texture_over) */
static void port_vk_present_counted(uint64_t second)
{
	if (second != port_vk_second)
	{
		memmove(port_vk_draws_second + 1, port_vk_draws_second, PORT_VK_TEXTURE_SECONDS * sizeof(port_vk_draws_second[0]));
		port_vk_draws_second[0] = port_vk_draw_now;
	}
	port_vk_second = second;
	port_vk_shown++;
	if (port_vk_draw_now != port_vk_draws_shown[1])
	{
		port_vk_draws_shown[0] = port_vk_draws_shown[1];
		port_vk_draws_shown[1] = port_vk_draw_now;
	}
}

/* how many pipeline entries there are: drawn with or using an open one,
   and those made ahead of a draw */
static int port_vk_pipelines_held(void)
{
	int i, held = port_vk_drawing_pipelines();
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
	{
		if (port_vk_shapes[i].state != PORT_VK_SHAPE_MADE)
			continue;
		held++;
		/* One that a draw asked for is as old as its pipeline, not as the
		   asking. On a busy computer the thread may come to it more than
		   PORT_VK_PIPELINES_SHOWN presents later. By the asking it would be
		   given back before the draw's next frame could take it. This also
		   applies to a level's own shapes when a draw requests them. */
		if (port_vk_shapes[i].asked)
		{
			port_vk_shapes[i].asked = 0;
			port_vk_shapes[i].second = port_vk_second;
			port_vk_shapes[i].shown = port_vk_shown;
		}
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return held;
}

/* Returns the index of the oldest candidate for removal, or -1 if none
   qualifies. The caller checks whether it has been unused long enough.
   When *ahead is 0, the index is in port_vk_pipeline_table. When *ahead
   is 1, it is in port_vk_shapes and no draw has taken the pipeline yet.
   *second gives the second from which the entry ages.
   A pipeline made ahead at a draw's request starts aging when
   port_vk_pipelines_held first counts it after it is ready.

   Break ties by removing unused pipelines made ahead first, starting with
   the least likely to be drawn. A level's pipelines all start with the same
   time, and a pipeline used once is the most likely to be used again.

   roomy means all the pipelines fit. In that case only the processor's
   driver holds enough memory per pipeline to warrant removal. Keep unused
   pipelines made ahead for the current level because later rooms need them. */
static int port_vk_pipelines_oldest(int roomy, int *ahead, uint64_t *second)
{
	uint64_t oldest = ~(uint64_t)0;
	int i, at = -1;
	*ahead = 0;
	for (i = 0; !(roomy && !port_vk_processor) && i < port_vk_pipeline_count; i++)
	{
		struct port_vulkan_pipeline const *entry = &port_vk_pipeline_table[i];
		if ((entry->made || entry->stands) && entry->number <= port_vk_finished &&
			entry->shown + PORT_VK_PIPELINES_SHOWN <= port_vk_shown && entry->second < oldest)
		{
			oldest = entry->second;
			at = i;
		}
	}
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
		/* (one asked for and made since the count is as new) */
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE && !port_vk_shapes[i].asked &&
			!(roomy && (port_vk_shapes[i].level || !port_vk_processor)) &&
			port_vk_shapes[i].shown + PORT_VK_PIPELINES_SHOWN <= port_vk_shown &&
			(port_vk_shapes[i].second < oldest || (port_vk_shapes[i].second == oldest &&
			(!*ahead || port_vk_shapes[i].turn > port_vk_shapes[at].turn))) &&
			/* Some of the game's own passes may first be drawn minutes
			   into a level. Keep their slots for at least ten minutes. */
			!(i >= port_vk_shapes_filed && i < port_vk_shapes_listed &&
			port_vk_shapes[i].second + PORT_VK_PIPELINES_OLD > port_vk_second))
		{
			oldest = port_vk_shapes[i].second;
			at = i;
			*ahead = 1;
		}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	*second = oldest;
	return at;
}

/* Removes a drawing table entry and releases its reference to its shader.
   An entry that uses an open pipeline has no pipeline of its own to destroy.
   The last entry in the table takes its place. */
static void port_vk_pipeline_give(int index)
{
	vkDestroyPipeline(port_vk_device, port_vk_pipeline_table[index].pipeline, NULL);
	port_vk_shader_leave(port_vk_pipeline_table[index].key.shader);
	port_vk_pipeline_remove(index);
}

/* Counts a present and, at every sixteenth, gives back the pipelines that are too
   many or too old, as the head of this file says (the backend's lock held) */
static void port_vk_pipelines_give_back(void)
{
	int held, given = 0;
	port_vk_present_counted(port_vk_nanoseconds() / 1000000000u);
	if (port_vk_shown % 16 || !port_vk_pipeline_table || port_vk_pipeline_room <= 0)
		return;
	port_vk_finished_look();
	held = port_vk_pipelines_held();
	for (;;)
	{
		int ahead;
		uint64_t oldest;
		int const at = port_vk_pipelines_oldest(held <= port_vk_pipeline_room, &ahead, &oldest);
		if (at < 0 || !(oldest + PORT_VK_PIPELINES_OLD <= port_vk_second ||
			(held > port_vk_pipeline_room && oldest + port_vk_pipeline_seconds <= port_vk_second)))
			break;
		if (!ahead)
			port_vk_pipeline_give(at);
		else if (!port_vk_shapes_give(at))
			continue;
		port_vk_given_back[ahead]++;
		given++;
		held--;
	}
	if (given)
	{
		/* (a new pipeline may get the handle of one that went:
		   port_vulkan_state_stale) */
		port_vk_kept_state.pipeline_set = 0;
		port_vk_refusals_forget();
		port_vk_memory_back();
	}
}

/* Frees textures that no draw has read lately and releases empty memory blocks.
   The window's watch calls this through port_vulkan_room when the driver
   cannot allocate memory. Returns nonzero if anything was freed. */
static int port_vk_room_make(void)
{
	int any = 0;
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state > 0)
	{
		any = port_vk_textures_release(0);
		port_vk_memory_back();
	}
	pthread_mutex_unlock(&port_vulkan_lock);
	return any;
}

/* whether the state kept as sent last (port_vk_kept_state) names a pipeline that is gone, whose
   handle a new one may get: never, for the tests. A draw would not show it alone: a command buffer
   that is begun forgets the state too, and one still open uses no pipeline given back */
int port_vulkan_state_stale(void)
{
	int i, stale;
	pthread_mutex_lock(&port_vulkan_lock);
	stale = port_vk_kept_state.pipeline_set;
	for (i = 0; stale && i < port_vk_pipeline_count; i++)
		if (port_vk_pipeline_table[i].made && port_vk_pipeline_table[i].pipeline == port_vk_kept_state.pipeline)
			stale = 0;
	pthread_mutex_unlock(&port_vulkan_lock);
	return stale;
}

/* how many shapes made for the level, none of them drawn yet, are there
   though a likelier one was given back: 0, for the tests */
int port_vulkan_out_of_turn(void)
{
	int i, there = 0;
	unsigned gone = ~0u;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_GONE && port_vk_shapes[i].turn < gone)
			gone = port_vk_shapes[i].turn;
	for (i = port_vk_shapes_listed; i < port_vk_shapes_count; i++)
		there += port_vk_shapes[i].state == PORT_VK_SHAPE_MADE && port_vk_shapes[i].turn > gone;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return there;
}

void port_vulkan_pipeline_counts(unsigned long counts[5])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_given_back, sizeof(port_vk_given_back));
	counts[3] = counts[4] = 0;
	for (i = 0; i < port_vk_pipeline_count; i++)
		counts[3] += port_vk_pipeline_table[i].made != 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	for (i = 0; i < port_vk_shapes_count; i++)
		counts[4] += port_vk_shapes[i].state == PORT_VK_SHAPE_MADE;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* Asks to record a shape in the file when a draw first gets its pipeline or uses
   its open form while waiting for it. Counts a previously stored hash as a rebuild and skips the write. */
static void port_vk_shapes_add(struct port_vk_shape_record const *record)
{
	static uint32_t added[PORT_VULKAN_PIPELINES];
	static int count;
	uint32_t hash = port_vk_key_hash(record, sizeof(*record));
	int i;
	for (i = 0; i < count && added[i] != hash; i++)
	{
	}
	if (i < count)
	{
		port_vk_given_back[2]++;
		return;
	}
	if (count < PORT_VULKAN_PIPELINES)
		added[count++] = hash;
	port_shapes_add(record);
}

/* Opens the texture level settings of each stage with PORT_FIXED_SET.
   Returns 1 if any stage has that bit, even if its settings are already open.

   A shape's key settles how each stage's levels of detail are read, for a
   shorter shader: whether there is one level alone, a bias, a filter between
   two. That changes while a level is played, as the game draws a bitmap from
   its smallest level alone until it has read the whole from the disk. So one
   material comes in several shapes, more than can be told ahead. An open shape
   leaves those numbers open (PORT_FIXED_LEVELS_OPEN): its shader takes them
   from the uniform buffer, where every draw has them, and the pixels are the
   same. A level's list can have both forms, and a draw uses the open one
   until a thread has made its own */
static int port_vk_open_shape(struct port_shader_key *shape)
{
	int stage, open = 0;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
		if (shape->fixed[stage] & PORT_FIXED_SET)
		{
			shape->fixed[stage] = (shape->fixed[stage] & ~PORT_FIXED_LEVELS) | PORT_FIXED_LEVELS_OPEN;
			open = 1;
		}
	return open;
}

/* Returns 1 if the table entry matches the requested pipeline key.
   An entry can match even if the driver refused to make its pipeline.
   port_vk_find passes a struct port_vulkan_pipeline_key as key. */
PORT_VK_INLINE int port_vk_pipeline_matches(int index, void const *key, uint32_t hash)
{
	return port_vk_same_hash(port_vk_pipeline_hashes[index], hash) &&
		!memcmp(&port_vk_pipeline_table[index].key, key, sizeof(port_vk_pipeline_table[index].key));
}

/* Returns a pipeline's place in the table, or -1 if it has none. hash is the key's (port_vk_key_hash). */
static int port_vk_pipeline_find(struct port_vulkan_pipeline_key const *key, uint32_t hash)
{
	static unsigned short hints[PORT_VK_HINTS];
	port_vk_lookups[0]++;
	return port_vk_find(port_vk_pipeline_matches, key, hash, hints, port_vk_pipeline_count);
}

/* a new entry of the table, its pipeline not made; -1 when it is full */
static int port_vk_pipeline_entry(struct port_vulkan_pipeline_key const *key, uint32_t hash)
{
	int i = port_vk_pipeline_count;
	if (i == PORT_VULKAN_PIPELINES)
		return -1;
	port_vk_pipeline_count++;
	port_vk_pipeline_hashes[i] = hash;
	memset(&port_vk_pipeline_table[i], 0, sizeof(port_vk_pipeline_table[i]));
	port_vk_pipeline_table[i].key = *key;
	port_vk_pipeline_used(i);
	return i;
}

/* Returns the table index of the record's open pipeline, or -1 if unavailable.
   Reuses a pipeline already in the table or takes one made ahead.
   If a worker is making it, the draw waits for the worker only after it
   gets slots in the shader and pipeline tables. */
static int port_vk_pipeline_open(struct port_vk_shape_record const *record)
{
	struct port_vk_shape_record open = *record;
	struct port_vulkan_pipeline_key key = record->pipeline;
	int i, state, had_shader;
	if (!(port_vk_level_now.levels || port_vk_own_done) || !port_vk_open_shape(&open.shape))
		return -1;
	key.shader = port_vk_shader_find(&open.shape, port_vk_key_hash(&open.shape, sizeof(open.shape)));
	had_shader = key.shader >= 0;
	i = had_shader ? port_vk_pipeline_find(&key, port_vk_key_hash(&key, sizeof(key))) : -1;
	if (i >= 0)
		return port_vk_pipeline_table[i].made ? i : -1;
	state = port_vk_shapes_state(port_vk_shapes_find(&open));
	if (state != PORT_VK_SHAPE_MADE && state != PORT_VK_SHAPE_IN_HAND)
		return -1;
	key.shader = port_vk_shader_of(&open.shape);
	if (key.shader < 0)
		return -1;
	i = port_vk_pipeline_entry(&key, port_vk_key_hash(&key, sizeof(key)));
	if (i < 0)
		return -1;
	port_vk_pipeline_table[i].made = port_vk_shapes_take(&open, &port_vk_pipeline_table[i].pipeline);
	if (!port_vk_pipeline_table[i].made)
	{
		/* On a wait timeout, the worker still owns the shape. Drop the unused entry
		   so a later draw can claim it and a direct draw does not see a refusal. */
		if (port_vk_shapes_state(port_vk_shapes_find(&open)) != PORT_VK_SHAPE_GONE)
		{
			port_vk_pipeline_remove(i);
			if (!had_shader && !port_vk_shaders[key.shader].pipelines)
				port_vk_shader_destroy(key.shader);
		}
		return -1;
	}
	port_vk_shaders[key.shader].pipelines++;
	port_vk_pixel_count[PORT_VKP_PIPELINES]++;
	return i;
}

/* one the host device refused (short of memory, perhaps) is asked for again
   after so many seconds, and given up after so many times
   (port_vk_refusals_forget has the other occasions) */
#define PORT_VK_REFUSED_REST 30
#define PORT_VK_REFUSED_MOST 4

/* Builds a shape record independent of the shader's current slot in the table. */
PORT_VK_INLINE void port_vk_pipeline_record(struct port_vulkan_pipeline_key const *key,
	struct port_vk_shape_record *record)
{
	memset(record, 0, sizeof(*record));
	record->shape = port_vk_shaders[key->shader].key;
	record->pipeline = *key;
	record->pipeline.shader = 0;
}

/* the pipeline for a draw whose own the host device refused: its open
   shape's where that is there, which draws the same pixels. Without it the
   draw would be the software path's, which may move the target and the
   depth buffer to the processor's memory and back */
static VkPipeline port_vk_pixel_pipeline_refused(struct port_vulkan_pipeline_key const *key)
{
	struct port_vk_shape_record record;
	int open;
	port_vk_pipeline_record(key, &record);
	open = port_vk_pipeline_open(&record);
	if (open < 0)
		return VK_NULL_HANDLE;
	port_vk_pipeline_last = open;
	return port_vk_pipeline_table[open].pipeline;
}

/* Checks whether HALO2_PORT_SHAPES_WHY enables logging of pipelines a draw tries to make itself.
   The log gives the time taken and whether the shape is listed. For an unlisted shape it shows
   the first differences from the nearest record by field, word index and the two values. */
static int port_vk_why_wanted(void)
{
	static int wanted = -1;
	if (wanted < 0)
	{
		char const *v = getenv("HALO2_PORT_SHAPES_WHY");
		wanted = v && v[0] == '1' && !v[1];
	}
	return wanted;
}

/* the parts of a shape and of a pipeline's key by their names, for that log. The two checks below hold only while every
   part is in its list */
#define PORT_VK_WHY_SHAPE(X) \
	X(program) X(fog) X(depth) X(alpha_function) X(modes) X(reads) X(dot_mappings) X(input_textures) X(combiners) \
	X(stage_rgb_in) X(stage_rgb_out) X(stage_alpha_in) X(stage_alpha_out) X(final_abcd) X(final_efg) \
	X(shadow_functions) X(blend) X(blend_source) X(blend_destination) X(blend_operation) X(depth_read) X(first_lane) \
	X(stipple) X(fixed) X(kill) X(signs) X(light) X(stencils)
#define PORT_VK_WHY_PIPELINE(X) \
	X(shader) X(pass) X(write) X(blend) X(source) X(destination) X(operation) X(depth_test) X(depth_write) \
	X(depth_compare) X(stencil) X(stencil_compare) X(stencil_fail) X(stencil_depth_fail) X(stencil_pass)
#define PORT_VK_WHY_SHAPE_SIZE(name) + sizeof(((struct port_shader_key *)0)->name)
#define PORT_VK_WHY_PIPELINE_SIZE(name) + sizeof(((struct port_vulkan_pipeline_key *)0)->name)
_Static_assert(0 PORT_VK_WHY_SHAPE(PORT_VK_WHY_SHAPE_SIZE) == sizeof(struct port_shader_key),
	"a part of a shape has no name for the log");
_Static_assert(0 PORT_VK_WHY_PIPELINE(PORT_VK_WHY_PIPELINE_SIZE) == sizeof(struct port_vulkan_pipeline_key),
	"a part of a pipeline's key has no name for the log");
#define PORT_VK_WHY_SHAPE_NAME(name) { offsetof(struct port_vk_shape_record, shape.name), #name },
#define PORT_VK_WHY_PIPELINE_NAME(name) { offsetof(struct port_vk_shape_record, pipeline.name), #name },
static struct { size_t at; char const *name; } const port_vk_why_fields[] = {
	PORT_VK_WHY_SHAPE(PORT_VK_WHY_SHAPE_NAME) PORT_VK_WHY_PIPELINE(PORT_VK_WHY_PIPELINE_NAME) };
enum { PORT_VK_WHY_FIELDS = sizeof(port_vk_why_fields) / sizeof(port_vk_why_fields[0]) };

/* Logs a pipeline that a draw had to make: its time, and its place on the list or how it differs from the nearest
   there. */
static void port_vk_why_compiled(struct port_vk_shape_record const *record, int listed, int state, uint64_t ns)
{
	size_t const words = sizeof(*record) / 4;
	int i, nearest = -1, fewest = 0, printed = 0;
	size_t w, f;
	uint32_t a, b;
	fprintf(stderr, "shape at a draw: %lu ms, program %08lx, ", (unsigned long)(ns / 1000000u),
		(unsigned long)port_vk_key_hash(&record->shape, sizeof(record->shape)));
	if (listed >= 0)
	{
		fprintf(stderr, "on the list (%s, %s, turn %08x)\n",
			state == PORT_VK_SHAPE_WAITS ? "not begun" : state == PORT_VK_SHAPE_GONE ? "given back or taken before" :
			state == PORT_VK_SHAPE_REFUSED ? "refused" : "in a thread's hand", port_vk_shapes[listed].level ?
			"the level's" : "not the level's", port_vk_shapes[listed].turn);
		return;
	}
	/* the nearest on the list: the fewest words that differ (only the drawing thread changes the records) */
	for (i = 0; i < port_vk_shapes_count; i++)
	{
		int differ = 0;
		for (w = 0; w < words; w++)
		{
			memcpy(&a, (char const *)record + 4 * w, 4);
			memcpy(&b, (char const *)port_vk_shapes[i].record + 4 * w, 4);
			differ += a != b;
		}
		if (nearest < 0 || differ < fewest)
		{
			nearest = i;
			fewest = differ;
		}
	}
	{
		struct port_vk_shape_record open = *record;
		int at = port_vk_open_shape(&open.shape) ? port_vk_shapes_find(&open) : -1;
		int const open_state = port_vk_shapes_state(at);
		fprintf(stderr, "open form %s, ", at < 0 ? "not listed" : open_state == PORT_VK_SHAPE_WAITS ? "not begun" :
			open_state == PORT_VK_SHAPE_IN_HAND ? "in a thread's hand" : open_state == PORT_VK_SHAPE_MADE ? "made" : "gone");
	}
	/* the first twelve of those words, each by the last field that begins at or before it */
	fprintf(stderr, "not on the list of %d; the nearest differs in %d words:", port_vk_shapes_count, fewest);
	for (w = 0; nearest >= 0 && w < words && printed < 12; w++)
	{
		memcpy(&a, (char const *)record + 4 * w, 4);
		memcpy(&b, (char const *)port_vk_shapes[nearest].record + 4 * w, 4);
		if (a == b)
			continue;
		for (f = PORT_VK_WHY_FIELDS - 1; f > 0 && port_vk_why_fields[f].at > 4 * w; f--)
		{
		}
		fprintf(stderr, " %s[%u] %08x/%08x", port_vk_why_fields[f].name,
			(unsigned)((4 * w - port_vk_why_fields[f].at) / 4), a, b);
		printed++;
	}
	fprintf(stderr, "\n");
}

/* Gives ENTRY the draw's own pipeline: the one a thread made for RECORD, waited for if the thread has it in hand, else
   made here. LISTED and STATE are the record's place on the list and how far it is there. */
static void port_vk_pipeline_make(struct port_vulkan_pipeline *entry, struct port_vulkan_pipeline_key const *key,
	struct port_vk_shape_record const *record, int listed, int state)
{
	VkShaderModule module;
	uint64_t before;
	if (state == PORT_VK_SHAPE_IN_HAND)
		port_slow_count(PORT_SLOW_SHADERS_IN_HAND, 1);
	entry->made = port_vk_shapes_take(record, &entry->pipeline);
	if (entry->made)
		return;
	before = port_vk_why_wanted() ? port_vk_nanoseconds() : 0;
	port_slow_count(PORT_SLOW_SHADERS, 1);
	module = port_vk_shader_module(&port_vk_shaders[key->shader]);
	entry->made = module && port_vk_make_key_pipeline(module, &record->shape, key, &entry->pipeline);
	if (port_vk_why_wanted())
		port_vk_why_compiled(record, listed, state, port_vk_nanoseconds() - before);
	port_vk_shapes_counts[4]++;
	port_vk_level_now.own++;
	if (!entry->made)
	{
		entry->refused++;
		entry->second = port_vk_second;
	}
}

/* Takes the entry's first shader reference and records the shape for this run and the next. */
PORT_VK_INLINE void port_vk_pipeline_reference(struct port_vulkan_pipeline *entry,
	struct port_vk_shape_record const *record)
{
	port_vk_shaders[entry->key.shader].pipelines++;
	port_vk_shapes_add(record);
	entry->drawn = port_vk_drawn_of(record) + 1;
}

/* Finds or makes the pipeline for this draw. The open shape can stand in while a worker makes
   the requested pipeline or if the driver refuses it. port_vk_pipeline_last identifies the pipeline
   returned. Returns VK_NULL_HANDLE if a new entry cannot fit or neither pipeline is available. */
static VkPipeline port_vk_pixel_pipeline(struct port_vulkan_pipeline_key const *key)
{
	struct port_vk_shape_record record;
	struct port_vulkan_pipeline *entry;
	uint32_t hash = port_vk_key_hash(key, sizeof(*key));
	int i = port_vk_pipeline_find(key, hash), listed, state, open, stood;
	if (i >= 0 && !port_vk_pipeline_table[i].stands && (port_vk_pipeline_table[i].made ||
		port_vk_pipeline_table[i].refused >= PORT_VK_REFUSED_MOST ||
		port_vk_pipeline_table[i].second + PORT_VK_REFUSED_REST > port_vk_second))
	{
		port_vk_pipeline_last = i;
		return port_vk_pipeline_table[i].made ? port_vk_pipeline_table[i].pipeline : port_vk_pixel_pipeline_refused(key);
	}
	if (i < 0)
		i = port_vk_pipeline_entry(key, hash);
	if (i < 0)
		return VK_NULL_HANDLE;
	entry = &port_vk_pipeline_table[i];
	stood = entry->stands;
	/* Time spent finding a pipeline, waiting for a worker or making it here. */
	port_time_enter(PORT_TIME_PIPELINE);
	port_vk_pipeline_record(key, &record);
	listed = port_vk_shapes_find(&record);
	state = port_vk_shapes_state(listed);
	/* Use the open pipeline while a worker makes the draw's own pipeline.
	   Ask again if a level change removes the shape from the list or its pipeline is given
	   back before the draw takes it. If this entry already uses the open pipeline and the
	   driver refuses the worker's request, the draw tries to make its own pipeline here. */
	if (state != PORT_VK_SHAPE_MADE && !(stood && state == PORT_VK_SHAPE_REFUSED) &&
		(open = port_vk_pipeline_open(&record)) >= 0 &&
		((stood && state < PORT_VK_SHAPE_GONE) || port_vk_shapes_ask(&record, listed)))
	{
		if (!stood)
		{
			entry->stands = 1;
			port_vk_pipeline_reference(entry, &record);
			port_vk_level_now.stood++;
		}
		port_vk_pipeline_used(i);
		port_time_leave();
		port_vk_pipeline_last = open;
		return port_vk_pipeline_table[open].pipeline;
	}
	port_vk_pipeline_last = i;
	entry->stands = 0;
	port_vk_pipeline_make(entry, key, &record, listed, state);
	/* An entry using the open pipeline already holds a reference to its
	   own shader. Keep that reference on success and drop it on failure.
	   The refusal entry still needs the shader until port_vk_refusals_forget. */
	if (entry->made && !stood)
		port_vk_pipeline_reference(entry, &record);
	else if (!entry->made && stood)
		port_vk_shaders[key->shader].pipelines--;
	port_time_leave();
	port_vk_pixel_count[entry->made ? PORT_VKP_PIPELINES : PORT_VKP_PIPELINES_REFUSED]++;
	return entry->made ? entry->pipeline : port_vk_pixel_pipeline_refused(key);
}
