/* port/graphics/vulkan/level_shapes.h prepares pipelines for the game's own
   passes and the materials of each level. Work can continue past its first frame.
   Start at port_vulkan_level. port_vk_own_begin starts the game's own passes.
   port_vk_level_begin starts a new level's list. port_vk_level_list chooses
   the order, and port_vk_level_wait limits how long the game waits.
   shapes_ahead.h holds the list and runs the threads that make the pipelines.
   Part of graphics_vulkan.c.

   Shapes that earlier runs drew with come from the file. For each level,
   the game has loaded every material by the time it
   draws the first frame, and graphics_level.c goes through them: for each
   different pass of a material it sets the device's states as the game would.
   Here the keys of the shape and of the pipeline are made from those states, as at
   a draw (port_vk_pass_record), but open (port_vk_open_shape) unless marked one_level.
   An open shape's shader reads texture level settings from each draw. A settled one has them
   fixed in its code. Nobody can tell ahead how many texture levels a bitmap has at its first draw.
   The threads give the level's list priority over the rest of the file.
   The game's wait behind the loading screen counts from before the list is
   built. HALO2_PORT_LEVEL_SHAPES sets the budget in seconds (default 4).
   Zero disables the level's list. What is left when the wait ends can be made
   beside the game or by the first draw. After a film the menus skip this wait.
   Their title is black for three seconds then, and the threads can work during those.

   HALO2_PORT_LEVEL_SHAPES_MOST sets the allowance. It defaults to
   PORT_VK_LEVEL_ROOM on a graphics card and 120 where the host device is the
   processor itself, whose pipelines cost 2.5 MB each (port_vk_pipelines_give_back).
   Some shapes, including the game's own passes already listed separately,
   do not count toward it (port_vk_level_counted).

   A host device whose driver makes a pipeline's code when the pipeline is made
   has that code ready as soon as the build finishes. llvmpipe puts its code off to a pipeline's first
   draw (0.4 to 0.6 s a shape on a busy computer, once for each computer, as it
   keeps that code on the disk), which this does not reach.

   Why not more than 120 there: counted over four levels on first starts, 36
   passes past the first 120 were wanted at a draw. To have 30 of them ready
   takes 320 a level, 200 more pipelines and 500 MB of a 32-bit program's
   addresses, for draws that wait 30 ms each; a second wave made beside the game
   comes too late for a third of them. The next start keeps up to
   PORT_VK_SHAPES_ROOM distinct shapes from the file, newest runs first. */
#define PORT_VK_LEVEL_SECONDS 4.0
#define PORT_VK_LEVEL_PROCESSOR 120
static double port_vk_level_seconds = -1.0;
static int port_vk_level_most = -1;      /* of a level's shapes, the likeliest so many */
static int port_vk_level_done;           /* preparation has begun for this level on this device */
static int port_vk_level_knew;           /* of the file's shapes, those listed with the level's */
static int port_vk_level_extra;          /* of the shapes put on the list, those that do not count toward the most */
static int port_vk_level_limit;          /* the most now: port_vk_level_most, or fewer when the menus come again */

/* the shape and the pipeline of a pass whose states are set, as at a draw;
   0 where the software path has it */
static int port_vk_pass_record(struct port_level_pass const *pass, struct port_vk_shape_record *out)
{
	struct port_pixel_state pixel;
	struct port_vk_shape_record record;
	DWORD mask = D3D__RenderState[D3DRS_COLORWRITEENABLE];
	/* The render state selects channels by the low bit of each byte. Draws supply whole byte masks. */
	VkFlags write = port_vk_color_writes(mask & 0x01010101u);
	int depth_only, stage, stencils;
	if (!port_pixel_begin_ahead(&pixel))
		return 0;
	depth_only = write == 0 && (pixel.depth || pixel.stencil);
	/* For a blue-only write that qualifies, assume a depth buffer under the target. */
	stencils = port_vk_writes_stencils(&pixel, write);
	if (depth_only)
		port_vk_reduce(&pixel);
	port_vk_key_of(&pixel, !depth_only, &record.shape);
	/* In the lighter way 1 asks the shader for a depth fraction. A draw with its depth on w needs that where the
	   depth buffer has no floats, as such a buffer never holds the depth on w (as port_vk_draw_depth finds it) */
	if (port_vk_light && !port_vk_depth_float && pixel.depth == PORT_VK_DEPTH_W)
		record.shape.depth = 1;
	record.shape.stipple = pass->stipple != 0;
	record.shape.stencils = stencils;
	for (stage = 0; stage < PORT_TEXTURE_STAGES; stage++)
	{
		struct port_sampler const *s = &pixel.samplers[stage];
		DWORD mode = record.shape.modes[stage], bytes = 0;
		int by_hand;
		float divisors[4];
		if (!(record.shape.reads & (1u << stage)) || !port_pixel_mode_reads(mode))
			continue;
		if (s->format == PORT_SHADOW_FORMAT && !record.shape.shadow_functions[stage])
			return 0;                    /* the software path's */
		if (s->format != PORT_SHADOW_FORMAT)
			bytes = pass->surfaces & 1u << stage ? 4 : port_vk_texel_encoding(s, divisors);
		by_hand = port_vk_light && port_vk_light_by_hand(s, (pass->surfaces & 1u << stage) != 0,
			bytes == PORT_VK_FLOAT_TEXEL, stencils);
		if (by_hand && (s->cube || s->volume))
			return 0;
		record.shape.fixed[stage] = port_vk_fixed_of(s, mode, record.shape.shadow_functions[stage] != 0, bytes == 4,
			bytes == PORT_VK_FOURS ? divisors : NULL, by_hand);
		if (bytes == 4 && (!port_vk_light || (pass->surfaces & 1u << stage)))
			record.shape.signs |= (DWORD)(s->signs & 15) << 4 * stage;
	}
	if (!pass->one_level)
		port_vk_open_shape(&record.shape);
	port_vk_states_of(&pixel, port_vk_pass_kind(stencils, depth_only, pixel.depth || pixel.stencil), write,
		port_vk_light && port_vk_depth_float && pixel.depth == PORT_VK_DEPTH_W, &record.pipeline);
	*out = record;
	return 1;
}

