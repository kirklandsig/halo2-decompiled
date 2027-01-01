/* Lends the game's fixed addresses out of the Java heap's main space (heap_loan.h). */
#define _GNU_SOURCE
#include "heap_loan.h"
#include "app_space.h"
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>

#ifndef PR_SET_VMA
#define PR_SET_VMA 0x53564d41
#define PR_SET_VMA_ANON_NAME 0
#endif

/* The main space as the copying collector has it. Collectors that move or protect the whole space at once use names
   such as "main space" and "main space 1". */
#define LENDER "main space (region space)"
/* The game's library can borrow from this one for the first place only (compat/not_x86/app_mappings.h). */
#define LIBRARY_LENDER "free list large object space"
/* The free parts are open like the rest. Android 9 and 10 close them, and so does a runtime made for finding faults,
   which uses the whole space in turn. */
#define OPEN_RIGHTS "rw-p"

struct range { uintptr_t start, end; };

enum { PLACES = 2 };
static const struct range places[PLACES] = {
	{PORT_GAME_PLACE, PORT_GAME_PLACE_END},
	{PORT_GRAPHICS_SECOND_VIEW, PORT_GRAPHICS_SECOND_VIEW_END}
};
/* What each place has out of the heap at present. The end is zero without a loan. */
static struct range loans[PLACES];

static int overlaps(const struct low_mapping *mapping, struct range place)
{
	return mapping->end > place.start && mapping->start < place.end;
}

static int is_part(const struct low_mapping *mapping, const char *space)
{
	return mapping->java && !strcmp(mapping->name, space);
}

/* Returns the whole range of neighbors that have the name of the mapping at index. */
static struct range whole_space(const struct low_map *map, size_t index)
{
	const struct low_mapping *all = map->mappings;
	size_t first = index, last = index;
	while (first > 0 && all[first - 1].end == all[first].start && !strcmp(all[first - 1].name, all[index].name))
		first--;
	while (last + 1 < map->count && all[last + 1].start == all[last].end && !strcmp(all[last + 1].name, all[index].name))
		last++;
	return (struct range){all[first].start, all[last].end};
}

/* Returns 1 if any page of the range is in memory now, or if the system does not say. A page that was used and then
   dropped does not count.
   The system answers with a byte for each page. There is room for pages of 4 KB, the smallest: with larger ones the rest
   of the bytes stays zero. */
static int any_page_in_memory(uintptr_t start, uintptr_t end)
{
	enum { SMALLEST_PAGE = 4096, PAGES_AT_ONCE = 4096, IN_MEMORY = 1 };
	unsigned char pages[PAGES_AT_ONCE] = {0};
	const size_t step = (size_t)PAGES_AT_ONCE * SMALLEST_PAGE;
	for (; start < end; start += step)
	{
		size_t size = end - start < step ? end - start : step;
		if (mincore((void *)start, size, pages))
			return 1;
		for (size_t i = 0; i < size / SMALLEST_PAGE; i++)
			if (pages[i] & IN_MEMORY)
				return 1;
	}
	return 0;
}

/* Works out which part of a place the heap's main space can lend. Returns NULL and gives the part in *loan, or returns in
   words why the heap cannot lend it. *loan counts only with NULL.
   Call it only if something lies in the place. For a free one it returns NULL too, with a part that means nothing. */
static const char *find_loan(const struct low_map *map, struct range place, struct range *loan)
{
	struct range space = {0, 0};
	for (size_t i = 0; i < map->count; i++)
	{
		const struct low_mapping *mapping = &map->mappings[i];
		if (!overlaps(mapping, place))
			continue;
		if (is_part(mapping, LIBRARY_LENDER))
			return "left to the game's library";
		if (!is_part(mapping, LENDER))
			return mapping->java ? "not lent, this part of the Java runtime cannot lend" :
				"not lent, not a part of the Java heap";
		if (strcmp(mapping->rights, OPEN_RIGHTS))
			return "not lent, the Java heap closes its free parts";
		if (!space.end)
			space = whole_space(map, i);
		else if (space.end < mapping->end)
			return "not lent, two parts of the Java heap";
	}
	loan->start = space.start > place.start ? space.start : place.start;
	loan->end = space.end < place.end ? space.end : place.end;
	if (loan->start - space.start < HEAP_KEPT_BYTES)
		return "not lent, too near the start of the Java heap";
	if (any_page_in_memory(loan->start - HEAP_GUARD_BYTES - HEAP_WATCHED_BYTES, loan->end))
		return "not lent, the Java heap uses it";
	return NULL;
}

