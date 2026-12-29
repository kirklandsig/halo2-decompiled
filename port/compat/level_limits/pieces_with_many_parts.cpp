// Tests how the game assigns one visibility bit per subpart when the available words run out.
// All pieces in view share 512 words of 32 bits. A piece can reuse words at the start of the pool.
// If it needs more bits than the whole pool holds, it gets none and all its parts show.
// A piece of a level can claim as many as 65,535 subparts.

#include "../../../src/rendering/visibility_query.cpp"
#include "../network_limits/limits.h"

enum { ROOM = k_visibility_query_pool_words * 32 };

static long told;
extern "C" void __cdecl port_game_note(char const *) { told++; }

static void port_test(void)
{
	s_visibility_query *query = (s_visibility_query *)memory_before_a_wall(sizeof(s_visibility_query));

	limit_check(visibility_allocate_bit_vector(0, query) == NULL, "a piece without parts gets no marks");
	limit_check(visibility_allocate_bit_vector(33, query) == query->pool && query->pool_used == 2,
		"one with 33 parts gets two words");
	limit_check(visibility_allocate_bit_vector(1, query) == query->pool + 2 && query->pool_used == 3,
		"the next one gets the word after them");
	limit_check(visibility_allocate_bit_vector(ROOM - 32, query) == query->pool && query->pool_used == 3,
		"where the words run out a piece shares those of others");
	limit_check(visibility_allocate_bit_vector(ROOM, query) == query->pool, "so does one that takes all of them");
	limit_check(told == 0, "nothing is said");
	limit_check(visibility_allocate_bit_vector(ROOM + 1, query) == NULL && told == 1,
		"one with more parts than there are bits gets none, so that all of it shows, and the limit is told");
	limit_check(visibility_allocate_bit_vector(0xffff, query) == NULL, "nor does the largest one");
}
