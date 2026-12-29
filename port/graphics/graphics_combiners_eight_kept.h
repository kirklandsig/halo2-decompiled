/* port/graphics/graphics_combiners_eight_kept.h: the programs for eight pixels
   kept from draw to draw. A part of graphics_combiners_eight.c.
   Start at port_mix_key_of, which builds the key of a draw's program.
   port_mix_find looks the key up and port_mix_remember keeps a new program.
   port_mix_of in graphics_combiners_eight.c calls all three. */

/* Cache compiled programs across draws. The key records the draw's inputs to
   port_mix_make, including constants by value, but omits the region size.
   It includes the form (a list or machine code), since one run can have both:
   once the host has refused a thread memory for code, all later programs are
   lists (port_code_region), while kept ones may be code already. A lookup
   compares the full key and skips entries another thread holds.

   An entry with zero bytes records a draw that needs the four-pixel
   combiners. HALO2_PORT_PIXEL_WIDE=check rebuilds each cache hit and
   compares both the program bytes and the description in port_mix_made. */
#define PORT_MIX_KEPT_SETS 128
#define PORT_MIX_KEPT_WAYS 2   /* entries in a set. It must stay 2: the code finds the other entry as 1 - i */
#define PORT_MIX_KEY_WORDS 1022
#define PORT_MIX_KEPT_BYTES 8128

struct port_mix_kept
{
	int busy;
	unsigned words;
	uint32_t hash;
	struct port_mix_made made;
	uint32_t key[PORT_MIX_KEY_WORDS];
	unsigned char bytes[PORT_MIX_KEPT_BYTES];
};

struct port_mix_set
{
	struct port_mix_kept entries[PORT_MIX_KEPT_WAYS];
	/* Replace the entry opposite the last hit or insertion, starting with entry zero.
	   Threads holding different entries can update this hint concurrently. */
	unsigned replace;
};

static struct port_mix_set port_mix_kept[PORT_MIX_KEPT_SETS];
static unsigned long port_mix_kept_asked, port_mix_kept_found, port_mix_kept_checked, port_mix_kept_different;

struct port_mix_key
{
	/* Once the count stops, later writes land in the extra word. This keeps
	   each append in the draw free of a branch. The extra word is never hashed. */
	uint32_t word[PORT_MIX_KEY_WORDS + 1];
	unsigned count;
};

/* Append a word to the key. The count stops at PORT_MIX_KEY_WORDS. A key with that
   count is too long, so port_mix_find and port_mix_remember do not use it. */
static inline __attribute__((always_inline)) void port_mix_key_word(struct port_mix_key *k, uint32_t word)
{
	k->word[k->count] = word;
	k->count += k->count < PORT_MIX_KEY_WORDS;
}

static inline __attribute__((always_inline)) void port_mix_key_number(struct port_mix_key *k, float number)
{
	uint32_t word;
	memcpy(&word, &number, sizeof(word));
	port_mix_key_word(k, word);
}

/* a slot's part: its place, and a constant's value */
static inline __attribute__((always_inline)) void port_mix_key_slot(struct port_mix_key *k,
	struct port_pixel_plan const *plan, unsigned slot, unsigned part)
{
	port_mix_key_word(k, slot << 8 | part);
	if (slot >= PORT_MIX_REGISTERS && slot < PORT_PLAN_SLOTS && part < 4)
		port_mix_key_number(k, plan->constants[slot][part]);
}

/* Append the stage count, draw flags and fog color. */
static inline __attribute__((always_inline)) void port_mix_append_draw_flags(struct port_mix_key *k,
	struct port_pixel_plan const *plan)
{
	int part;
	port_mix_key_word(k, plan->count);
	port_mix_key_word(k, plan->wide_zero);
	port_mix_key_word(k, (uint32_t)!!plan->fog | (uint32_t)!!plan->mux_msb << 1 | (uint32_t)!!plan->needs_ef << 2 |
		(uint32_t)!!plan->needs_sum << 3 | (uint32_t)!!plan->v1_invert << 4 | (uint32_t)!!plan->r0_invert << 5 |
		(uint32_t)!!plan->sum_clamp << 6 | (uint32_t)!!plan->abc_known << 7 | (uint32_t)!!plan->g_invert << 8);
	for (part = 0; part < 4; part++)
		port_mix_key_number(k, plan->fog_color[part]);
}