/* Closes the heap's last pages before the loan and frees the lent addresses. Returns zero if the system refuses. */
static int lend(struct range loan)
{
	void *guard = (void *)(loan.start - HEAP_GUARD_BYTES);
	if (mprotect(guard, HEAP_GUARD_BYTES, PROT_NONE))
		return 0;
	if (!munmap((void *)loan.start, loan.end - loan.start))
		return 1;
	mprotect(guard, HEAP_GUARD_BYTES, PROT_READ | PROT_WRITE);
	return 0;
}

/* Writes the names and ranges of up to three occupants of a place. Returns zero if it is free. */
static int write_holders(const struct low_map *map, struct range place, FILE *report)
{
	enum { MOST_HOLDERS = 3 };
	int holders = 0;
	uintptr_t reported_end = 0;
	for (size_t i = 0; i < map->count; i++)
	{
		if (!overlaps(&map->mappings[i], place) || map->mappings[i].start < reported_end)
			continue;
		if (++holders > MOST_HOLDERS)
		{
			fprintf(report, "and more, ");
			break;
		}
		struct range space = whole_space(map, i);
		fprintf(report, "%s %lx+%lx %s, ", map->mappings[i].name, (unsigned long)space.start,
			(unsigned long)(space.end - space.start), map->mappings[i].rights);
		reported_end = space.end;
	}
	return holders;
}

void heap_loan_take(const struct low_map *map, FILE *report)
{
	for (int i = 0; i < PLACES; i++)
	{
		struct range loan;
		const char *outcome = "lent to the game";
		fprintf(report, "port app: fixed place 0x%lx+%lx: ", (unsigned long)places[i].start,
			(unsigned long)(places[i].end - places[i].start));
		if (loans[i].end)
			outcome = "still lent to the game";
		else if (!map->count)
			outcome = "unknown";
		else if (!write_holders(map, places[i], report))
			outcome = "free";
		else
		{
			const char *refusal = find_loan(map, places[i], &loan);
			if (refusal)
				outcome = refusal;
			else if (lend(loan))
				loans[i] = loan;
			else
				outcome = "not lent, the system refused";
		}
		fprintf(report, "%s\n", outcome);
	}
}

int heap_loan_too_near(void)
{
	for (int i = 0; i < PLACES; i++)
	{
		uintptr_t guard = loans[i].start - HEAP_GUARD_BYTES;
		if (loans[i].end && any_page_in_memory(guard - HEAP_WATCHED_BYTES, guard))
			return 1;
	}
	return 0;
}

/* Puts new, empty pages at the lent addresses, as the runtime has its free ones, and opens the heap's last pages before them.
   The loan stays open if something else has taken the addresses in the meantime, which is left alone, or if the system
   refuses the pages. The heap's last pages then stay closed, so that no object can come close to the addresses.
   Once the new pages are readable and writable, the loan is over, even if the system then refuses their name or keeps
   the last pages closed. */
void heap_loan_return(void)
{
	static const char name[] = "dalvik-" LENDER; /* older kernels read the name later, so it has to stay */
	for (int i = 0; i < PLACES; i++)
	{
		void *start = (void *)loans[i].start;
		size_t size = loans[i].end - loans[i].start;
		if (!loans[i].end)
			continue;
		if (!port_reserve_exact(loans[i].start, size))
			continue;
		if (mprotect(start, size, PROT_READ | PROT_WRITE))
			continue;
		prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, start, size, name);
		mprotect((char *)start - HEAP_GUARD_BYTES, HEAP_GUARD_BYTES, PROT_READ | PROT_WRITE);
		loans[i] = (struct range){0, 0};
	}
}