/* whether the pipeline table has the record already, even with another pipeline
   standing in; one that is there counts as used from here on */
static int port_vk_pass_there(struct port_vk_shape_record const *record)
{
	uint32_t const hash = port_vk_key_hash(&record->shape, sizeof(record->shape));
	int i;
	for (i = 0; i < port_vk_pipeline_count; i++)
	{
		int const shader = port_vk_pipeline_table[i].key.shader;
		if (port_vk_shader_hashes[shader] == hash && !memcmp(&port_vk_shaders[shader].key, &record->shape, sizeof(record->shape)))
		{
			struct port_vulkan_pipeline_key key = port_vk_pipeline_table[i].key;
			key.shader = 0;
			if (!memcmp(&key, &record->pipeline, sizeof(key)))
			{
				/* (else what a level may draw with could go moments after the
				   level came, as unused for long) */
				port_vk_pipeline_table[i].second = port_vk_second;
				port_vk_pipeline_table[i].shown = port_vk_shown;
				return 1;
			}
		}
	}
	return 0;
}

/* Schedules one of the game's own passes if it still needs a pipeline.
   Returns 1 to continue through the passes, even when it skips this one.
   Returns 0 to stop when there is no room left.
   The threads build these pipelines while the game runs, before the remaining
   passes from the file. A pass already in the file keeps its entry and gets
   the game's priority, even if it fell outside the file's initial allowance. */