/* Append the modes and sample properties of textures the program may read. */
static inline __attribute__((always_inline)) void port_mix_append_textures(struct port_mix_key *k,
	struct port_pixel_plan const *plan, DWORD const *modes)
{
	DWORD i;
	int part;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
		if (!(plan->wide_zero & (1u << (PORT_REG_T0 + i))))
		{
			port_mix_key_word(k, modes[i] | (plan->alike & (1u << i) ? 0x100u : 0));
			port_mix_key_word(k, (uint32_t)plan->textures[i].gray << 1 | (uint32_t)!!plan->textures[i].alpha_one |
				(uint32_t)plan->textures[i].signs << 4);
			for (part = 0; part < 4 && (plan->alike & (1u << i)); part++)
				port_mix_key_number(k, plan->alike_value[i][part]);
		}
}

/* Append the inputs, products, scales and writes of each stage in order. */
static inline __attribute__((always_inline)) void port_mix_append_stages(struct port_mix_key *k,
	struct port_pixel_plan const *plan)
{
	DWORD i;
	int j, part;
	for (i = 0; i < plan->count; i++)
	{
		struct port_plan_stage const *st = &plan->stages[i];
		port_mix_key_word(k, (uint32_t)!!st->need_ab | (uint32_t)!!st->need_cd << 1 | (uint32_t)!!st->need_sum << 2 |
			(uint32_t)!!st->ab_dot << 3 | (uint32_t)!!st->cd_dot << 4 | (uint32_t)!!st->muxes << 5 |
			(uint32_t)!!st->keep_ab << 6 | (uint32_t)!!st->keep_cd << 7 | (uint32_t)!!st->ab_known << 8 |
			(uint32_t)!!st->cd_known << 9 | (uint32_t)!!st->mux[0] << 10 | (uint32_t)!!st->mux[1] << 11 |
			(uint32_t)!!st->mux[2] << 12 | (uint32_t)!!st->mux[3] << 13 | (uint32_t)!!st->known[0] << 14 |
			(uint32_t)!!st->known[1] << 15 | (uint32_t)!!st->known[2] << 16 | (uint32_t)!!st->known[3] << 17 |
			(uint32_t)st->writes << 18);
		for (part = 0; part < 4; part++)
		{
			for (j = 0; j < 4; j++)
				if (st->known[j])
					port_mix_key_number(k, st->span_known[j][part][0]);
				else
				{
					struct port_span_part const *sp = &st->span[j][part];
					port_mix_key_slot(k, plan, sp->slot, sp->part);
					port_mix_key_word(k, (uint32_t)!!sp->clamp | (uint32_t)!!sp->negate << 1);
					port_mix_key_number(k, st->span_factor[j][part][0]);
					port_mix_key_number(k, st->span_bias[j][part][0]);
				}
			if (st->ab_known)
				port_mix_key_number(k, st->span_ab[part][0]);
			if (st->cd_known)
				port_mix_key_number(k, st->span_cd[part][0]);
			port_mix_key_number(k, st->span_scale_bias[part][0]);
			port_mix_key_number(k, st->span_scale_factor[part][0]);
		}
		for (j = 0; j < st->writes; j++)
			port_mix_key_word(k, (uint32_t)st->write[j].slot | (uint32_t)st->write[j].source << 8 |
				(uint32_t)!!st->write[j].lanes[0] << 16 | (uint32_t)!!st->write[j].lanes[1] << 17 |
				(uint32_t)!!st->write[j].lanes[2] << 18 | (uint32_t)!!st->write[j].lanes[3] << 19);
	}
}

/* Append the alpha source and the final combiner inputs, including known colors. */
static inline __attribute__((always_inline)) void port_mix_append_final(struct port_mix_key *k,
	struct port_pixel_plan const *plan)
{
	int j, part;
	port_mix_key_slot(k, plan, plan->g_slot, plan->g_lane);
	for (j = 0; j < PORT_FINAL_INPUTS; j++)
	{
		struct port_plan_final_input in = plan->final[j];
		port_mix_key_word(k, (uint32_t)in.kind | (uint32_t)in.slot << 8 | (uint32_t)in.alpha << 16 |
			(uint32_t)!!in.invert << 24 | (uint32_t)!!plan->final_known[j] << 25);
		for (part = 0; part < 3; part++)
			if (plan->final_known[j])
				port_mix_key_number(k, plan->span_final[j][part][0]);
			else if (in.kind == PORT_PLAN_FINAL_SLOT)
				port_mix_key_slot(k, plan, in.slot, in.alpha ? 3u : (unsigned)part);
	}
	if (plan->abc_known)
		for (part = 0; part < 3; part++)
			port_mix_key_number(k, plan->span_abc[part][0]);
}