static int port_vk_own_pass(struct port_level_pass const *pass, void *unused)
{
	struct port_vk_shape_record record;
	int i = port_vk_shapes_count, own = i - port_vk_shapes_filed, filed;
	unsigned const turn = PORT_VK_SHAPES_LATER - PORT_VK_OWN_ROOM + (unsigned)port_vk_own_turn;
	(void)unused;
	if (own == PORT_VK_OWN_ROOM || port_vk_shapes_first + port_vk_own_turn >= port_vk_pipelines_most())
		return 0;
	if (!port_vk_pass_record(pass, &record) || port_vk_pass_there(&record))
		return 1;
	filed = port_vk_shapes_find(&record);
	/* (one that both the menus and the levels draw comes twice and is counted
	   once, or the last passes would have no place) */
	if (filed >= port_vk_shapes_filed || (filed >= 0 && port_vk_shapes[filed].turn < PORT_VK_SHAPES_LATER))
		return 1;
	port_vk_own_turn++;
	if (filed >= 0)
	{
		pthread_mutex_lock(&port_vk_shapes_lock);
		if (port_vk_shapes[filed].state == PORT_VK_SHAPE_GONE)
			port_vk_shapes_once_more(filed);
		port_vk_shapes[filed].turn = turn;
		pthread_mutex_unlock(&port_vk_shapes_lock);
		return 1;
	}
	port_vk_own_records[own] = record;
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_set(i, &port_vk_own_records[own], port_vk_key_hash(&record, sizeof(record)), turn, PORT_VK_SHAPE_WAITS,
		VK_NULL_HANDLE);
	port_vk_shapes_count = port_vk_shapes_listed = i + 1;
	port_vk_own_counts[0]++;
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

/* Reads the shader settings and tries to reserve records for level passes and later draw requests. */
static void port_vk_level_prepare(void)
{
	if (port_vk_fixed_state < 0)
		port_vk_fixed_state_read();
	if (!port_vk_level_records)
		port_vk_level_records = malloc((PORT_VK_LEVEL_ROOM + PORT_VK_ASKED_ROOM) * sizeof(*port_vk_level_records));
}

/* Starts work on the game's own passes at or below the chosen rank.
   The first eligible clear with a depth buffer can start this once per device.
   The caller holds the backend's lock. HALO2_PORT_SHAPES_WAIT=1 makes
   the caller wait for the list. */
static void port_vk_own_begin(void)
{
	char const *wait = getenv("HALO2_PORT_SHAPES_WAIT");
	int const rank = port_vk_own_rank_read();
	if (port_vk_own_done || port_vk_shapes_count != port_vk_shapes_listed || !port_shapes_wanted())
		return;
	port_vk_own_done = 1;
	port_vk_own_rank = rank;
	if (rank < 0)
		return;
	port_vk_level_prepare();
	/* (the menus' first: they are drawn first) */
	port_own_passes(PORT_OWN_MENUS, rank, port_vk_own_pass, NULL);
	port_own_passes(PORT_OWN_LEVELS, rank, port_vk_own_pass, NULL);
	if (!port_vk_own_turn || !port_vk_shapes_start(1))
		return;
#ifdef __APPLE__
	port_vk_shapes_start_stay();
#endif
	pthread_mutex_lock(&port_vk_shapes_lock);
	pthread_cond_broadcast(&port_vk_shapes_signal);
	while (wait && *wait == '1' && port_vk_shapes_to_come(0))
		pthread_cond_wait(&port_vk_shapes_put_down, &port_vk_shapes_lock);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* How many threads build a level's shapes. They can start work while
   the game's thread still adds shapes to the list. The backend asks for one fewer
   thread than there are processors, at least one and at most eight. The sound
   goes on meanwhile. */
static int port_vk_level_threads;
static int port_vk_level_hurry(void)
{
	int const processors = (int)port_raster_processors();
	if (!port_vk_level_threads)
		port_vk_level_threads = port_vk_shapes_start(processors < 3 ? 1 : processors - 1);
	return port_vk_level_threads;
}

/* An entry that was on the list before the level: made with the level's from here
   on, and once more where its pipeline was given back. SURE to be drawn, it comes
   before those that are not */
static void port_vk_level_listed(int i, int sure)
{
	pthread_mutex_lock(&port_vk_shapes_lock);
	if (port_vk_shapes[i].state >= PORT_VK_SHAPE_GONE)
		port_vk_shapes_once_more(i);
	port_vk_shapes[i].level = 1;
	port_vk_shapes[i].turn = (sure ? 0 : PORT_VK_LEVEL_LATER) + (unsigned)port_vk_level_now.told++;
	/* (as new: port_vk_pipelines_give_back) */
	port_vk_shapes[i].second = port_vk_second;
	port_vk_shapes[i].shown = port_vk_shown;
	if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE)
		port_vk_level_now.made++;
	pthread_cond_signal(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* Counts new shapes and shapes from the file, excluding those exempt from the level limit. */
static int port_vk_level_counted(void)
{
	return port_vk_shapes_count - port_vk_shapes_listed + port_vk_level_knew - port_vk_level_extra;
}

/* whether the level has as many as it may (what was put on the list past
   the most does not count) */
static int port_vk_level_full(void)
{
	return port_vk_level_counted() >= port_vk_level_limit;
}

/* Appends a new shape to the level's list. Returns 1 on success or 0 if
   there is no room. With sure set, it gets priority over predicted shapes
   that are still waiting, even those earlier in the list. */
static int port_vk_level_append(struct port_vk_shape_record const *record, int sure)
{
	int i = port_vk_shapes_count;
	uint32_t const hash = port_vk_key_hash(record, sizeof(*record));
	VkPipeline there;
	if (!port_vk_level_records || i - port_vk_shapes_listed >= PORT_VK_LEVEL_ROOM)
		return 0;
	there = port_vk_aside_take(record, hash);
	port_vk_level_records[i - port_vk_shapes_listed] = *record;
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_set(i, &port_vk_level_records[i - port_vk_shapes_listed], hash,
		(sure ? 0 : PORT_VK_LEVEL_LATER) + (unsigned)port_vk_level_now.told++,
		there ? PORT_VK_SHAPE_MADE : PORT_VK_SHAPE_WAITS, there);
	port_vk_shapes[i].level = 1;
	port_vk_level_now.made += there != VK_NULL_HANDLE;
	port_vk_shapes_count++;
	pthread_cond_signal(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
	return 1;
}

/* Does the saved shape match this record when its level settings come from the draw? */
static int port_vk_open_matches(int i, struct port_vk_shape_record const *record, uint32_t hash)
{
	struct port_vk_shape_record open;
	if (port_vk_shapes[i].open_shape_hash != hash)
		return 0;
	open = *port_vk_shapes[i].record;
	port_vk_open_shape(&open.shape);
	return !memcmp(&open, record, sizeof(open));
}

/* Puts the file's shapes whose open form is this pass on the level's list, as sure to be drawn.
   What this computer has drawn before is the surest to be drawn. Returns how many matches
   it finds before stopping. With exempt_from_limit set, the level's limit does not stop it. */
static int port_vk_level_known(struct port_vk_shape_record const *record, int exempt_from_limit)
{
	uint32_t const hash = port_vk_key_hash(record, sizeof(*record));
	int i, known = 0;
	for (i = 0; i < port_vk_shapes_filed; i++)
	{
		if (!port_vk_open_matches(i, record, hash))
			continue;
		known++;
		if (port_vk_shapes[i].level || port_vk_pass_there(port_vk_shapes[i].record))
			continue;
		if (!exempt_from_limit && port_vk_level_full())
			break;
		port_vk_level_listed(i, 1);
		port_vk_level_knew++;
		port_vk_level_extra += exempt_from_limit;
	}
	return known;
}

/* Puts one of the game's own passes on the new level's list. A usual pass (rank 0) comes before predictions.
   A less usual pass follows earlier predictions unless a matching form from the file gets priority.
   It reuses an entry from the file or port_vk_own_pass and
   schedules another build if the backend has released the pipeline.
   If the pass had no room on the original list, it can take a place on the
   level's list. Returns 1 to continue even when that list is full. */
static int port_vk_own_again(struct port_level_pass const *pass, void *unused)
{
	struct port_vk_shape_record record;
	int const sure = pass->rank == 0;
	int i;
	(void)unused;
	if (!port_vk_pass_record(pass, &record))
		return 1;
	port_vk_level_known(&record, 0);
	if (port_vk_pass_there(&record))
		return 1;
	i = port_vk_shapes_find(&record);
	if (i < 0)
	{
		if (!port_vk_level_full())
			port_vk_level_append(&record, sure);
	}
	else if (i < port_vk_shapes_listed && !port_vk_shapes[i].level)
	{
		port_vk_own_counts[0] += port_vk_shapes_state(i) >= PORT_VK_SHAPE_GONE && i >= port_vk_shapes_filed;
		port_vk_level_listed(i, sure);
	}
	return 1;
}

/* The level's trail passes, then its material passes, the likeliest
   of those first. Made in one walk through the level. Kept until the
   next one's (some 600, of 250 bytes) */
static struct port_vk_level_told
{
	struct port_vk_shape_record record;
	uint32_t hash;
	int there, drawn;                    /* table entry found, open form's hash seen in a draw */
	int place;                           /* how many before it are not there. From port_vk_level_most
	                                        on it is past the level's allowance: if it was drawn
	                                        before, it may still get a place, which does not
	                                        count toward the most (port_vk_level_extra) */
} *port_vk_level_told;
static int port_vk_level_told_count, port_vk_level_told_room;

/* Records one material pass and its hash for the level's list.
   Returns 1 to continue, even if the software path handles the pass.
   Returns 0 if the list needs more memory and cannot get it. */
static int port_vk_level_pass(struct port_level_pass const *pass, void *unused)
{
	struct port_vk_level_told *told;
	(void)unused;
	if (port_vk_level_told_count == port_vk_level_told_room)
	{
		int const room = port_vk_level_told_room ? 2 * port_vk_level_told_room : 1024;
		void *more = realloc(port_vk_level_told, (size_t)room * sizeof(*port_vk_level_told));
		if (!more)
			return 0;
		port_vk_level_told = more;
		port_vk_level_told_room = room;
	}
	told = &port_vk_level_told[port_vk_level_told_count];
	if (!port_vk_pass_record(pass, &told->record))
		return 1;
	told->hash = port_vk_key_hash(&told->record, sizeof(told->record));
	port_vk_level_told_count++;
	return 1;
}

/* Puts a shape on the level's list or reuses its existing entry. Returns 0 if it cannot fit.
   sure gives it priority over predicted shapes. With exempt_from_limit set, only the
   space available in the list limits insertion. */
static int port_vk_level_put(struct port_vk_shape_record const *record, int sure, int exempt_from_limit)
{
	int const i = port_vk_shapes_find(record);
	if (i >= 0 && port_vk_shapes[i].level)
		return 1;
	if (!exempt_from_limit && port_vk_level_full())
		return 0;
	if (i < 0)
	{
		if (!port_vk_level_append(record, sure))
			return 0;
	}
	else
	{
		port_vk_level_listed(i, sure);
		if (i >= port_vk_shapes_filed)
			return 1;                    /* (the game's own passes have places of their own) */
		port_vk_level_knew++;
	}
	port_vk_level_extra += exempt_from_limit;
	return 1;
}

/* Recognize a returning level by the combined hashes of its passes.
   The game can load different levels at the same address.

   The menus repeatedly draw much the same shapes. Once their visits total
   PORT_VK_LEVEL_STAYED seconds, a limited list gives them what they drew
   before plus up to PORT_VK_LEVEL_BESIDE more shapes. Shapes drawn elsewhere
   come before predictions. In 14 returns, 30 extra shapes covered every
   draw and 20 missed two.

   Other levels can resume in a different place or follow a different
   route. In tests of later sections of four levels, every shorter list
   leaves fewer shapes ready at draw time. The full allowance applies
   on every visit, with previously drawn shapes included beyond that limit. */
#ifndef PORT_VK_LEVEL_BESIDE             /* (a test has fewer passes, and less time) */
#define PORT_VK_LEVEL_BESIDE 30
#define PORT_VK_LEVEL_STAYED 20          /* the seconds the menus were there before their list is a short one */
#endif
#ifndef PORT_VK_LEVELS_SEEN
#define PORT_VK_LEVELS_SEEN 64           /* (a bit each in port_vk_drawn's levels) */
#endif
static struct
{
	uint32_t sum;
	unsigned seconds;                    /* it was there, all times together */
	unsigned long came;                  /* the last time it came, by the count of this run's levels */
} port_vk_levels_seen[PORT_VK_LEVELS_SEEN];
static int port_vk_levels_seen_count;
static uint64_t port_vk_level_since;     /* the second the level that is there came */

/* The level's place among them, a new one's too. With all taken, a new one gets
   the place of the level that came longest ago, including the menus if
   they have been away longest. */
static int port_vk_level_place(uint32_t sum)
{
	int i, k, oldest = 0;
	for (i = 0; i < port_vk_levels_seen_count && port_vk_levels_seen[i].sum != sum; i++)
		if (port_vk_levels_seen[i].came < port_vk_levels_seen[oldest].came)
			oldest = i;
	if (i == port_vk_levels_seen_count)
	{
		if (i < PORT_VK_LEVELS_SEEN)
			port_vk_levels_seen_count++;
		else
			for (i = oldest, k = 0; k < port_vk_drawn_count; k++)
				port_vk_drawn[k].levels &= ~((uint64_t)1 << i);
		port_vk_levels_seen[i].sum = sum;
		port_vk_levels_seen[i].seconds = 0;
	}
	port_vk_levels_seen[i].came = port_vk_level_now.levels;
	return i;
}

/* Returns 1 to build the open form of a pass first when the file has a settled form.
   An open shader reads the texture level settings from each draw. A settled shader
   fixes those settings in its code. Both give the same pixels for the same settings.
   The first draws may use different settings while the game reads the bitmaps from
   disk. Without an open shader to stand in, a draw may have to build its own pipeline.
   HALO2_PORT_SHAPES_OPEN_FIRST defaults to 1 on a graphics card and 0 on the processor.
   With 1, the backend gives missing open forms priority and moves matching saved
   settled forms still waiting to the end of the level's list. The short menu list
   skips this step. With 0, saved settled forms get priority over missing open forms. */
static int port_vk_open_first(void)
{
	char const *v = getenv("HALO2_PORT_SHAPES_OPEN_FIRST");
	return v && *v ? v[0] == '1' && !v[1] : !port_vk_processor;
}

/* whether entry i of the file's is a settled form of this open record */
static int port_vk_level_form_of(int i, struct port_vk_shape_record const *record, uint32_t hash)
{
	return port_vk_shapes[i].record_hash != hash && port_vk_open_matches(i, record, hash);
}

/* Puts the open form of each pass that the file has in a settled form on the list, as sure to be drawn.
   Leaves out a pass whose pipeline is there already. */
static void port_vk_level_open_put(void)
{
	int i, k;
	for (k = 0; k < port_vk_level_told_count; k++)
	{
		struct port_vk_level_told const *told = &port_vk_level_told[k];
		for (i = 0; !told->there && i < port_vk_shapes_filed; i++)
			if (port_vk_level_form_of(i, &told->record, told->hash))
			{
				port_vk_level_put(&told->record, 1, told->place >= port_vk_level_most);
				break;
			}
	}
}

/* Moves saved settled forms to the end of the level's list and excludes them from the wait.
   Skips passes whose open record is already in the pipeline table. */
static void port_vk_level_settled_later(void)
{
	int i, k;
	for (k = 0; k < port_vk_level_told_count; k++)
	{
		struct port_vk_level_told const *told = &port_vk_level_told[k];
		for (i = 0; !told->there && i < port_vk_shapes_filed; i++)
			if (port_vk_shapes[i].level && port_vk_level_form_of(i, &told->record, told->hash))
			{
				pthread_mutex_lock(&port_vk_shapes_lock);
				if (port_vk_shapes[i].turn < PORT_VK_LEVEL_SETTLED)
					port_vk_shapes[i].turn = PORT_VK_LEVEL_SETTLED + (port_vk_shapes[i].turn & (PORT_VK_LEVEL_LATER - 1));
				pthread_mutex_unlock(&port_vk_shapes_lock);
			}
	}
}

/* How many shapes go on a level's list before the game's less usual own passes, counted after those that are sure to be
   drawn. There are some 170 of these passes, and a level draws about four of them. In front of the level's they would
   take up the whole wait with a slow driver, and the menus, which draw none, would stand still at their first pictures.
   At the end of the list they would come too late, as the ramps of a level's fog are drawn in its first picture. In nine
   levels, four of five shapes drawn in the first minute were among the first 200 of the list, and what the menus drew
   was among their first 122. */
#define PORT_VK_LEVEL_LIKELY 200

/* Adds the game's less usual own passes to the list so far, if their rank allows.
   port_vk_level_list calls this once for each list it builds. */
static void port_vk_own_less_usual(void)
{
	/* (this visits the usual ones too, which are on the list by now and stay where they are) */
	if (port_vk_own_done && port_vk_own_rank > 0)
		port_own_passes(PORT_OWN_LEVELS, port_vk_own_rank, port_vk_own_again, NULL);
}

/* Adds to the new level's list after the game's rank 0 passes, if enabled.
   The caller holds the backend's lock. The order:
   - the open forms of passes that the file has settled (with port_vk_open_first);
   - the file's own forms of the level's passes;
   - what this level drew before in this run;
   - its passes that were drawn before in this run, then the rest;
   - open forms still missing, as far as there is room.
   The menus' short list begins with the third. The less usual own passes come after
   PORT_VK_LEVEL_LIKELY more entries in the fourth group or at its end. Except on the
   short list, port_vk_open_first lowers the priority of saved settled forms.
   Builds already under way can finish first. */
static void port_vk_level_list(void)
{
	uint64_t const second = port_vk_nanoseconds() / 1000000000u;
	uint32_t sum = 2166136261u;
	int i, k, place = 0, turn, shorter, own_told = 0;
	unsigned long own_passes_at;            /* so many shapes on the list, and the less usual own passes come */
	port_vk_level_told_count = 0;
	port_level_passes(port_vk_level_pass, NULL);
	for (i = 0; i < port_vk_level_told_count; i++)
	{
		struct port_vk_level_told *told = &port_vk_level_told[i];
		sum = (sum ^ told->hash) * 16777619u;
		told->there = port_vk_pass_there(&told->record);
		told->drawn = port_vk_drawn_before(told->hash);
		told->place = place;
		place += !told->there;
		port_vk_level_now.shapes++;
		port_vk_level_now.had += told->there != 0;
	}
	if (place)
		port_vk_level_hurry();
	if (port_vk_level_seen >= 0)
		port_vk_levels_seen[port_vk_level_seen].seconds += (unsigned)(second - port_vk_level_since);
	port_vk_level_seen = port_vk_level_place(sum);
	port_vk_level_since = second;
	shorter = port_vk_level_most < PORT_VK_LEVEL_ROOM && port_level_menus() &&
		port_vk_levels_seen[port_vk_level_seen].seconds >= PORT_VK_LEVEL_STAYED;
	/* First what the file knows of the level. (Not for the menus' short list,
	   which begins with what they drew) */
	if (port_vk_open_first() && !shorter)
		port_vk_level_open_put();
	for (i = 0; i < port_vk_level_told_count && port_vk_shapes_filed && !shorter; i++)
		port_vk_level_known(&port_vk_level_told[i].record, port_vk_level_told[i].place >= port_vk_level_most);
	/* Then what the level drew before in this run */
	for (i = 0; i < port_vk_drawn_count; i++)
		if ((port_vk_drawn[i].levels >> port_vk_level_seen & 1) && !port_vk_pass_there(&port_vk_drawn[i].record))
		{
			for (k = 0; k < port_vk_level_told_count && port_vk_level_told[k].hash != port_vk_drawn[i].open_shape_hash; k++)
			{
			}
			port_vk_level_put(&port_vk_drawn[i].record, 1,
				shorter || k == port_vk_level_told_count || port_vk_level_told[k].place >= port_vk_level_most);
		}
	i = port_vk_level_counted() + PORT_VK_LEVEL_BESIDE;
	if (shorter && i < port_vk_level_limit)
		port_vk_level_limit = i;
	/* Then its passes: those drawn before in this run, and the rest */
	own_passes_at = port_vk_level_now.told + PORT_VK_LEVEL_LIKELY;
	for (turn = 1; turn >= 0; turn--)
		for (i = 0; i < port_vk_level_told_count; i++)
		{
			struct port_vk_level_told const *told = &port_vk_level_told[i];
			if (!own_told && port_vk_level_now.told >= own_passes_at)
			{
				own_told = 1;
				port_vk_own_less_usual();
			}
			if (told->drawn != turn || told->there)
				continue;
			/* (one the file has in another form comes last) */
			if (port_vk_shapes_find(&told->record) < 0 && port_vk_level_known(&told->record, 0))
				continue;
			if (!port_vk_level_put(&told->record, 0, !shorter && turn && told->place >= port_vk_level_most))
				port_vk_level_now.over++;
		}
	if (!own_told)
		port_vk_own_less_usual();
	/* Give any missing open shapes one last chance when the file has another
	   form of the same pass. A draw may need the open form while the game reads
	   a bitmap from disk. When space is short, a second form of one pass can
	   take the place of a shape this computer has never drawn. */
	for (i = 0; i < port_vk_level_told_count && port_vk_shapes_filed; i++)
		if (!port_vk_level_told[i].there && port_vk_level_known(&port_vk_level_told[i].record, 0))
			port_vk_level_put(&port_vk_level_told[i].record, 0, 0);
	if (port_vk_open_first() && !shorter)
		port_vk_level_settled_later();
}

/* the seconds the game waits for a level's shapes, and how many they are */
static void port_vk_level_settings_read(void)
{
	char const *v = getenv("HALO2_PORT_LEVEL_SHAPES"), *most = getenv("HALO2_PORT_LEVEL_SHAPES_MOST");
	port_vk_level_seconds = v && *v ? strtod(v, NULL) : PORT_VK_LEVEL_SECONDS;
	if (!(port_vk_level_seconds >= 0.0 && port_vk_level_seconds <= 600.0))
		port_vk_level_seconds = PORT_VK_LEVEL_SECONDS;
	if (most && *most >= '0' && *most <= '9')
		port_vk_level_most = atoi(most);
}

/* the last level's shapes off the list and the new one's on it (the
   backend's lock held). Returns 1 with entries listed and workers started. */
static int port_vk_level_begin(uint64_t from)
{
	int i;
	port_slow_count(PORT_SLOW_LEVELS, 1);
	port_vk_level_done = 1;
	if (port_vk_level_most < 0)
		port_vk_level_most = port_vk_processor ? PORT_VK_LEVEL_PROCESSOR : PORT_VK_LEVEL_ROOM;
	if (port_vk_level_most > PORT_VK_LEVEL_ROOM)
		port_vk_level_most = PORT_VK_LEVEL_ROOM;
	port_vk_shapes_level_off(1);
	port_vk_refusals_forget();
	port_vk_level_prepare();
	pthread_mutex_lock(&port_vk_shapes_lock);
	{
		unsigned long levels = port_vk_level_now.levels, unused = port_vk_level_now.unused;
		memset(&port_vk_level_now, 0, sizeof(port_vk_level_now));
		port_vk_level_now.levels = levels + 1;
		port_vk_level_now.unused = unused;
	}
	pthread_mutex_unlock(&port_vk_shapes_lock);
	port_vk_level_knew = port_vk_level_extra = port_vk_level_threads = 0;
	port_vk_level_limit = port_vk_level_most;
	for (i = 0; i < port_vk_shapes_filed; i++)
	{
		struct port_vk_shape_record open = *port_vk_shapes[i].record;
		port_vk_open_shape(&open.shape);
		port_vk_shapes[i].open_shape_hash = port_vk_key_hash(&open, sizeof(open));
	}
	if (port_vk_own_done && port_vk_own_rank >= 0)
		port_own_passes(PORT_OWN_LEVELS, 0, port_vk_own_again, NULL);
	if (port_vk_level_records)
		port_vk_level_list();
	port_vk_aside_settle();
	port_vk_memory_back();
	port_vk_level_now.walk = (unsigned long)((port_vk_nanoseconds() - from) / 1000u);
	return port_vk_level_now.told && port_vk_level_hurry();
}

/* Set while all threads make shapes beside the game: the time when they become fewer again. */
static uint64_t port_vk_level_beside_until;

/* Returns 1 for the menus if a film appeared since the last check. A wait can leave the film's last
   picture standing. The title that follows is black for three seconds (port/menus/docs/films.md),
   giving the threads time to work. */
static int port_vk_level_beside(void)
{
	int const beside = port_film_came_last && port_level_menus();
	port_film_came_last = 0;
	return beside;
}

/* Let extra workers exit after any build in hand. Before starting more, port_vk_shapes_start
   waits for them to end, so one that sleeps has to be woken here. */
static void port_vk_level_beside_ends(void)
{
	port_vk_level_beside_until = 0;
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_hurry = 0;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* Waits for the level's priority pipelines with the backend's lock free.
   The time limit starts at from, before the game builds the list.
   The window keeps showing the last frame and can handle events while
   the game waits. When any is 0, the call skips the wait but still
   signals the workers and records the counts and elapsed time. With
   beside and any set, all threads can keep working beside the game until
   a clear checks the deadline or starts work on another level. */
static void port_vk_level_wait(uint64_t from, int any, int beside)
{
	uint64_t const end = from + (uint64_t)(port_vk_level_seconds * 1e9);
	int i;
	pthread_mutex_lock(&port_vk_shapes_lock);
	port_vk_shapes_hurry = 1;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	while (any && !beside && port_vk_shapes_to_come(1) && port_vk_nanoseconds() < end)
	{
		/* (no wait on the signal by the wall clock, which may be
		   set back meanwhile) */
		struct timespec const rest = { 0, 2000000 };
		pthread_mutex_unlock(&port_vk_shapes_lock);
		nanosleep(&rest, NULL);
		/* (some seconds with a slow driver: on the game's thread the window can take its events) */
		port_target_window_answer();
		pthread_mutex_lock(&port_vk_shapes_lock);
	}
	port_vk_shapes_hurry = any && beside;
	port_vk_level_beside_until = port_vk_shapes_hurry ? end : 0;
	pthread_cond_broadcast(&port_vk_shapes_signal);
	port_vk_level_now.in_time = port_vk_level_now.made;
	port_vk_level_now.waited = (unsigned long)((port_vk_nanoseconds() - from) / 1000u);
	/* Count the game's own passes at the same instant. Only those on this
	   level's list contribute to in_time. Menu passes can be ready too. */
	for (i = port_vk_shapes_filed; i < port_vk_shapes_listed; i++)
		if (port_vk_shapes[i].state == PORT_VK_SHAPE_MADE)
		{
			port_vk_level_now.own_ready++;
			port_vk_level_now.own_for_level += port_vk_shapes[i].level;
		}
	pthread_mutex_unlock(&port_vk_shapes_lock);
}

/* Starts the game's own passes once and prepares each new level's shapes.
   port_D3DDevice_Clear in graphics_device.c calls this at each clear
   on the game's thread.
   port_level_arrived returns 0 for missing addresses, 2 for a new set
   and 1 for the same set as before. The same set is prepared only if
   preparation has not begun yet on the open device (port_vk_level_done). */
void port_vulkan_level(void)
{
	int there, any;
	uint64_t from;
	if (port_vk_level_seconds < 0.0)
		port_vk_level_settings_read();
	/* (without a depth buffer the passes' depth tests are not a draw's:
	   the next clear asks again) */
	if (port_vulkan_state <= 0 || !port_graphics.depth_target)
		return;
	if (port_vk_level_beside_until && port_vk_nanoseconds() >= port_vk_level_beside_until)
		port_vk_level_beside_ends();
	/* (these have a setting of their own) */
	if (!port_vk_own_done)
	{
		pthread_mutex_lock(&port_vulkan_lock);
		if (port_vulkan_state > 0 && port_vk_pixel_draw_ready())
			port_vk_own_begin();
		pthread_mutex_unlock(&port_vulkan_lock);
	}
	if (port_vk_level_seconds == 0.0)
		return;
	there = port_level_arrived();
	if (!there || (there == 1 && port_vk_level_done))
		return;
	if (port_vk_level_beside_until)
		port_vk_level_beside_ends();
	/* This may take some seconds. On the game's thread, port_stop_begin limits vertical blanks
	   until port_stop_end. */
	port_stop_begin();
	port_pixel_layers_prepare();
	pthread_mutex_lock(&port_vulkan_lock);
	if (port_vulkan_state <= 0 || !port_vk_pixel_draw_ready())
	{
		pthread_mutex_unlock(&port_vulkan_lock);
		port_stop_end();
		return;
	}
	port_time_enter(PORT_TIME_PIPELINE);
	from = port_vk_nanoseconds();
	any = port_vk_level_begin(from);
	pthread_mutex_unlock(&port_vulkan_lock);
	port_vk_level_wait(from, any, port_vk_level_beside());
	port_time_leave();
	port_stop_end();
}