/* Build the key in the order used to hash and compare cached programs. */
static void port_mix_key_of(struct port_mix_key *k, struct port_pixel_plan const *plan, DWORD const *modes, int form)
{
	k->count = 0;
	port_mix_key_word(k, (uint32_t)form);
	port_mix_append_draw_flags(k, plan);
	port_mix_append_textures(k, plan, modes);
	port_mix_append_stages(k, plan);
	port_mix_append_final(k, plan);
}

static void port_mix_kept_report(char const *when)
{
	fprintf(stderr, "graphics: pixel programs kept: %s%lu asked for, %lu found; %lu written again and compared, %lu different\n",
		when, port_mix_kept_asked, port_mix_kept_found, port_mix_kept_checked, port_mix_kept_different);
}

static void port_mix_kept_last_report(void)
{
	if (port_mix_kept_checked)
		port_mix_kept_report("at the end, ");
}

/* Looks up the key and copies the saved description into made and any
   program bytes into region. Returns 1 for a hit and 0 for a miss.
   A hit with made->bytes equal to 0 means the draw needs the four-pixel
   combiners. */
static int port_mix_find(struct port_mix_set *set, struct port_mix_key const *key, uint32_t hash, unsigned char *region,
	struct port_mix_made *made)
{
	int i, found = 0;
	for (i = 0; i < PORT_MIX_KEPT_WAYS && key->count < PORT_MIX_KEY_WORDS && !found; i++)
	{
		struct port_mix_kept *entry = &set->entries[i];
		int expected = 0;
		if (!__atomic_compare_exchange_n(&entry->busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			continue;
		if (entry->words == key->count && entry->hash == hash &&
			!memcmp(entry->key, key->word, key->count * sizeof(key->word[0])))
		{
			*made = entry->made;
			memcpy(region, entry->bytes, made->bytes);
			__atomic_store_n(&set->replace, 1 - i, __ATOMIC_RELAXED);
			found = 1;
		}
		__atomic_store_n(&entry->busy, 0, __ATOMIC_RELEASE);
	}
	return found;
}

/* Keep the new program if it fits and the replacement entry is free. */
static void port_mix_remember(struct port_mix_set *set, struct port_mix_key const *key, uint32_t hash,
	unsigned char const *region, struct port_mix_made const *made)
{
	unsigned const index = __atomic_load_n(&set->replace, __ATOMIC_RELAXED);
	struct port_mix_kept *into = &set->entries[index];
	int expected = 0;
	if (key->count >= PORT_MIX_KEY_WORDS || made->bytes > PORT_MIX_KEPT_BYTES ||
		!__atomic_compare_exchange_n(&into->busy, &expected, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
		return;
	into->words = key->count;
	into->hash = hash;
	into->made = *made;
	memcpy(into->key, key->word, key->count * sizeof(key->word[0]));
	memcpy(into->bytes, region, made->bytes);
	__atomic_store_n(&set->replace, 1 - index, __ATOMIC_RELAXED);
	__atomic_store_n(&into->busy, 0, __ATOMIC_RELEASE);
}

/* so many checked programs go by between two lines of the check in the log */
enum { PORT_MIX_CHECKS_PER_REPORT = 65536 };

/* the check: a kept program written again and compared, leaving the new
   program and description in place */
static void port_mix_check(struct port_pixel_plan const *plan, DWORD const *modes, unsigned char *region, size_t bytes,
	struct port_mix_made *made, int form)
{
	struct port_mix_made const kept = *made;
	unsigned char was[PORT_MIX_KEPT_BYTES];
	unsigned long checked;
	memcpy(was, region, kept.bytes);
	port_mix_make(plan, modes, region, bytes, made, form);
	if (memcmp(made, &kept, sizeof(kept)) || memcmp(was, region, kept.bytes))
		__atomic_add_fetch(&port_mix_kept_different, 1, __ATOMIC_RELAXED);
	checked = __atomic_add_fetch(&port_mix_kept_checked, 1, __ATOMIC_RELAXED);
	if (checked == 1)
		atexit(port_mix_kept_last_report);
	if (checked % PORT_MIX_CHECKS_PER_REPORT == 0)
		port_mix_kept_report("");
}
