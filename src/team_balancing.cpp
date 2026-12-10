// @flags /O2 /Ob1 /arch:SSE /Gr
/* TEAM_BALANCING.CPP: the assignment of players to teams. Players (with a
   weight) are grouped into parties, parties are dealt to the team with the
   fewest players, and pairs of parties are then swapped between teams for as
   long as that makes the teams more even. */

#include "unknown_11c920.h"
#include <string.h>
#include <new>

#define MAXIMUM_PLAYERS 16
#define MAXIMUM_PARTIES 16
#define MAXIMUM_TEAMS 4

struct s_balance_player
{
	long weight;
	long index;

	s_balance_player();
	bool has_index(long player_index) const
	{
		bool result = false;
		if (index == player_index)
			result = true;
		return result;
	}
};

struct s_balance_party
{
	bool flagged;
	long id;
	long count;
	long total;
	s_balance_player players[MAXIMUM_PLAYERS];

	s_balance_party();
	void reset()
	{
		count = 0;
		total = 0;
		flagged = false;
		id = NONE;
	}
	/* whether slot i holds a player; the loops that walk a party test it
	   at the top of each pass */
	bool slot_in_use(long i) const
	{
		bool result = false;
		if (i < count)
			result = true;
		return result;
	}
	bool same_id(s_balance_party const *other) const
	{
		bool result = false;
		if (id == other->id)
			result = true;
		return result;
	}
	void add_player(s_balance_player const *player);
	void remove_player(s_balance_player const *player);
};

struct s_balance_team
{
	long party_count;
	long flagged_count;
	s_balance_party parties[MAXIMUM_PARTIES];
	s_balance_party players;

	s_balance_team();
	void reset()
	{
		party_count = 0;
		flagged_count = 0;
		players.reset();
		players.id = 0;
	}
	void add_party(s_balance_party const *party);
	void remove_party(s_balance_party const *party);
	void remove_largest_party(s_balance_party *party);
};

s_balance_team *__stdcall function_91620(s_balance_team *team);

// The stored teams have trivial copy and destruction.
union s_balance_team_array
{
	long alignment;
	byte data[sizeof(s_balance_team) * MAXIMUM_TEAMS];
	s_balance_team &operator[](long i) { return ((s_balance_team *)data)[i]; }
	s_balance_team const &operator[](long i) const { return ((s_balance_team const *)data)[i]; }
};

struct s_balance_solution
{
	long team_count;
	s_balance_team_array teams;

	s_balance_solution()
	{
		for (long i = 0; i < MAXIMUM_TEAMS; ++i)
			function_91620(&teams[i]);
		team_count = 0;
	}
	void reset(long count);
	long total_spread() const;
	long count_spread() const;
	long rank_spread() const;
	long smallest_team() const;
	long cost() const
	{
		return 7 * total_spread() + 3 * rank_spread();
	}
};

struct s_balance_problem
{
	bool success;
	s_balance_solution solution;
	long maximum_team_size;

	s_balance_problem();
};

struct s_balance_optimizer
{
	s_balance_solution current;
	bool improved;
	s_balance_solution best;

	s_balance_optimizer();
	void try_swap(long team_a, long team_b);
	bool improve();
	bool optimize(s_balance_solution const *solution);
};

// @retail 0x91530
inline s_balance_player::s_balance_player()
{
	weight = NONE;
	index = NONE;
}

// @retail 0x91540
inline s_balance_party::s_balance_party()
{
	reset();
}

// @retail 0x91580
void s_balance_party::add_player(s_balance_player const *player)
{
	long i = count;
	while (i > 0)
	{
		if (players[i - 1].weight >= player->weight)
			break;
		players[i] = players[i - 1];
		i--;
	}
	players[i] = *player;
	count++;
	total += player->weight;
}

// @retail 0x915d0
void s_balance_party::remove_player(s_balance_player const *player)
{
	long index = player->index;
	long i = 0;
	while (!players[i].has_index(index))
		i++;
	count--;
	for (; i < count; i++)
		players[i] = players[i + 1];
	total -= player->weight;
}

__forceinline s_balance_team::s_balance_team()
{
	reset();
}

// @retail 0x91620
s_balance_team *__stdcall function_91620(s_balance_team *team)
{
	__assume(team != 0);
	s_balance_team *const *team_slot = &team;
	return new (*team_slot) s_balance_team;
}

// @retail 0x91690
void s_balance_team::add_party(s_balance_party const *party)
{
	parties[party_count] = *party;
	party_count++;
	for (long i = 0; party->slot_in_use(i); i++)
		players.add_player(&party->players[i]);
	if (party->flagged)
		flagged_count++;
}

// @retail 0x916e0
void s_balance_team::remove_party(s_balance_party const *party)
{
	long i = 0;
	while (!parties[i].same_id(party))
		i++;
	party_count--;
	for (; i < party_count; i++)
		parties[i] = parties[i + 1];
	for (long j = 0; party->slot_in_use(j); j++)
		players.remove_player(&party->players[j]);
	if (party->flagged)
		flagged_count--;
}

// @retail 0x91760
void s_balance_team::remove_largest_party(s_balance_party *party)
{
	s_balance_party *largest = &parties[0];
	for (long i = 1; i < party_count; i++)
	{
		if (parties[i].count > largest->count ||
			(parties[i].count == largest->count && parties[i].total > largest->total))
		{
			largest = &parties[i];
		}
	}
	*party = *largest;
	remove_party(party);
}

// @retail 0x917c0
void s_balance_solution::reset(long count)
{
	team_count = count;
	for (long i = 0; i < count; i++)
		teams[i].reset();
}

PRIVATE __forceinline long function_91801(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.total;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.total;
		if (result <= value) result = value;
	}
	return result;
}

PRIVATE __forceinline long function_91802(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.total;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.total;
		if (result > value) result = value;
	}
	return result;
}

// @retail 0x91800
long s_balance_solution::total_spread() const
{
	long maximum = function_91801(this);
	long minimum = function_91802(this);
	return maximum - minimum;
}

PRIVATE __forceinline long function_91861(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.count;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.count;
		if (result <= value) result = value;
	}
	return result;
}

PRIVATE __forceinline long function_91862(s_balance_solution const *solution)
{
	long result = solution->teams[0].players.count;
	for (long i = 1; i < solution->team_count; ++i)
	{
		long value = solution->teams[i].players.count;
		if (result > value) result = value;
	}
	return result;
}

// @retail 0x91860
long s_balance_solution::count_spread() const
{
	/* the results are written through references: a store through a pointer here is what
	   makes try_swap (0x91bd0) query the candidate's spread ahead of the reference's */
	long extremes[2];
	long &maximum = extremes[1];
	long &minimum = extremes[0];
	maximum = function_91861(this);
	minimum = function_91862(this);
	return maximum - minimum;
}

// @retail 0x918c0
long s_balance_solution::rank_spread() const
{
	long largest = teams[0].players.count;
	long i;
	for (i = 1; i < team_count; i++)
	{
		if (largest <= teams[i].players.count)
			largest = teams[i].players.count;
	}
	long sum = 0;
	for (long rank = 0; rank < largest; rank++)
	{
		long maximum = rank < teams[0].players.count ? teams[0].players.players[rank].weight : 0;
		long minimum = maximum;
		for (i = 1; i < team_count; i++)
		{
			long weight = rank < teams[i].players.count ? teams[i].players.players[rank].weight : 0;
			if (maximum <= weight)
				maximum = weight;
			if (minimum > weight)
				minimum = weight;
		}
		sum += maximum - minimum;
	}
	return sum;
}

// @retail 0x919a0
long s_balance_solution::smallest_team() const
{
	long smallest = 0;
	for (long i = 1; i < team_count; i++)
	{
		if (teams[i].players.count < teams[smallest].players.count ||
			(teams[i].players.count == teams[smallest].players.count && teams[i].players.total < teams[smallest].players.total))
		{
			smallest = i;
		}
	}
	return smallest;
}

// @retail 0x91a00
s_balance_problem::s_balance_problem()
{
	success = false;
}

// @retail 0x91b30
s_balance_optimizer::s_balance_optimizer()
{
	improved = false;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)
// @retail 0x91a30
bool balance_teams_greedy(s_balance_problem *problem, long team_count, s_balance_team const *pool, long maximum_team_size)
{
	problem->maximum_team_size = maximum_team_size;
	problem->success = false;
	s_balance_solution *solution = &problem->solution;
	solution->reset(team_count);
	s_balance_team remaining = *pool;
	while (remaining.party_count > 0)
	{
		s_balance_party party;
		remaining.remove_largest_party(&party);
		long target = solution->smallest_team();
		_ReadWriteBarrier();
		problem->solution.teams[target].add_party(&party);
	}
	long largest = solution->teams[0].players.count;
	for (long i = 1; i < solution->team_count; i++)
	{
		if (largest <= solution->teams[i].players.count)
			largest = solution->teams[i].players.count;
	}
	bool success = largest <= maximum_team_size;
	problem->success = success;
	return success;
}
#pragma function(_ReadWriteBarrier)

// @retail 0x91bd0
void s_balance_optimizer::try_swap(long team_a, long team_b)
{
	s_balance_team const *a = &current.teams[team_a];
	s_balance_team const *b = &current.teams[team_b];
	long difference = a->players.count - b->players.count;
	if (difference < 0)
		difference = -difference;
	for (long i = 0; i < a->party_count; i++)
	{
		for (long j = 0; j < b->party_count; j++)
		{
			s_balance_party const *party_a = &a->parties[i];
			s_balance_party const *party_b = &b->parties[j];
			if (party_a->flagged != party_b->flagged)
				continue;
			long delta = party_a->count - party_b->count;
			long new_count_a = a->players.count - delta;
			long new_count_b = b->players.count + delta;
			long new_difference = new_count_a - new_count_b;
			if (new_difference < 0)
				new_difference = -new_difference;
			if (new_difference > difference)
				continue;
			s_balance_solution candidate = current;
			candidate.teams[team_a].remove_party(party_a);
			candidate.teams[team_b].remove_party(party_b);
			candidate.teams[team_a].add_party(party_b);
			candidate.teams[team_b].add_party(party_a);
			s_balance_solution const *reference = improved ? &best : &current;
			if (candidate.count_spread() < reference->count_spread() ||
				(candidate.count_spread() == reference->count_spread() && candidate.cost() < reference->cost()))
			{
				improved = true;
				best = candidate;
			}
		}
	}
}

// @retail 0x91dd0
bool s_balance_optimizer::improve()
{
	improved = false;
	for (long i = 0; i < current.team_count - 1; i++)
	{
		for (long j = i + 1; j < current.team_count; j++)
			try_swap(i, j);
	}
	if (improved)
		current = best;
	return improved;
}

// @retail 0x91b90
bool s_balance_optimizer::optimize(s_balance_solution const *solution)
{
	bool result = false;
	current = *solution;
	if (improve())
	{
		result = true;
		while (improve());
	}
	return result;
}

static __forceinline void function_91fc2(s_balance_party *arg_0, s_balance_player const *arg_1)
{
    long local_0 = arg_0->count;
    while (local_0 > 0)
    {
        if (arg_0->players[local_0 - 1].weight >= arg_1->weight)
            break;
        arg_0->players[local_0] = arg_0->players[local_0 - 1];
        --local_0;
    }
    arg_0->players[local_0] = *arg_1;
    arg_0->count++;
    arg_0->total += arg_1->weight;
}

static __forceinline void function_91fc1(s_balance_team *arg_0, s_balance_party const *arg_1)
{
    arg_0->parties[arg_0->party_count] = *arg_1;
    arg_0->party_count++;
    for (long i = 0; arg_1->slot_in_use(i); i++)
        function_91fc2(&arg_0->players, &arg_1->players[i]);
    if (arg_1->flagged)
        arg_0->flagged_count++;
}

// @retail 0x91fc0
bool balance_teams(long team_count, long maximum_team_size, bool flag_parties, long flag_minimum, long flag_maximum,
	bool use_parties, long player_count, long const *party_indices, long const *weights, bool optimize, long *team_indices)
{
	s_balance_party parties[MAXIMUM_PARTIES];
	long i;
	for (i = 0; i < player_count; i++)
	{
		long party_index = use_parties ? party_indices[i] : i;
		s_balance_player player;
		player.index = i;
		player.weight = weights[i];
		parties[party_index].add_player(&player);
	}

	long pool_storage[sizeof(s_balance_team) / sizeof(long)];
	s_balance_team &pool = *(s_balance_team *)pool_storage;
	function_91620(&pool);
	for (i = 0; i < MAXIMUM_PARTIES; i++)
	{
		if (parties[i].count > 0)
		{
			s_balance_party *party = &parties[i];
			party->id = i;
			if (flag_parties && party->count >= flag_minimum && party->count <= flag_maximum)
				party->flagged = true;
			function_91fc1(&pool, party);
		}
	}

	s_balance_problem problem;
	bool result = false;
	if (balance_teams_greedy(&problem, team_count, &pool, maximum_team_size))
	{
		long optimizer_storage[sizeof(s_balance_optimizer) / sizeof(long)];
		s_balance_optimizer &optimizer = *(s_balance_optimizer *)optimizer_storage;
		new (optimizer_storage) s_balance_optimizer;
		s_balance_solution const *solution = &optimizer.current;
		if (!optimize || !optimizer.optimize(&problem.solution))
			solution = &problem.solution;
		for (long team = 0; team < solution->team_count; team++)
		{
			s_balance_party const *members = &solution->teams[team].players;
			for (long j = 0; members->slot_in_use(j); j++)
				team_indices[members->players[j].index] = team;
		}
		result = true;
	}
	return result;
}


/* balances the players without their weights and returns the difference
   between the largest and the smallest team */
// @retail 0x91e30
bool balance_teams_by_count(long player_count, long const *party_indices, long team_count, long maximum_team_size,
	bool flag_parties, long flag_minimum, long flag_maximum, bool use_parties, long *imbalance)
{
	long weights[MAXIMUM_PLAYERS];
	long team_indices[MAXIMUM_PLAYERS];
	memset(weights, 0, sizeof(weights));
	bool result = balance_teams(team_count, maximum_team_size, flag_parties, flag_minimum, flag_maximum,
		use_parties, player_count, party_indices, weights, false, team_indices);
	if (result)
	{
		long team_sizes[MAXIMUM_PLAYERS];
		memset(team_sizes, 0, sizeof(team_sizes));
		for (long i = 0; i < player_count; i++)
			team_sizes[team_indices[i]]++;
		long smallest = team_sizes[0];
		long largest = team_sizes[0];
		for (long team = 1; team < team_count; team++)
		{
			smallest = smallest > team_sizes[team] ? team_sizes[team] : smallest;
			largest = largest <= team_sizes[team] ? team_sizes[team] : largest;
		}
		*imbalance = largest - smallest;
	}
	return result;
}

// score 34 (was 34): only register roles differ (the player count arrives in EDX, retail EAX); earlier notes below.
// MiniMax G (11-20): no new form, no lower score (34): retail's parameter order begins with the party list (it arrives in
// ECX) and the two counts after it, while ours begins with the player count and the party list second, and a declaration
// may not change; the player count therefore still arrives in EDX where retail puts it in EAX, which is the caller's
// choice (0x7e210, in src/unknown_07a9a0.cpp) and out of this lane's reach. BLOCKED-BY 0x7e210.
// MiniMax A (11-19): no new form, no lower score (34): the sum written with the extra count first compiles to the same
// bytes, and the two counts still take the other registers - the player count arrives in edx where retail puts it in
// eax - so the copy loop, the rep stosd fill, the call setup and the final clamp all follow from that one exchange;
// retail's caller loads the player count into eax after the pushes and copies the running count to edx last, ours
// loads the player count into edx between the pushes and copies the count to eax last, and that caller's body lives
// in src/unknown_07a9a0.cpp, which this lane may not edit. BLOCKED-BY 0x7e210.
// MiniMax E (11-20): no new form, no lower score (34): the body still differs from retail only in the scratch registers - the player count is tested in edx here and in eax in retail, and the clamp's mask is built in edx here and in ecx in retail (the clamped value itself is in eax in both) - and the notes below record that retail's caller 0x7e210 hands the count over in eax, so the arrival register is not this body's to choose; swapping the two operands of the total's sum compiles to the same bytes.
// MiniMax A (11-20): no new form, no lower score 34: the player count arrives in EDX where retail keeps it in EAX, and the exchange runs through the copy loop and the fill.
// M3 lane 15 r124 (H2M_FAST with 0x91e30 MATCH, 0x7e210 871; control 34): the maximum update as a conditional
// expression 34 (same code); the balance call's count written as the sum of the two counts 34 (same code); the clamp
// compare with its operands swapped 35; the copy first and the maximum as a `>` conditional expression 82 (170 bytes).
// MiniMax I (11-17): no lower score (34): a local copy of the player count, so that the parameter is read only once
// in the copy loop, compiles to the same code, and the count's register home stays the caller's to pick.
// MiniMax R (11-15): no new form, no lower score (34): the two count arguments still take the other registers - the
// player count still arrives in edx where retail puts it in eax - and the copy loop, the rep stosd fill, the call setup
// and the final clamp all follow from that one exchange; the register homes of the arguments decide the whole body,
// and the swap that would fix them is in the caller's argument setup in src/unknown_07a9a0.cpp, which this lane may
// not edit. BLOCKED-BY the caller.
// MiniMax A (11-12): no new form, no lower score (34): the player count still arrives in edx where retail only caller 0x7e210 (src/unknown_07a9a0.cpp) loads it into eax, and the copy loop, the rep stosd fill, the call setup and the final clamp all follow from that one exchange, so the body stands. BLOCKED-BY 0x7e210.
/* whether the players and the extra players joining them can be balanced
   into the teams within the given imbalance; each extra player is a party
   of its own */
// MiniMax A (11-14): no new form, no lower score (34): the player count is tested in edx here and in eax in retail, and
// the copy, the fill, the call setup and the clamp all follow from that one register; retail's caller 0x7e210
// (src/unknown_07a9a0.cpp) hands over the player count in eax, the extra count in edx and the parties pointer in
// ecx: BLOCKED-BY the caller.
// MiniMax H (11-14): no new form, no lower score (34): writing the total as extra_count + player_count compiles to the same bytes, so the count's register is not the body's to choose; retail's caller 0x7e210 (another file, itself at 766) hands the player count over in EAX.
// MiniMax D (11-14): no new form, no lower score (34): the player count is still tested in EDX here and in EAX in retail, and the caller 0x7e210 that hands it over is in src/unknown_07a9a0.cpp: BLOCKED-BY the caller.
// MiniMax B (11-13): no new form, no lower score (34): the player count is tested in EDX here and in EAX in retail, and the copy, the fill, the call setup and the clamp all follow from that one register, which the caller's setup in another file decides.
// MiniMax H (11-12): no new form, no lower score (34); whole-program optimisation passes the player count in EDX
// where retail's only caller (0x7e210, src/unknown_07a9a0.cpp) loads it into EAX, and the copy loop, the rep stosd
// fill, the call setup and the final clamp all follow from that one exchange, so the body stands.
// BLOCKED-BY 0x7e210 (another file).
// MiniMax G (11-11): no new form, no lower score (34); the player count still arrives in EDX where retail's only
// caller 0x7e210 (src/unknown_07a9a0.cpp, out of this lane) loads it into EAX, and the copy loop, the `rep stosd`
// fill, the call setup and the final clamp all follow from that one exchange; this round re-read the diff and the
// count's register is decided by the caller and the body, not by the parameter order or the declarations, so the
// body stands.
// MiniMax R (11-11): no new form, no lower score (34); the player count still arrives in EDX where retail's
// only caller 0x7e210 (src/unknown_07a9a0.cpp, out of this lane) loads it into EAX, and the copy loop, the
// `rep stosd` fill, the call setup and the final clamp all follow from that one exchange; the body, not the
// parameter order or the declarations, decides which register carries the count.
// MiniMax S (11-10): no new form, no lower score (34); the `(short)` fill still moves the player count
// into EAX (7) and with the extra count read first in the sum it still measures 7, so the operand
// order of the sum is not what decides the base register: what is left there is the lea's operand
// order and the narrowing load (191 bytes against retail's 190). Retail's own fill is a dword load
// (`mov eax, dword ptr [esp+0xc]`), so the narrowing form is left out. The permuter run on this
// function was killed by its own time limit and produced no result.
// MiniMax h (11-05): the count roles stay as they are in a local player count used by the sum and
// the copy loop (34), in the sum as `extra + player` (34), as `total = extra; total += player` (34)
// and through a local extra or players (34); only the value-changing `(short)` fill moves the player
// count to EAX (7, and 5 with the clamp's subtraction written in place), which the note below keeps out.
// Retail's sum reads the extra count first and the player count second, and the operand order of the
// sum follows the order the two counts are declared in, so retail's declaration has the extra count
// first: swapping the two declarations here gives 35 and would need the call site in
// src/unknown_07a9a0.cpp to pass (count, groups, player count) instead of its current order.
// MiniMax G (11-06): no new form, no lower score: the register that carries the player count into this
// function is chosen at the call site, and retail's caller 0x7e210 (src/unknown_07a9a0.cpp, out of this
// lane) puts the player count in EAX while our build puts it in EDX; the copy loop, the `rep stosd` fill,
// the argument rotation and the final clamp all follow from that one difference.
// MiniMax H (11-13): no new form, no lower score (34); the player count is tested in EDX here and in EAX in retail, and the copy, the fill, the call setup and the clamp all follow from that one register, so the body stands.
// MiniMax C (11-14): no new form, no lower score (34): the player-count roles are decided in retail's only caller, which is held
// in another file, so the body here stands; the frame agrees and every store, test and call agrees with retail.
// MiniMax I (11-15): no new form, no lower score (34): the player count is tested in EDX here and in EAX in retail, and the copy, the fill, the call setup and the final clamp all follow from that one register, which retail's only caller fixes.
// MiniMax G (11-18): no new form, no lower score (34): the player count is still tested in EDX here and in EAX in retail,
// and that one register decides the copy, the fill, the call setup and the final clamp; retail's only caller fixes it.
// Earlier at 34 (was 34; this second score line is merged into the one above, m3 lane 6 r204): frame 0x48 agrees; from +0x14 the player-count EAX/EDX roles are exchanged
// (retail player count in EAX, extra count in EDX) and flow through the copy, fill, call setup and
// the final clamp's register: our loop temporaries take EDI/EAX (retail EDX/EDI), leaving EDX for the
// player count. The body, not the parameter order or the caller, decides them.
// Round 22: retail's only caller 0x7e210 (src/unknown_07a9a0.cpp) loads the player count
// into EAX and the loop count into EDX before the call; the call to 0x91e30 then keeps its
// arguments in ECX/EDX/EAX (retail) where ours keeps them in EDX/EAX/ECX, the same rotation
// as the two counts, so the exchange reaches the call setup from that out-of-lane caller.
// Tried: result first 34; guarded countdown 45; source/output cursors 67; count parameter reference
// 54; shared existing count 34; staged total 34; capacity lifetime first 34; independent loop
// indices 34; named candidate party 34; descriptive scalar homes 34; independent indices with
// candidate 34; earlier imbalance output 65; standard party maximum in either order 100; standard
// excess maximum in either order 61; both maxima 118; guarded standard fill 55; maxima with fill 119;
// total after copy 74; phase-accumulated total 74; shared party value 73; strict maximum update 35;
// early imbalance 66; explicit excess clamp 46; result from combined tests 67; separate noinline
// declaration 34; with the caller updated, orders (extra, parties, player) 35, (player, extra,
// parties) 34, (parties, player, extra) 34, (parties, extra, player) 35, (extra, player,
// parties) 35; extra-first sum 35; copy before the maximum update 82; parties read back for
// the maximum 75; fill as `while (i < total) parties[i++] = next;` 34; clamp as
// `excess >= 0 ? excess : 0` 34; array and index declared first 34.
// Round 130 (m3 lane 8, fast): the player-count parameter itself as the fill index 34; the maximum
// update as a ternary 34; no total local (sums at each use) 74; open_slots computed after the call
// 87 (170 bytes); 1-7 unused probe locals 34 each
// (diagnostic: the player-count register does not follow the symbol count).
// Round 116: open slots from the sum before the total 71; `party_indices[i] + 1 >= next_party` 35;
// open slots written at their use 87 (170 bytes); next_party declared first 34; capacity as
// `maximum_team_size * team_count` 34. In the all-stack first pass extra count is always loaded
// into EAX (player count into EBX or EDX), which LTCG keeps; retail's roles need player count there.
// parties) 34, (parties, player, extra) 34, (parties, extra, player) 35, (extra, player, parties) 35;
// extra-first sum 35 (34 in round 82); copy before the maximum update 82; parties read back for the
// maximum 75; fill as `while (i < total) parties[i++] = next;` 34; clamp as `excess >= 0 ? excess : 0`
// 34; array and index declared first 34. Round 94: copy then max from the copy 75; fill counted by
// extra count 62 (moves extra count to the stack); clamp as `excess > 0 ? excess : 0` 43; open slots
// from the sum written out 71; `party >= next_party` 81. Screened without a role change: all 60
// declaration orders, local and parameter names, another caller, inline fill/copy helpers, clamp
// spellings. Round 82: total as `extra_count` then `+= player_count` 34; next party declared first
// 34; fill counted down from the top 72 (193 bytes); maximum as a ternary
// (`next > p + 1 ? next : p + 1`) 34, with the operands reversed 35.
// declaration 34; with the caller updated, parameter orders (extra, parties, player) 35, (player,
// extra, parties) 34, (parties, player, extra) 34, (parties, extra, player) 35, (extra, player,
// parties) 35; extra-first sum 35. Round 94: copy then max from the copy 75; fill counted by extra
// count 62 (moves extra count to the stack); clamp as `excess > 0 ? excess : 0` 43; open slots from
// the sum written out 71; `party >= next_party` 81; copy before the maximum update 82; parties read
// back for the maximum 75; fill as `while (i < total) parties[i++] = next;` 34; clamp as
// `excess >= 0 ? excess : 0` 34; array and index declared first 34. Screened without a role change:
// all 60 declaration orders, local and parameter names, another caller, inline fill/copy helpers,
// clamp spellings.
// Round 9: early `return false` when the balance fails 63; `return result && clamp <= maximum` 63;
// fill bound written `player_count + extra_count` 34; open slots computed at the clamp 87; the copy
// as a `while` loop 34 (the listed copy-before-maximum form reran at 82).
// declaration 34; parameter orders (extra, parties, player) 35, (player, extra, parties) 34,
// (parties, player, extra) 34, (parties, extra, player) 35, (extra, player, parties) 35;
// extra-first sum 35; copy before the maximum update 82; parties read back for the maximum 75.
// Round 94: copy then max from the copy 75; fill counted by extra count 62 (moves extra count to
// the stack); clamp as `excess > 0 ? excess : 0` 43, as `excess >= 0 ? excess : 0` 34; open slots
// from the sum written out 71; `party >= next_party` 81; fill as `while (i < total) parties[i++] =
// next;` 34; array and index declared first 34. Screened without a role change: all 60
// spellings. Round 13 (lane 13): retail's clamp tail (`and eax, ecx`: the excess register is the
// destination) comes from the subtraction written in the clamp, e.g. `MAX(0, imbalance -
// open_slots)` (compile-only); in the build it loads the maximum into ECX early and keeps EDX for
// the mask: `MAX(0, ...) <= maximum` 45 (192 bytes), the same through a local 45, as `maximum >=
// MAX(...)` 45, as an `if` clearing the result 45, the `< 0 ? 0 :` form written out 45.
// Separate maximum reduction and guarded memcpy, copy before/after scan, indexed/advancing
// source and if/conditional maximum 93/93/83/83/79/79/88/88. Count register exchange and clamp
// homes remain; original body restored.
// Round 14 (lane 2; fast with 0x91e30): imbalance declared with the other locals at the top and set
// to NONE before the call 34; declared there with its NONE initializer 65 (190 bytes); open slots
// computed just before the call 87 (170 bytes), with imbalance at the top too 87; next_party declared
// after the array and index 34.
// Round 38 (m3 lane 10, fast): the player count arrives in EDX in every form, whatever its parameter
// position; an all-stack compile-only build loads extra count into EAX and player count into EBX.
// Trials: parameters (extra, parties, player) with the caller updated 35 (player count still EDX); the
// fill continuing the copy loop's index 70 (now: player count in ECX, party indices on the stack,
// 0x7e210 781), with that parameter order 70; `result = false;` with the call as the test 82 (204
// bytes); `player_count > i` 34; open slots computed after next_party 34; pre-increment in both
// loops 34.
// Round 55 (lane 12; the one-file LTCG harness of this file reproduces the build exactly): total and open slots
// computed after the copy loop 96 (162 bytes), with the sum written extra first 96; total after the copy loop and
// open slots just before the call 87 (172 bytes); open slots after the fill 87 (170 bytes); `open_slots =
// team_count * maximum_team_size;` then `open_slots -= total;` 34 (same code). In the compile-only all-stack
// first pass player count always takes a callee-saved register (EBX, or EDX/EBP when the sums move) and extra
// count EAX or ECX, never EDX, so LTCG gives player count the leftover EDX.
// Round 135 (lane 4, fast with 0x91e30): `bool result = false; if (balance_teams_by_count(...)) {...}` 82
// (204 bytes); fill bound written `player_count + extra_count` 34 (same code); the party index read once into a
// named local 73; fill as `parties[player_count + i] = next_party` over extra_count 62; no total local (the sum
// written at the open slots, the fill and the call) 74.
// Round 23 (m3 lane 2, fast): the function moved ahead of 0x91e30 34; the maximum updated through a
// forceinline `long *` helper 34 (the address is promoted); `unsigned long` total 35 (`jae`); the fill value
// copied into its own local 34 (propagated); the fill as a pointer walk 63 (199 bytes, no rep stosd);
// `(dword)` on the fill value 34. A permuter run (42 tries) reached 8 only with a value-changing
// `(short)next_party` fill and swapped call arguments. Diagnostic, not keepable: `(short)next_party` in the
// fill alone gives 7 with retail's roles (player count EAX, extra count EDX, every loop register as
// retail); adding the clamp written as `(imbalance - open_slots < 0 ? 0 : imbalance - open_slots)` gives 5
// (left: `lea ebx, [eax + edx]` against `[edx + eax]`, the movsx and its byte). So the roles follow whether
// the rep stosd value is the maximum variable itself (ours) or a separate value loaded at the fill (retail).
// Round 32 (m3 lane 14, fast): the clamp as `if (excess < 0) excess = 0;` 46; `0 > excess ? 0 : excess` 34;
// the next party value named in the copy loop 34; the party value named, stored first, then the maximum
// 75; pre-increment in the fill 34. Compile-only with two dummy leading parameters (all-stack first
// pass): the total first/extra-first/`+=`/open slots first/next party first all load the player count
// into EBX.
// Round 125 (lane 6, fast with 0x91e30): open slots computed first from the sum written out, total after
// (real build) 71, with the sum extra first 71 (player count still EDX; next party then in EAX with a
// cmovle); total and open slots `const` 34; the locals as `int` 34; the excess as `imbalance -=
// open_slots` in place 34 (all three identical code).
// Round 25 (m3 lane 2, fast): extra-first sum with the clamp's subtraction written in place 45 (192 bytes); a
// `short` next_party local 76 (197 bytes); open slots as `team_count * maximum_team_size - player_count -
// extra_count` 71; the last party index tracked from NONE and the fill writing `last_party + 1` 82 (173 bytes);
// the clamp compare as `maximum_imbalance >= (excess < 0 ? 0 : excess)` 35.
// Round 61 (m3 lane 9, fast; the caller's file was on another lane's list, so no parameter orders): the
// clamp as `excess = imbalance > open_slots ? imbalance - open_slots : 0;` then `result = excess <=
// maximum_imbalance;` 65 (205 bytes); the copy bound `i != player_count` 35; open slots as `team_count *
// maximum_team_size - player_count - extra_count` 71; `long i = 0;` with `for (; i < player_count; i++)` 34
// (same code); next_party first, then the total, then `open_slots = team_count * maximum_team_size;
// open_slots -= total;` 34 (same code).
// Round 34 (m3 lane 14, fast): 1-8 initialized unused locals at the top and 1/2/3/5 before the imbalance 34 each
// (same code: the count register exchange is no numbering tie); the fill through a walking `long *slot` 63 (199
// bytes); the clamp named `clamped` 34; the call given `player_count + extra_count` 34; the imbalance declared
// bare and set to NONE before the call 34; the party index read once into `party` 73 (frame 0x40, cmovle).
// Lane 12 r66 (fast, with 0x91e30 matched): the result as `excess < 0 || excess <= maximum_imbalance` 48
// (193 bytes); the maximum as one ternary assignment per party 34 (same code); the fill as
// `while (extra_count-- > 0) parties[i++] = next_party;` 70 (the party list moves to the stack); the
// excess clamped in place in the imbalance output 46; `maximum_imbalance >= (excess < 0 ? 0 : excess)`
// 35. Re-measured: copy before the maximum 82, open
// slots from the sum written out 71, fill counted by the extra count 62, next_party after the array 34.
// Round 114 (lane 8; fast, and a one-file LTCG harness of this file that reproduces 34): the fill as `while
// (player_count < total) parties[player_count++] = next_party;` 34 (same code); parameters (extra_count,
// party_indices, player_count) with the call updated 35, with the clamp's subtraction in place 46, with the
// fill advancing player_count / next_party first / extra-first sum / an independent fill index / the maximum
// as a ternary 35 each, the clamp as `if (excess < 0) excess = 0;` 47, the fill over extra_count 62; fill
// values `next_party + 0`, `| 0`, `-(-next_party)`, `*&next_party`, through a `long const *`, through a
// const-reference fill helper, an `int` or `dword` next_party, a one-field struct: 34 each (same code).
// Diagnostics: `(short)` on the fill value with the clamp's subtraction in place 5, and with extra_count
// declared before player_count (any of three orders) 4, only the `movsx` left: the `lea ebx, [edx + eax]`
// operand order follows the parameter declaration order, not the sum's spelling, and the fill value has to
// be evaluated after the count and destination, which here only a non-leaf value does (a load through a
// register such as `party_indices[0]` is placed last; every local, global or folded form loads first).
// Round 21 (lane 17, fast): `(void)&next_party;` 34 (same code); next_party `volatile` (diagnostic, reverted) 59 with
// the player count still in EDX; total written `extra_count + player_count` with the clamp's subtraction in place
// 45 (192 bytes); a dead `next_party = NONE;` after the fill (diagnostic) 34; the party index named once in the
// copy loop with the array declared first 73; the fill counted down from `total - 1` 72 (193 bytes); open slots
// as the capacity then `-= total` 34; the fill bound `i != total` 35; 1-7 dead temporaries (diagnostic) 34 each.
// Round 276: standard count-based fill with difference/extra count, alone 62/60,
// with excess maximum 82/82, party maximum 118/115, both maxima 116/113.
// Combined scan, original fill and clamp restored; EAX/EDX count ownership remains.
// Round 127 (lane 5, fast with 0x91e30): the copy stored before the maximum update 82 (170 bytes);
// next_party set to 0 just before the copy loop 34; the fill through a block-scoped element pointer 34;
// the clamp as `if (excess < 0) excess = 0;` 46; the fill through a pointer to next_party 34
// (propagated); diagnostics: next_party as a memory-resident one-element array 34 (same code, so
// residency is not what flips the roles), a volatile read at the fill 58 (no rep stosd; reverted).
// Round 48 (m3 lane 10, fast): retail's only caller passes the player count in EAX, the party list in ECX
// and the extra count in EDX. `int next_party` 34; one variable serving as next party and then as the
// call's imbalance output (address-taken, sharing retail's frame-0 slot) 36 (the fill value is still
// loaded first); the extra-first sum with the clamp's subtraction written in place 45 (192 bytes); the fill
// bound `i != total` 35; the maximum test as `party_indices[i] + 1 >= next_party` 35. Re-measured
// (diagnostic, value-changing): `(short)next_party` in the fill 7 with retail's roles.
// Round 279: standard maximum element selection, reduction/copy first, maximum/reverse-minimum
// comparator, if/conditional lower bound: 72/80/84/94/78/87/84/90.
// Original combined scan, fill and clamp restored; count ownership remains.
// Round 21 (lane 17, fast): `(void)&next_party;` 34 (same code); next_party `volatile` (diagnostic, reverted) 59 with
// the player count still in EDX; total written `extra_count + player_count` with the clamp's subtraction in place
// 45 (192 bytes); a dead `next_party = NONE;` after the fill (diagnostic) 34; the party index named once in the
// copy loop with the array declared first 73; the fill counted down from `total - 1` 72 (193 bytes); open slots
// as the capacity then `-= total` 34; the fill bound `i != total` 35; 1-7 dead temporaries (diagnostic) 34 each.
// M292: Raw maximum-party index with strict/named-fill/conditional/inclusive producers,
// original/expression-owned clamp:
// 82/85/82/82/82/85/82/82. Original executable body restored.
// M296: Sixteen-slot shared short/word/byte/char ordinals, then separate short/long,
// long/short, short/short and word/word [79, 79, 78, 78, 79, 76, 79, 79]. Original long induction restored.
// Round 56 (m3 lane 10; one-file LTCG harness, exact here; the first form confirmed --fast): `int next_party` 34; `int
// parties[]` 34; `dword parties[]` 34; `(long)next_party` in the fill 34; next_party declared after the index 34; a
// forceinline fill helper (first, last, value) 34, plain inline 34, (pointer, count, value) 56; a static next_party 60
// (diagnostic); a one-element array 34; next_party read through its own address in the fill 34. Diagnostics
// (value-changing): the fill value `(short)` or `(unsigned short)` 4 (retail roles; left the movsx, `lea ebx, [edx +
// eax]` and the clamp register), `next_party + 1` 38 (retail roles), `(char)` 63, `-next_party` 48, `^ 1` 48, constant
// 5 31, no maximum update 66 (retail roles): the player count gets EAX only when the rep stosd value is a temporary
// computed after the count and destination; a plain variable (register, memory, static, element, inline parameter)
// keeps it in EDX. The all-stack compile-only pass shows the player count in EBX for the plain and the (short) forms
// alike, so it is no proxy for these roles.
// Round 289: One ordered union-domain copy/fill traversal, preserving signed iteration ranges,
// with conditional/logical bounds, maximum comparison directions and named/expression excess:
// 87/73/87/73/87/72/87/72. Original separate loops, full-width values and body restored.
// F321: complementary failure result in bool/byte/word/long storage, with
// conditional-value and branch-owned clamp consumers: 63/63/73/68/90/90/102/96.
// Original combined scan/fill and success-result graph restored; count ownership remains.
// Round 75 (m3 lane 9; one-file LTCG harness, control 34, positional counts): new fill values: pointer cast `(long)(char *)next_party` 34, `(long)(__int64)next_party`
// 34, union member 34, read through its own address 34, 32-bit bitfield 34, one-field struct elements copied whole 34, next_party and the imbalance as a two-element array or two-field
// struct 43/43 (aligned 37), `next_party > 0 ? next_party : 0` 65, a counted walking pointer 43, a copy declared before the loop 34, a copy per iteration 34; loop shapes: braced body 34, while 34,
// guarded do-while (two spellings) 64 (no rep stos), walking pointer to an end 54, `slot != end` 59; next_party declared after the index 34. Parameters on the register three, with the
// entry updated: (extra, list, player) 35, (player, extra, list) 34, (extra, player, list) 35, (list, player, extra) 34, (list, extra, player) 35. The player count stays EDX in all of them.
// Retail's caller loads EAX, ECX, EDX in that order; the 35s are `lea ebx, [edx + eax]` with no role change.
// Round 38 (lane 17, fast with 0x91e30): local names as a tie-break for the roles (same-size slots are
// ordered by name): extra_count renamed `requested_count` (sorting after player_count) 34; next_party
// `unused_party` 34; parties `party_list` 34; total `combined_count` 34; i `index` 34 (same code each).
// Round 144 (m3 lane 6, fast with 0x91e30): the fill through `long *extra_parties = &parties[player_count]` over
// extra_count 67 (191 bytes); the clamp as an if/else of two results (`0 <= maximum` / `excess <= maximum`) 55 (199
// bytes); `open_slots >= imbalance ? 0 : imbalance - open_slots` 65 (205 bytes); the imbalance lifted to the open
// slots (`if (imbalance < open_slots) imbalance = open_slots;`) then `imbalance - open_slots <= maximum` 45;
// re-measured: total and open slots after the copy loop 96 (162 bytes).
// Round 200 (m3 lane 3, fast): clamp `(excess > 0 ? excess : 0)` 43, `(excess >= 0 ? excess : 0)` 34,
// `maximum_imbalance >= (...)` 35; `extra_count + player_count` alone 34; per-loop index declarations
// (`long i` / `long j`) 34. All restored.
// M354: Standard forward/backward input copy before/after maximum reduction,
// branch/conditional maxima 76/76/77/77/76/76/77/77.
// NOT kept: split library-copy ownership misses the native combined scan/fill allocation.
// M356: Reverse combined copy/maximum pass, indexed/cursor, direct/reused sample,
// branch/conditional maximum: 41/41/73/73/64/64/64/64. NOT kept: all regress;
// sampled/cursor forms also raise the caller. Original forward combined pass restored.
// M358: Inclusive maximum-update admission, positive/complementary bool/byte/short/long:
// 34 each. NOT kept: one-use predicates do not match. Original combined scan/fill restored;
// player-count EAX/EDX, late fill-value load and clamp homes remain.
// M364: Combined copy/maximum selection by input/output element pointer or slot ordinal,
// branch/conditional producers: 116/116/96/96/120/120/98/98. NOT kept: no exact native
// fill/count ownership; original scalar maximum, loops and complete body restored.
// Y581: Standard trivial construction fill, difference/extra count and total/extra
// endpoints, original excess 67/66/66/66; expression excess 70/69/69/69.
// NOT kept: all regress and grow to 196/198 versus native 190 bytes; original
// combined scan, assignment fill, clamp, includes and full body restored.
// B447: Complete copy/maximum/fill boundary, pointer/actual-array reference,
// forced inline consuming total 34/34, returning computed total 71/71; ordinary
// inline 144/144/143/143. NOT kept: no exact match; ordinary providers stay called.
// Original complete body restored; frame/count/fill-value and clamp roles remain.
// Round 91 (m3 lane 9, fast with 0x91e30): open slots from `team_count * maximum_team_size - (player_count +
// extra_count)` with the total declared after 71; that with the fill bound and the call written `player_count +
// extra_count` (no total local) 74; the copy through a `long const *` to the element 34 (same code); the tail as
// `imbalance -= open_slots; if (imbalance < 0) imbalance = 0;` 46; the fill under `if (extra_count > 0)` 74 (198
// bytes); a `long const` of the index plus one named for the maximum and the copy 87 (169 bytes).
// Round 75 (m3 lane 11, fast with 0x91e30): the subtraction in place, `imbalance -= open_slots;` with the clamp
// on `imbalance`, 34; parameters (extra_count, party_indices, player_count) as the caller's setup order shows,
// definition, declaration and the call in 0x7e210 changed together, on that 35 (the `lea` operands then as retail,
// player count still EDX; 0x7e210 stays 766); diagnostics on that: `(short)` on the fill value 6 (191 bytes, roles
// as retail), then the clamp as an excess local 6, `if (imbalance < 0) imbalance = 0;` 19, `imbalance >= 0 ?
// imbalance : 0` 6, the clamp assigned back, `imbalance = imbalance < 0 ? 0 : imbalance;` then the compare, 4 (only
// the movsx: the `and eax, ecx` order comes from assigning the clamp to the value's own variable); the same without
// the cast 46 (192 bytes); that clamp assignment alone with the original order 45 (192 bytes); an early `return
// false` for a failed count balance 63 (203 bytes). The real build agrees with round 114's harness: the open
// question is still a natural fill value that is evaluated after the count and destination.
// P382: Positive terminal balance result in char/signed-char/byte/short/word/int/long/
// dword: 47/47/47/64/64/61/61/61. NOT kept: all lengthen to 195-205 versus 190,
// count-register exchange and first +0x14 remain; original Boolean result and full body restored.
// MiniMax H (11-11): no new form, no lower score (34); the player count is tested in EDX here and in EAX in retail, and the register it arrives in is fixed by the caller's parameter order: retail's caller 0x7e210 hands over the player count in EAX, the extra count in EDX and the groups pointer in ECX, so retail's parameter order is (player count, extra count, parties pointer) and the call site is in another file.
// MiniMax E (11-08): no new form, no lower score: the player count is tested in edx here and in eax in retail, and which register holds it is fixed by the caller's parameter order.
// P391: Limit-based acceptance (nonnegative maximum and excess within it), both test
// priorities with bool/byte/short/long results: 53/69/82/78/53/69/82/78. NOT kept:
// all lengthen to 197-217/190; original clamp, Boolean result and full body restored.
// Round 139 (m3 lane 7, fast with 0x91e30): the fill loop written after `long imbalance = NONE;` 37 (the NONE store moves
// ahead of the fill's test; the fill value is still loaded first); `register long next_party` 34 (same code); `long const`
// player and extra count parameters 34 (same code); the excess as `long excess = imbalance; excess -= open_slots;` 34 (same
// code); the fill counted down over the extra count, `parties[total - i]`, 72. Re-measured: the maximum as one ternary
// assignment 34, the fill through a walking pointer to an end 63 (199 bytes), the clamp assigned back to the imbalance 45
// (192 bytes). The player count stays EDX in each.
// P400: Repeated live input-cell reference/pointer with inclusive/strict branch and
// inclusive/complementary selection maxima: 34/35/34/34/34/35/34/34. NOT kept:
// no exact count/fill/clamp allocation repair; native 0x48 frame and 190-byte extent
// remain. Original complete body, direct input reads and scalar maximum restored.
// M3 lane 5 r167 (fast with 0x91e30; base 34, aligned 23, masked 2: only register roles are left): the copy as a
// `while` loop with the maximum as one ternary 34; the extra-first sum with the clamp as `excess >= 0 ? excess : 0` 34;
// per-loop `long i` declarations with the extra-first sum 34; the maximum as one ternary with the fill bound written
// `player_count + extra_count` 34; `long const` total and open slots with the copy as a `while` loop 34. Re-measured:
// the clamp as `if (excess < 0) excess = 0;` 46; next_party first with open slots as the capacity then `-= total` 34;
// an early `return false` (here with the clamp assigned back to the imbalance) 63 (203 bytes). All restored.
// m3 lane 3 r227: both builds keep next_party at frame+0; the only difference is the entry convention (player
// count EAX in retail, EDX here), which follows the first pass's order for the rep stosd operands: ours loads the fill value
// before the count and destination (`mov eax, [esp + 0xc]` first), retail after them, so retail's player count can live in EAX
// until `sub ecx, eax`. Every natural fill/maximum/clamp form is listed above at 34 or worse; only value-changing fill values
// move the load, and the caller 0x7e210 (src/unknown_07a9a0.cpp) is outside this round's files. New (fast): next_party scoped to a
// block holding both loops 34; next_party and the index in that block 34 (same code). No other untried natural form is left.
// Round 149 (m3 lane 8, fast with 0x91e30/0x7e210): the copy loop forms `party + 1` once per pass (`lea edi, [edx + 1]`)
// in retail as here, so a running largest index filled with `largest + 1` is not retail's. Combinations, all 34 with the
// player count still in EDX: the extra-first sum with next_party declared first, with the fill as `while (i < total)
// parties[i++] = next_party;`, with the subtraction in place (`imbalance -= open_slots;`); next_party declared first with
// the subtraction in place; the `while` fill with the subtraction in place.
// Round 76 (m3 lane 14, fast): the fill counted down over the extra count 70 (diagnostic: the extra count then goes
// to the stack); the clamp assigned back to the imbalance with an extra-first sum 45 (192 bytes); next_party as a
// dword 35 (same roles); the copy bound as `player_count > i` 34 (same code); open slots computed just before the call
// 87 (170 bytes). A /Gd compile-only harness of this body (all-stack first pass) loads the extra count into EAX in
// all 13 spellings screened (sums, total/open-slot placement, fill forms, signature orders), but it does not show the
// role change the `(short)` fill gives in the real build, so it cannot screen this cause. The countdown fill, the clamp
// assigned back, the dword next_party and the open slots before the call re-measure listed forms; new: the copy bound
// form above and one loop over the total that copies below the player count and fills above it 83 (174 bytes). No
// untried natural form left in this note's lists.
// Round 105 (m3 lane 16, compile-only `/O2 /Ob1 /arch:SSE /Gd` first pass, the all-stack pass LTCG takes register
// arguments from): next_party takes EAX there because the `rep stosd` fill wants its value in EAX, so the player count
// goes to callee-saved EBX and LTCG then gives it the leftover EDX, with the extra count (loaded into EAX first)
// keeping EAX. A `while` copy loop, the imbalance declared first and an early `return false` keep that (EBX); a
// named party value moves it to EDX and the fill counted over the extra count to EBP (both listed, 73 and 62). Retail
// needs the player count loaded into EAX in that pass, which only the value-changing `(short)` fill gives.
// Round 184 (m3 lane 4, fast): the copy through an output cursor (`*party++ = party_indices[i]`) 78 (175 bytes);
// through an input cursor alone 77 (172 bytes); that cursor with the fill through a walking pointer 64; the output
// cursor continued by the fill over the extra count 86 (173 bytes); the total as `player_count` then `+= extra_count`
// 34 (same code); re-measured: the fill through a walking pointer 63 (199 bytes). No untried natural form is left in
// this note's lists; the player count still arrives in EDX.
// M3 lane 16 r108 (fast with 0x91e30; register-masked aligned 4: the copy loop's store/counter-reload order and the
// fill value's load, both from the player count's EDX/EAX role): the party array declared first 34 (same code; the
// listed "array and index declared first"). Every other candidate checked against this note was already listed; no
// untried natural form found.
// Round 154 (m3 lane 8): round 114's one-file LTCG harness refreshed from the current file reproduces 34 (190/190
// bytes). Grepped this note for the remaining spellings (strict and inclusive maximum updates, the copy through
// memcpy, fill helpers, the fill continuing the copy loop, declaration orders): all are listed, and no existing
// dword-fill helper exists to call.
// No untried natural form left; the cause stays the fill value loaded before the count and destination.
// MiniMax A (11-13): no new form tried this round, no lower score (34): the player count is still tested in EDX
// here and in EAX in retail, and the copy, the fill, the call setup and the clamp all follow from that one
// register; retail's caller 0x7e210 hands over the player count in EAX, the extra count in EDX and the parties
// pointer in ECX, so the register that decides this is fixed by the caller's setup in src/unknown_07a9a0.cpp:
// BLOCKED-BY the caller.
// Round 244 (m3 lane 3, fast with 0x91e30/0x7e210): the maximum update as `if (party_indices[i] >= next_party)` 81 (169
// bytes); as `if (!(next_party > party_indices[i] + 1))` 34 (same code); `bool result = false;` declared first and
// assigned from the call 34 (same code); that with the clamp assigned back to the imbalance 45 (192 bytes); the caller's
// setup order (EAX, ECX, EDX: player count last-declared) as parameters (extra_count, party_indices, player_count) with
// the call in 0x7e210 and its declaration changed together, plus the result declared first, 35. All restored.
// MiniMax C (11-15): no new form, no lower score (34): the two register arguments are the player count and the extra count, and
// this build puts the extra count in EAX and the player count in EDX where retail puts the player count in EAX; writing the sum
// the other way round (`extra_count + player_count`) leaves the machine code exactly as it was, so the choice is not the operand
// order's, and the swap cannot be made here because the caller in src/unknown_07a9a0.cpp passes the two values by position:
// BLOCKED-BY the caller.
// MiniMax S (11-15): no new form, no lower score (34): the player count is still tested in edx where retail tests
// it in eax, and the copy, the fill, the call setup and the final clamp all follow from that one register; under
// whole-program optimization the register home is fixed by the caller's inlined copy, and that caller is in another
// file, so the difference is not reachable from here.
// M3 lane 13 r99 (fast with 0x91e30): the total and open slots computed after the copy loop 96 (162 bytes); next_party
// declared before the total (a /Gd harness then loads the extra count into ECX) 34 (same code); the two loops with their
// own for-scoped indices 34 (same code); the copy stored first and the maximum read back from the copied element 75;
// the highest index tracked from NONE and the fill value `highest_party + 1` 82 (173 bytes, frame 0x44). Original restored.
// MiniMax C (11-16): no new form, no lower score (34): the first and third register-carried counts still reach the callee in the
// MiniMax C (11-16): opposite eax and edx roles, and the definition-plus-call-site convention that decides them is held in
// MiniMax C (11-16): src/unknown_07a9a0.cpp, a file this lane may not edit.
// MiniMax D (11-16): no new form, no lower score (34).
// M3 lane 5 r191 (fast with 0x91e30/0x7e210): the fill value read through `long const &fill = next_party;` 34;
// a redundant `if (0 < player_count)` around the copy loop 34; `if (player_count < total)` around the fill 34; the
// maximum updated through `long &largest = next_party;` 34; that reference also as the fill value 34 (all the same
// code, the player count still in EDX). Retail's caller sets up EAX (player count), ECX (parties), EDX (extra
// count) last, so the setup order points at (extra_count, party_indices, player_count), listed at 35.
// MiniMax R (11-17): no new form, no lower score (34): the first and third register-carried counts still reach the callee in the opposite eax and edx roles, and that order follows the caller's register home in src/unknown_07a9a0.cpp; a permutation run this round found nothing (34).
// MiniMax S (11-17): no new form, no lower score (34): the player count is still tested in edx where retail
// tests it in eax, and the copy, the fill, the call setup and the final clamp all follow from that one
// register; retail's caller 0x7e210 hands the player count over in eax and the extra count in edx, so the
// register home is the caller's, in src/unknown_07a9a0.cpp, which this lane may not edit:
// BLOCKED-BY the caller.
// M405: First/last extra slot seeded, then loop/standard fill/counted fill/scalar copy from it.
// Scores 80/61/61/80/80/74/61/80. NOT kept: ties or regressions; original body restored.
// MiniMax A (11-17): no new form tried this round, no lower score (34): the two counts still swap roles (this build tests edx and keeps the running count in eax where retail tests eax and keeps it in edx); both arrive in those registers from the caller 0x7e210, whose body lives in src/unknown_07a9a0.cpp, which this lane may not edit. BLOCKED-BY 0x7e210.
// M3 lane 4 r213 (fast with 0x91e30, MATCH each run, and the caller 0x7e210; control 34, difflib-aligned 23 exact / 2
// masked). Nothing kept. The parameters as (extra_count, party_indices, player_count) with the caller's declaration and
// call changed together re-measured 35: only the sum's `lea` operands turn round, the player count still arrives in EDX
// and the extra count in EAX, so in this build the incoming registers follow the parameter, not its position. On that
// order: the sum written extra first 35 (same code); the fill as a `while` from `i = player_count` 35 (same code); the
// fill through a pointer walk 64 (199 bytes); the fill continuing the first loop's index 70; the fill counted from
// zero to `total - player_count` 52 (192 bytes), to `extra_count` 62. (Diagnostic, reverted) the fill made a
// non-constant store so no `rep stosd` is formed, on either parameter order, 76 with the player count still in EDX:
// the fill's EAX is not what keeps the player count out of EAX. Still BLOCKED-BY 0x7e210 (src/unknown_07a9a0.cpp):
// retail's call loads the player count into EAX after the pushes and copies the loop's count to EDX last; ours loads
// the player count into EDX between the pushes and copies the count to EAX last.
// M3 lane 1 r127 (fast with 0x91e30, MATCH each run, and 0x7e210; control 34): the copy stored ahead of the maximum update
// 82 (170 B); the player count read through `long const &copied` for both loop bounds 54 (the reference puts it on the
// stack); the parameters as (player_count, extra_count, party_indices) with the caller's declaration and call changed
// together 34 (identical code: the incoming registers follow the parameter, as r213 found for the setup order); the total
// written out at its three uses 74; the maximum test as `party_indices[i] + 1 >= next_party` 35. All restored.
// M3 lane 12 r146 (fast with 0x91e30 and 0x7e210; control 34): a local cursor over the party list (the parameter no
// longer stepped) 77 (172 bytes); `party_indices[i] + 1` named once for the test and the store 34 (same code); the
// excess written against the capacity (`imbalance - (capacity - total)`) 73; the excess as `imbalance + total -
// team_count * maximum_team_size` with no open-slot local 87 (170 bytes); `bool result;` declared before its
// assignment 34. A `/Gd` first-pass compile of each (and of the copy guarded by `if (0 < player_count)`, the fill
// guarded by `player_count < total` or `0 < extra_count`, and the file without `/arch:SSE`) still loads the extra count
// into EAX and keeps the player count in EBX, where LTCG then gives it EDX.
// M3 lane 3 r273 (fast, and a one-object link-time screen of this file that reproduces 34 and round 23's `(short)` fill 7):
// the fill as `while (i < total) parties[i++] = next_party;` 70; counted down from `total - 1` 72 (193 bytes); screen: the
// fill over its own index `j` and through `long const *value = &next_party` 34 (same code), counted by extra_count worse; a
// standin caller with other argument sources leaves the roles as they are (the body decides them). Diagnostics on the fill
// value: `next_party + 1`, `<< 1`, `(word)`, `(short)` and `party_indices[0]` give retail's roles; `& 0xffff`, `| 1` and a
// stack parameter do not, so retail's plain dword load of the fill value still needs a natural form evaluated after the
// count and destination.
// M3 lane 6 r204 (fast with 0x91e30, MATCH each run, and 0x7e210 871; control 34, register-masked aligned 2). Nothing kept.
// The count parameters reused: the fill stepping the player count itself, `for (; player_count < total; player_count++)`
// 34 and as a `while` with `parties[player_count++]` 34 (same code); the total kept in the extra count (`extra_count +=
// player_count;`) 27 at 190 bytes, but with `mov ebx, eax; add ebx, edx` for retail's `lea` and the roles unchanged
// (register-masked aligned 5 against 2: a positional gain, not kept); that with the stepping fill 27 (same code); the
// total kept in the player count with a `copied` local for the two loop bounds 51 (192 bytes); the fill counted down on
// the extra count (`while (extra_count-- > 0) parties[player_count++] = next_party;`) 62. The three register parameters
// in retail's call-site order (extra_count, party_indices, player_count) placed at each position among the seven stack
// parameters (before team_count, after it, after maximum_team_size, after flag_parties, after flag_maximum, after
// use_parties, last; definition, the caller's declaration and its call changed together each time): 35 in all seven
// (`lea ebx, [eax + edx]`, the player count still in EDX; 0x7e210 871/880/880/880/873/873/884), so a stack parameter's
// place does not move the arrival registers here. The maximum written through `long *largest = &next_party` 34, the
// fill read through it 34, both 34 (same code; a pointer to a whole local in any case). Diagnostics, reverted: the
// `(short)` fill re-measured 7 on this order and 6 on (extra_count, party_indices, player_count) (roles as retail, only
// the `movsx` and the jump over it left); next_party's address stored in a volatile pointer (a true memory variable)
// keeps the player count in EDX with the same fill code, so it is not next_party's storage that decides the roles: with
// a plain fill value the load takes EAX at the top of the fill block and the player count cannot have it, and only a
// fill value that is computed (the conversion) leaves EAX to the player count. No value-preserving natural form of
// that was found.
// MiniMax H (11-19): no new form, no lower score (34): the earlier rounds' notes record that the register this
// function's parameters arrive in follows the caller 0x7e210, which is in another file and outside this lane, so the
// remaining difference in the body is not reachable from here; the forms tried by the earlier rounds are recorded
// above and none of them moves this body.
// M3 lane 10 r133 (fast with 0x91e30 MATCH and 0x7e210 871 each run; control 34): the entry named once (`long party =
// party_indices[i];` for the test, the maximum and the copy) 73; next_party declared ahead of the total 34 (same code);
// the clamp as `if (excess < 0) excess = 0;` 46; the clamp as `excess > 0 ? excess : 0` 43; each loop with its own
// `long i` 34 (same code). First-pass (/Gd compile-only) screen: the player count stays in EBX (the maximum takes EAX
// with cmovle) for the declaration order and the sum order; the named entry moves it to EDX and the party list to EDI.
// Still BLOCKED-BY 0x7e210 (src/unknown_07a9a0.cpp, another lane's file this round).
// M3 lane 13 r130 (fast with 0x91e30 MATCH and 0x7e210; control 34). Diagnostics, reverted: one more unconditional
// player-count use (a store into the last slot) 40, two more 44 (193 bytes), one more extra-count use 29 (191 bytes; the
// extra count then moves to EDI after arriving in EAX): the arrival registers do not follow reference counts here (the
// player count stays in EDX in all three). Natural: open slots written against both counts (`team_count *
// maximum_team_size - player_count - extra_count`) 71; the fill under `if (0 < extra_count)` 74 (198 bytes; the extra
// count then stays on the stack); that with the fill bound written `player_count + extra_count` 74 (same code); the
// fill value in a `long const` local declared after the copy loop 34 (same code). Nothing kept; the cause stays the
// fill value's load ahead of the count and destination, as the rounds above describe.
// M3 lane 1 r138 (fast with 0x91e30 MATCH and 0x7e210 871 unless given; control 34): the copy stored first and the maximum
// taken from the copy (`parties[i] + 1`) 75 (0x7e210 879); the maximum test as `next_party - 1 <= party_indices[i]` 53
// (next_party then held in EAX through the copy loop); the copy first with the maximum as one ternary on the copy 75
// (0x7e210 879); the strict test `next_party < party_indices[i] + 1` 35; `party_indices[i] >= next_party - 1` 53. The
// player count still arrives in EDX in every form. All restored.
// M3 lane 12 r163 (H2M_FAST with 0x91e30 MATCH, 0x7e210 871; control 34): `party_indices[i] + 1 >= next_party` 35; an
// early `return false` after the count call with the clamp returned directly 63 (203 bytes); open_slots from
// `player_count + extra_count` with total named after it 71; imbalance declared at the top 66; the equivalent test
// `party_indices[i] >= next_party` 81 (169 bytes). The player count still arrives in EDX in each.
// M3 lane 11 r145 (H2M fast with 0x91e30 MATCH and 0x7e210 871 each run; control 34): an inline setter shared by the
// copy and the fill (`parties[i] = party`) 34; an inline getter for `party_indices[i]` at its three reads 34 (same code
// each: the inline parameter is a plain variable, so the fill value still loads first); a by-value inline fill helper
// (party, first, last) as a pointer `while` 63 (199 bytes); the capacity named before the open slots 34; the call's
// count from a local copy of the total 34 (same code). The player count still arrives in EDX.
// M3 lane 6 r224 (H2M_FAST with 0x91e30 MATCH; control 34): the fill value `abs(next_party)` (never negative) 57 (195 B);
// the scan and copy in a forced-inline helper returning the next party 34 (same code); the clamp in a named local 34
// (same code); the copy loop reading through the stepped party-list pointer 82 (172 B); the fill through a slot pointer
// from the copy's end (`*slot++ = next_party`) 35. Still BLOCKED-BY 0x7e210.
// M3 lane 12 r169 (h2m fast with 0x91e30 MATCH and 0x7e210 871; control 34): the maximum as a ternary assignment 34; the
// copy loop as a `while` 34; the entry plus one named once with the ternary maximum 34; the clamped excess named before
// the comparison 34 (same code each); the fill counted down from `player_count + extra_count - 1` 72 (193 B); the copy
// bound as `i != player_count` 35. A /Gd first pass keeps the player count in EBX for all of these and for the `(short)`
// fill too, so it does not model the real build's flip. Still BLOCKED-BY 0x7e210 (its file is another lane's this round).
// M3 lane 6 r224 (H2M_FAST with 0x91e30 MATCH; control 34): the fill value `abs(next_party)` (never negative) 57 (195 B);
// the scan and copy in a forced-inline helper returning the next party 34 (same code); the clamp in a named local 34
// (same code); the copy loop reading through the stepped party-list pointer 82 (172 B); the fill through a slot pointer
// from the copy's end (`*slot++ = next_party`) 35. Still BLOCKED-BY 0x7e210.
// M3 lane 16 r176 (H2M_FAST with 0x91e30 MATCH and 0x7e210 871 each run; control 34): the copy loop under a redundant
// `if (0 < player_count)` 34; the fill under `if (player_count < total)` 34; both guards 34 (the real build, not a first
// pass; same code each); the fill value through a no-op conversion, `(dword)`, `(int)` and `(unsigned int)` 34 each (same
// code: only a conversion that emits an instruction moves the load after the count and destination). Still BLOCKED-BY 0x7e210.
// M3 lane 1 r159 (H2M_FAST with 0x91e30 MATCH; control 34): the largest party tracked from NONE with the fill `largest +
// 1` 82 (173 B); the fill continuing the copy loop's index (`for (; i < total; i++)`) 70 (next_party then held in a register
// with cmovle); the parameters in retail's call-setup order (extra_count, party_indices, player_count; definition, the
// caller's declaration and its call) re-measured 35, on it the fill counted by extra_count (`parties[player_count + i]`)
// 62, and the total as `extra_count + player_count` with the entry named once and copied first 76. The player count still
// arrives in EDX: the fill value is still loaded ahead of the count and destination. Body unchanged.
// M3 lane 8 r242 (fast screen with 0x91e30 MATCH; control 34). Allocator reading: the player count is coloured second and
// sees EAX with a conflict score of 1 (EDX 0), and the only fixed EAX use in its range is the fill's value, so the
// conflict is the whole fill operation, not the order of its operands in the code. Forms: the fill through a pointer
// stepped from the first extra slot to the end 63 (199 B, no rep stosd); the entry named once for the test, the maximum
// and the copy 74; the fill bound written `player_count + extra_count` 34 (same code); the fill counted by the extra
// count into `parties[i + player_count]` 62. Body unchanged.
// M3 lane 16 r195 (H2M fast with 0x91e30 MATCH; control 34). Allocator reading: the player count (priority 63) takes EDX
// because EAX carries a conflict score of 1 from the fill block's plain load of next_party into EAX (in code-generation
// order the fill computes its count and destination first and loads the value last; the scheduler hoists the load only
// because EAX is free), so the arrival register follows this body's own allocation, not the caller's setup. A forced
// pick of the player count into EAX gives 3 (a forced-ranking search): one pick plus two operand orders. With
// `(short)next_party` (diagnostic, restored) the load becomes a sign-extending move, the score goes and the player count
// takes EAX (7: total's lea and the clamp's `and` operands left). Forms: the fill value through a `long const &` 34; the
// fill on its own counter 34; the fill as a `while` storing `parties[i++]` 34 (same code each); total written out at
// each use 74; the copy written in both arms of the maximum test 51 (next_party becomes a register candidate). Body
// unchanged.
// M3 lane 6 r251 (H2M_FAST with 0x91e30 MATCH; control 34). Allocator reading: the player count is coloured second
// and sees EAX at score 1 (EDX 0) because next_party (pass-1 priority 42, cost 12) is still pending with the fill's EAX
// preference (the fill stores next_party itself); a forced-ranking search: next_party's first-pass cost set to 0 gives
// 3 (the player count takes EAX; the total's `lea` and the clamp's `and` operands left), player-count priority moves
// leave 34. Diagnostics, reverted: `(short)` on the fill value drops that point; next_party's address in a volatile
// pointer keeps it a first-pass candidate. Forms: the fill through a pointer to the first extra slot counted by the
// extra count 67 (191 B); a `slots` pointer for the copy, the fill and the call 34 (same code); the fill bound `total >
// i` 35; `total` and `open_slots` const 34; the maximum test as `!(next_party > party_indices[i] + 1)` 34 (same code).
// Body unchanged.
// With the original 0x48 frame, the player count still arrives in EDX. A suffix-only maximum over the input/copied roster 86/87,
// first/last copied player seeding the source/destination maximum 109/72/110/84, separate no-extension copy by loop/memcpy 83/83.
// Score 34 on r1132. Retail and the rebuild agree on the roster and return in 2295 controlled-callee
// cases. With the actual solver on r1129, 1936 successful cases agreed on every player assignment and
// the other 2024 failed in both images. The first byte difference is still at +0x14 (player count).
// Copy-loop countdowns 34, distance to end 45, broadcasting the first or last extra slot 80 each.
// GB r48 (fast with 0x91e30 MATCH throughout; control 34, 190/190 B, +0x14): per-element memcpy in fill 34, in both loops 34,
// memcpy into fill temp 34, memset/placement-new zero init of next_party 34/34, char-pointer deref at fill 34, arithmetic/bitwise
// identities (*1, /1, >>0, ^0, &-1, ~(~x), (x+1)-1, +(i-i), +zero, ==0 ternary) 34 each, value max helper 34, inline identity
// wrapper 34, out-pointer copy helper 34, paired ref copy+fill helpers 34, whole-body forced-inline helper 34, constructor/method
// next_party wrappers 34/34, element-assigning parties wrapper 34, enum next_party 34, dword team params 34, const-ptr param 34,
// if/else self-assign 34, i+=1 34, empty-inc copy/fill for 34/34, body-in-inc fill 34, comma copy 34, <= ternary copy 34, local
// dst pointer/ref 34/34, embedded total 34, -total+cap 34, zero+two adds 34, late open_slots 34, early uninit imbalance 34,
// extra+player fill bound 34, excess>=0 assigned back 34; slot-ptr fill 35; thiscall method 46; if(excess>max) false 48;
// template fill_slice (stays out of line) 51; std::fill_n (out of line) 52; i<=total-1 fill 51; offset-base fill 51; copy
// continue 51; next_party+parties wrapper (either order, breaks rep stosd) 58/58; next_party-party<=1 62; result&&clamp 64;
// open_slots two subs 71; open_slots CSE sum 71; i<=player_count-1 copy 71 (195 B, moves player_count to EAX with plain dword
// load because player_count-1 kicks party_indices to stack/EDX); copy-before-next in if/else 72; total-i>0 fill 72; dual
// next_party+fill_party 73; candidate-1 copy 87; next_party>=0 ternary 71 (player_count EAX), player_count>0 ternary 61 (EAX),
// i>=0 ternary 73. Diagnostics (reverted): non-SROA float/byte-zeroed next_party (48/73), escaping 2-slot array (43), volatile
// zero init (46), /O2 /arch:SSE /Gr without /Ob1 (34), tautological fill ternaries (72/61), and sole-caller LTCG links without
// stand-in in both link orders all confirm player_count stays EDX whenever the fill operand is a direct symbol and EDX is free.
// Body unchanged at 34.
// M3 lane 15 r171 (fast screen with 0x91e30 MATCH; control 34). Allocator reading: the player count (priority 63) sees
// conflict scores EAX 1, EDI 1, EDX 0 and takes EDX; registers are tried in the order EAX, ECX, EDX, so a pending EDX
// preference across the player count's range (entry to the fill) would tie the scores and give it EAX. Forms: the
// party array declared first 34; next_party declared first 34; the loop index declared first 34; the result declared
// `false` at the top and assigned from the count call 34 (same code each); the clamp as `excess > 0 ? excess : 0` 43.
// M3 lane 14 r184 (H2M_FAST with 0x91e30 MATCH and 0x7e210 871; control 34). Allocator reading as above (EAX 1, EDI 1,
// EDX taken); a forced-ranking search's best is the one pick of the player count into EAX (3), and no priority move of
// the player count, open_slots or the loop pointer changes the code. Forms: the copy loop as a `do`/`while` under
// `if (i < player_count)` 59 (the rotated down-counter loop is lost); the fill as a `do`/`while` under `if (i < total)`
// 68 (193 B); the loop index `short` 79; `dword` 36 (unsigned compares); the total built as `total = player_count;
// total += extra_count;` 34 (same code). Body unchanged.
// M3 lane 12 r218 (fast screen with 0x91e30 MATCH; control 34). Allocator reading: the player count (priority 63)
// sees EAX 1, EDI 1, EDX 0 and takes EDX; with the party list declared first the scores are the same, so the
// parameters carry no convention preference of their own; a forced-ranking search over the player count and the copy
// loop's party value and party + 1 (12 decisions) finds nothing under 34. Forms: the copy stored ahead of a ternary
// maximum 82; a ternary maximum ahead of the copy 34 (same code); the copy first with the maximum read back from
// `parties[i]` 75; the ternary maximum written `p + 1 >= next_party ? p + 1 : next_party` 35; the next party value
// named once and used twice 34 (same code); the fill guarded by `if (extra_count > 0)` 74. Body unchanged.
// LEAD (forced decision, not source): the player count ranked 45, between the copy loop's party value (48) and
// next_party (42), gives 3 with retail's roles (the party value then takes EDX, party + 1 EDI, the count EAX); ranked
// 41 it gives 62 and 30 gives 71, so the count needs 16 to 20 fewer points with every other rank kept. Its 63 is
// B1 +56 (two references in an entry block that references 14 candidates, the ten parameters among them), B2 +10,
// B8 +4, B9 +16, less 23 over the loop blocks. Redundant guards around the copy loop, the fill or both 34 (same code).
// M3 lane 8 r267 (fast with 0x91e30 MATCH and 0x7e210 871; control 34). Allocator reading: the count must be coloured after
// the total (58) and the party value (48) as well, or it takes EBX; its own references in the preheader and the fill are
// the only ones the total lacks, so a shared change (more blocks or candidates in the loop) cannot reorder the two. A
// forced-ranking search over 60 decisions again finds only the count's pick (3). Forms: open_slots typed `dword` 34; the
// clamp assigned back on the excess local (`excess = excess < 0 ? 0 : excess;`, then the compare) 34; the party list read
// through a `long const *source` alias 34; the first two together 34; the last two together 34 (same code each).
// M3 lane 16 r223 (fast screen with 0x91e30 MATCH; control 34). LEAD: retail's 0x7e210 sets up eax (player count),
// ecx (party list), edx (extra count), so last-to-first the declared order is (extra_count, party_indices,
// player_count). Measured on this body (the definition's names exchanged): 35 unforced, 2 with the count's pick into
// EAX as the one forced decision (the total's `lea` then right). That order plus the clamp in one expression without
// the excess local (`(imbalance - open_slots < 0 ? 0 : imbalance - open_slots) <= maximum_imbalance`) is 46 unforced
// (192 B) and a byte match with that one forced decision; a forced-ranking search on it (146 decisions) has exactly
// two byte matches: the count's pick, or `next_party` kept out of the first colouring pass (its fill store gives the
// count's EAX its conflict; a diagnostic fill from a stack parameter gives the count EAX and scores 1). Clamp
// spellings with the order and the forced pick: `0 > excess ? 0 : excess`, `!(excess < 0) ? excess : 0`, `excess >= 0
// ? excess : 0`, assigned back on excess, a named clamped value 2 each; `maximum_imbalance >= ...` 3. On the order plus
// one-expression clamp, unforced: next_party declared first 46 or last 46; the party array first 46; the imbalance at
// the top 65; the total as `extra_count + player_count` 46; an early `return false` on the call 64 (203 B); the copy
// before the maximum test 81; the entry plus one named once 46; the fill on its own index 46; the fill counted by the
// extra count 61; open_slots after the fill 85; `party_indices[i] + 1 >= next_party` 47; the maximum as a ternary 46;
// open_slots from both counts 71; the fill read through a `long const *` to next_party 46. Body unchanged.
// M3 lane 4 r304 (screened with 0x91e30 MATCH and 0x7e210 871; control 34). Forms aimed at the player count's entry
// weight (its two entry-block references): the copy bound written `total - extra_count` 72 (first diff +0x0: a
// parameter moves to the stack and next_party takes EAX with `cmovle`); the fill started at `total - extra_count` 72
// (+0x0, the same change); both, so the player count is read only for the total, 64 (191 B). On that last form the
// player count arrives in EAX and the extra count in EDX, retail's roles, which no unforced form in this note had
// reached; the extra count then becomes a register candidate (copied to EDI) and the copy count is computed apart,
// hence 64. Lead: lowering the count's entry weight does flip its arrival register; the missing piece is a form with
// that weight that keeps retail's six uses of the count. On this parameter order, the clamp in one expression
// without the excess local 45 (192 B); that with the total written `extra_count + player_count` 45 (192 B). Body
// unchanged.
// M3 lane 16 r233 (screened with 0x91e30 MATCH; control 34; forms on the r223 lead: the definition's count names
// exchanged and the clamp in one expression, 46 at 192 B). Allocator reading: the player count's priority 63 is entry
// +56, loop preheader +10, fill guard +4 and fill block +16 (its two references there), less 23 over the loop blocks;
// without the fill block's two references it would be 47, inside the 43 to 47 window where lane 12's forced-ranking
// search gave retail's roles, with next_party's turn (42) right after it: so retail's fill most likely reads its start
// through a value the allocator keeps apart from the player count (a copy that is not folded back into the
// parameter), which no spelling here produces. Forms on the lead: the fill on an `int` index of its own 46; the fill as
// `i = player_count; while (i < total) parties[i++] = next_party;` 46; the copy bound through a `copy_count` local
// declared first 46; the party read through a `long const &` 46; the fill stepping the parameter itself 46 (the same
// code each); the party value named once in the copy loop 68 (190 B: next_party moves to EAX with a `cmovle` and the
// count to the stack); the fill continuing the copy loop's index, with the copy loop's test written
// `i != player_count && 0 < player_count` 76 (196 B). Body unchanged.
// M3 lane 6 r287 (fast screen with 0x91e30 MATCH each run; control 34). Forms: a `do {} while (false);` join marker
// at eight places (top of the body, after the total, after open_slots, between the loops, ahead of the copy loop, in
// the copy loop's tail, in the fill body, after the fill) 34 each (same code: the marker folds in straight-line
// code and the block list does not move). Allocator reading: the count's 56 entry points are its two references
// times an entry block that references 14 candidates (the ten parameters, the total, open_slots, next_party and the
// zero); with 10 or 9 candidates there it would rank 47 or 43, inside the window where it is coloured after the copy
// loop's party value. Diagnostics on that number, reverted (the definition only; the caller was not edited): the
// four party values as one by-value record 74 (176 B: next_party takes EAX with a `cmovle`); the two team values
// and the four party values as one record 76 (176 B); the party minimum, maximum and use flag as one record 43
// (190 B, aligned unmatched rows 38, register-masked 4: the total moves to EBP, the count stays in EDX); all seven
// stack values as one record 76 (176 B). The entry block's candidate count does move the roles, but no grouping
// gives retail's, and retail's caller pushes the seven values one by one. Body unchanged.
// M3 lane GA r70 (25 fast trials with 0x91e30/0x91fc0 MATCH and 0x7e210 871; control 34, 190/190 B, +0x14, al=28,
// mk=4): `__cdecl` on main / r223 lead (`(extra_count, party_indices, player_count)` + one-expression clamp) 37 / 44
// (emits `ret` instead of `ret 0x1c`); `__stdcall` on main / r223 34 / 46; on r223 lead: non-const `long *party_indices`
// 46, stack-first parameter orders (`balance_teams`-style before `maximum_imbalance` or all-stack-first, with
// extra-first or player-first) 46 / 46 / 45, `template max_val` 71 (193 B, out-of-line call), inline `raise_max` +
// `clamp_nonneg` 35 (190 B), `c_party_array` wrapper 46, `i - player_count < extra_count` fill bound 78 (198 B),
// `extra_count + player_count` fill bound 46, `open_slots` before `total` 71, `return balance_teams_by_count(...) &&
// clamp` (no `result` local) on r223 / main 68 / 67 (207 B), retail TU order (`0x91e30, 0x91f00, 0x91fc0`) 46, guarded
// copy loop 46, `MAX` macro for both 46, `dword next_party` 46, `party_slots` alias 46, `long` bool params in both
// `0x91e30` and `0x91f00` 46 (breaks `0x91e30`), flag diagnostics `/O2 /Ob1 /arch:SSE` (no `/Gr`), `/Ob2`, `/Ox` 46
// each. Every form keeps `player_count` in EDX (or regresses). Body unchanged at 34.
// M3 lane 15 r193 (fast screen with 0x91e30 and 0x91fc0, MATCH each run; control 34). Trace re-read on lane 16
// r223's lead (46 unaided, a byte match under one forced decision in a forced-ranking search, 40 decisions tried):
// the player count (priority 63) is coloured second and sees EAX 1 / EDI 1 / EDX 0, the point on EAX being the
// party maximum (42, coloured later), which is the fill's value operand itself; a local leaves the first pass only at
// priority 0 or less and the maximum's is 2 x n(entry) + 14, so it cannot be left out; needed is a fill value that is
// a block-local temporary. On the lead, each 46 with the same code: the maximum as a one-element array, a one-member
// aggregate, an overlay of a long with a dword / two shorts / four chars, a one-member record with a constructor or
// a destructor, a reference to a storage local, the fill through a const reference, the fill value as
// `(long)(__int64)`, `(long)(unsigned __int64)`, `(long)(void *)`, `(long)(dword)`, unary plus, a comma expression,
// a dword party array, the fill as a new inline helper taking the value by const reference or by value, the maximum
// update as a new inline helper taking references, both helpers. Maximum and imbalance as one two-member aggregate
// 54 (frame 0x4c). A 64-bit maximum 107 (221 B), an unsigned 64-bit maximum read as long 69 (190 B, frame 0x50).
// Diagnostics, reverted at once: the maximum's address stored in a global at its declaration 59 / after the call 56
// (still a first-pass candidate at 42, so an escaping address does not take a local out of the pass), a volatile
// maximum 58 (the fill becomes a plain loop). Body unchanged.
// M3 lane 8 r279 (fast screen with 0x91e30 and 0x91fc0 MATCH and 0x7e210 871 unless noted; control 34; lane 16 r223's
// lead re-measured 46 at 192 B). Aimed at a fill value kept apart from the loop's maximum: the copy loop as a new
// inline helper returning the maximum 34 (same code), on the lead 46 (same code); the same helper writing the maximum
// through a pointer to the caller's local 34, on the lead 46 (same code each: the helper's local folds back into the
// one home); both loops in a new inline helper whose fill steps its own count parameter 144 (115 B: the helper stays
// out of line and 0x7e210 goes to 962), on the lead 137 (121 B). Body unchanged.
// M3 lane GA r75 (18 untried fast trials + /G6 /G7 flag diagnostic with 0x91e30 and 0x91fc0 MATCH each run; control 34
// at 190/190 B, +0x14; on lane 16 r223's lead, 46 at 192 B): `__forceinline long const &` max helper on copy / both
// 87 (204 B) / 102 (217 B); `dword extra_count`, swapped `maximum_team_size * team_count`, `capacity` before `total`,
// `s_party_roster::fill` member method, `*(ptr + i)` dereferences, `next_party & next_party`, `next_party +
// (next_party ^ next_party)`, `next_party | (next_party & 0)`, empty `if (next_party > ...) {} else`, `dword j` with
// `(long)j < total`, and `__fastcall __forceinline` fill all 46 (192 B, same code, `player_count` in EDX); `i - total
// < 0` fill bound 72 (190 B, breaks rep stosd); `i - player_count < 0` copy bound 60 (190 B); `template __forceinline`
// fill by `const &` on lead / main 51 / 51 (190 B, outlined under `/Ob1`, moving `player_count` to EAX), by value 70
// (190 B, outlined); `/G6` and `/G7` diagnostics on main 34 each. Body unchanged at 34.
// M3 lane GA r77 (29 untried compiled fast trials across 2 batches with 0x91e30/0x91fc0 MATCH and 0x7e210 updated in
// lockstep for parameter-order trials; control 34 at 190/190 B, r223 lead rebuilt 46 at 192 B; body unchanged): all
// four remaining permutations of `(player_count, party_indices, extra_count)` with 1-expr clamp / `excess` local:
// `(parties, extra, player)` 46 / 35, `(parties, player, extra)` 45 / 34, `(player, extra, parties)` 45 / 34, `(extra,
// player, parties)` 46 / 35 (all keep `player_count` in EDX and 0x7e210 871); continuing `i` into fill without reset
// (`for (; i < total; i++)` on r223 / HEAD 69 / 70, `while (i < total) parties[i++] = next_party` 69, 190 B,
// `player_count` moves to ECX, `next_party` in EAX with `cmovle`, 0x7e210 879); pointer fill loops `<` / `!=` /
// `fill_start..fill_end` 67 (201 B) / 69 (190 B) / 67 (201 B); `dst = &parties[player_count]` with `extra_count` loop
// 67 (191 B, moves `player_count` into EAX while `extra_count` stays on stack); `fill = parties + player_count` with
// `total - player_count` 46, `parties[player_count + i]` with `total - player_count` 55 (194 B); pre-inc separate `i`,
// uninit `next_party`, local renames (`a_next_party`/`z_imbalance` and reverse), `src`/`dst` copy pointers, `dword i`
// in both loops, `fill_party = next_party`, and `while` copy loop all 46 (same code); `i != total`, `i != player_count`,
// and `party_indices[i] + 1 > next_party` all 47.
// M3 lane 15 r198 (H2M_FAST with 0x91e30 MATCH; control 34; lane 16 r223's lead, its parameter order with the clamp in
// one expression, 46 at 192 B). Allocator reading on the lead: the player count's 63 is the entry block's two references
// x 14 candidates (+56), the preheader (+10) and the fill (+16), less 20 over the loop; for retail's EAX it has to be
// coloured after the cursor (61), the total (58) and the party value (48), and the total cannot rank above it with this
// reference shape. Forms: the copy loop stepping the party-list parameter itself 82 (172 B), on the lead 81 (174 B); both
// loops in a new `__forceinline` helper taking the list, the source, the count and the total 34 (same code), on the lead
// 46 (same code); the two counts as `long const` by-value parameters 34, on the lead 46 (same code each); `register` on
// the count parameter does not build here. Body unchanged.
// M3 lane 8 r283 (fast screen with 0x91e30 and 0x91fc0 MATCH and 0x7e210 871 each run; control 34): the maximum
// zeroed in the copy loop's `for` initialiser (declared bare) 34; the party list as an array-syntax parameter 34; the
// maximum declared between the party array and the index 34; the excess declared bare at the top and assigned in the
// result block 34; the imbalance declared bare and set to NONE just before the call 34 (all five the same code). Body
// unchanged.
// M3 lane 2 r204 (fast screen with 0x91e30 MATCH and 0x7e210 871 each run; control 34). Allocator reading on main:
// open_slots 105 takes ESI, then the player count 63 sees EAX 1 / EDI 1 / EDX 0 and takes EDX; with the count in EAX
// the party value (48) and party + 1 (40) would fall into retail's EDX and EDI. The EAX point is the fill value's
// binding overlapping the count's range, and no EDX-bound operation lies in that range. Forms: the imbalance output
// and the result in a nested block of their own 34; everything after open_slots in a nested block 34 (same code each);
// on the call-setup order (extra_count, party_indices, player_count; definition, declaration and call) the nested
// imbalance block 35, the nested block after open_slots 35, `bool result = false;` declared first 35. Body unchanged.
// M3 lane GA r83 (25 untried compiled fast source trials + 1 `/Oa` flag diagnostic with 0x91e30 and 0x91fc0 MATCH
// and 0x7e210 841 unless noted; control 34 at 190/190 B, +0x14; r223 lead rebuilt 46 at 192 B; body unchanged):
// `next_party` zero-initialized in both arms of `if (player_count > 0)` on r223 / main 54 / 42 (190 B) and `<= 0`
// first 54 (`xor eax, eax` hoisted, `player_count` still EDX); `extra_count += player_count` on r223 25 (190/190 B,
// matches all 33 insns from `0x91f63` through epilogue, NOT kept: reuses `extra_count` for `total`, replaces `lea`
// with `mov/add`, `player_count` still EDX); `long existing = player_count; player_count += extra_count;` 50;
// `total - extra_count` on r223 (both / fill / copy) 67 (193 B, `player_count` EAX) / 73 (191 B) / 72 (190 B);
// `src < party_indices + player_count` pointer-end copy on r223 65 (190/190 B: `end` takes EDX so `player_count`
// takes EAX with retail's plain `mov eax, [esp+0xc]; rep stosd`, matching prologue, fill, 7-push call and clamp tail);
// split register params `(extra, team..use, parties, player, max)` 46 (0x7e210 845); `cap - extra - player` 71;
// `next = party + 1; parties[i] = next - 1` 88 (169 B, 0x7e210 849); `end - fill` pointer-diff fill 67 (204 B);
// `int` params, `typedef` array-ref param, `long const *const` param (0x7e210 849), `open_slots = cap` before `total`,
// bare top `imbalance`, `for (i = player_count - 1; ++i < total; )`, `for (i = -1; ++i < player_count; )`, and
// `while (count-- > 0)` copy (pointers or index) all 46; `dword` fill index only 47; fill countdown on r223 75;
// ternary result on r223 63 (203 B); `/Oa` diagnostic 46 (breaks 0x91fc0 117).
// M3 lane 5 r300 (H2M_FAST with 0x91e30 and 0x91fc0 MATCH and 0x7e210 841 each run; control 34). On main's parameter
// order: the extra count turned into the total in place (`extra_count += player_count`, open slots, fill bound and call
// through it) 27 (190 B, first +0xe: `mov ebx, eax; add ebx, edx` where retail has `lea ebx, [edx + eax]`, the player
// count still in EDX, so the gain is positional; not kept); as `extra_count = player_count + extra_count` 27 and
// `extra_count = extra_count + player_count` 27 (same code); on it the clamp as `excess > 0 ? excess : 0` 39, the
// imbalance declared with the next party at the top 56 (+0x2); the total as `total = extra_count; total += player_count`
// 34 (same code). Body unchanged.
// M3 lane GD r23 (22 untried compiled fast source trials + 1 `/Ow` diag across 2 batches; 0x91e30/0x91fc0 MATCH on all
// 22 source trials, 0x7e210 832 unless noted; control 34 at 190/190 B, +0x14; body unchanged): 4-byte `s_party_id`
// struct-to-struct fill on main / r223 lead (`(extra_count, party_indices, player_count)` + one-expression clamp) / both
// loops on r223 34 / 46 / 46 and ctor-initialized `s_party_slot` fill on r223 46 (SROA folds back to scalar `long` with
// `rep stosd`, `player_count` still EDX); defining `0x91f00` before `0x91e30` on main / r223 34 / 46; `open_slots`
// between copy and fill on main / r223 82 (174 B) / 82 (174 B), inside `if (result)` on r223 76 (190 B), and `capacity`
// at top + `open_slots` between loops on r223 59 (196 B) (all keep `player_count` in EDX); on r223: `!(party + 1 <
// next_party)` 47, `fill = parties` indexed fill 46, `__forceinline` clamp helper alone 35 (190 B), bare top `result`
// 46, `long const excess` 35 (190 B), `fill_end = player_count + extra_count` 46, `next_party = 0` in copy `for`-init
// 46, `imbalance = NONE` between loops 49, `byte` bool params 63 (202 B, 0x7e210 836), `deficit = total - capacity` +
// `imbalance + deficit` 58 (191 B), guarded `extra_count` fill (`if (player_count < total)`) 71 (195 B, `ret 0x20`,
// `extra_count` to stack, `player_count` EAX, 0x7e210 835), and output cursor `p` continued by `for (; i < total; i++)`
// 77 (173 B, `ret 0x20`, 0x7e210 836); `/Ow` diag on main 34 (breaks 0x91fc0).
// M3 lane 16 r244 (fast screens with 0x91e30 and 0x91fc0 MATCH and 0x7e210 832 each run; control 34): the party array
// declared first 34 (same code); the copy loop storing the party first and taking the maximum from the stored copy 75; the
// balance call inside the `if` with the result started false 82 (204 B); the copy loop as a `while` 34 (same code); an early
// `return false` when the balance fails 63 (203 B). Body unchanged.
// M3 lane GC r24 (25 compiled untried fast trials + 2 diagnostics across 2 batches with 0x91e30/0x91fc0 MATCH each run
// and 0x7e210 832 unless noted; control 34 at 190/190 B, +0x14; body unchanged): `party_indices[i] >= next_party` on
// main / r223 (`(extra_count, party_indices, player_count)` + one-expression clamp, 46 at 192 B) 81 / 80 (169 / 171 B,
// `cmovle`) and `next_party <= party_indices[i]` on r223 80; `short i` both loops on main / r223 79 / 78 (190 B,
// `player_count` in EAX via `movsx`, 0x7e210 836), copy only 78 (176 B, EAX, 0x7e210 836), fill only 79 (198 B, EDX);
// on r223: `open_slots = -total + cap`, `total`/`capacity`/`open_slots`, `open_slots -= total`, `total = extra; total +=
// player`, all 10 `const` params (0x7e210 836), `int` locals, `dst = parties` pointer, `while` fill with separate init,
// and `long const total`/`open_slots` all 46 (192 B, EDX); `if (extra_count > 0)` fill guard 77 (200 B, 0x7e210 835);
// descending fill `total - 1` down to `player_count` 75 (195 B); `if (balance_teams_by_count(...))` 86 (206 B);
// `capacity` at top with inline `capacity - total` 67 (193 B); copy storing `long party` before test 75 (190 B, 0x7e210
// 836); `imbalance -= open_slots` in place on r223 / main 35 / 34 (190 B, EDX); `imbalance <= open_slots` and `<` clamp
// ternaries 66 / 66 (205 B, branch). Diagnostics (reverted): grouping `{next_party, imbalance, parties[16]}` /
// `{next_party, parties[16]}` on r223 scores 56 / 57 (190 B: takes `next_party` out of pass 1, but aliasing breaks
// `rep stosd` into a plain fill loop and keeps `player_count` in EDX). Body unchanged.
// M3 lane GB r89 (24 untried compiled fast trials + 4 flag diagnostics across 2 batches with 0x91e30/0x91fc0 MATCH on
// all source trials and 0x7e210 832 unless noted; control 34 at 190/190 B, +0x14; r223 lead rebuilt 46 at 192 B; body
// unchanged): on r223 (`(extra_count, party_indices, player_count)` + one-expression clamp): `__thiscall` party-list
// method `(extra_count, player_count)` / `(player_count, extra_count)` 46 / 45 (192 B, `player_count` stays EDX);
// guarded `if (player_count < total)` + `count = total - player_count` + `dst = &parties[player_count]` 61 (198 B,
// EDX); unguarded `remaining = total - player_count` + `dst` 54 (194 B, EDX); `extra_dst = &parties[player_count]`
// declared before copy loop (unguarded / guarded) 61 (195 B) / 67 (199 B, both EDX); one-expression clamps `>= 0` 46
// (192 B), `> 0` 46 (191 B), `<= 0` 46 (191 B), reversed `maximum_imbalance >= ...` 46 (192 B, all EDX); output cursor
// copy + standard fill 75 (190 B, 0x7e210 836); `long i = 0; for (; i < player_count; i++)`, empty-inc fill,
// `fill_start`/`fill_end` locals, and element-pointer copy all 46 (same code, EDX); `open_slots -= extra_count;
// open_slots -= player_count;` 71 (190 B, EDX); `__forceinline` by-value template `max` 71 (193 B, stays out of line);
// strict `<` copy test 47 (192 B, EDX); `capacity` at top + `total`/`open_slots` between loops 84 (175 B, `player_count`
// EBX, 0x7e210 933); guarded `do-while` copy 58 (190 B); continuing `i` into new `long j = i` 69 (190 B, ECX, 0x7e210
// 836); pointer-subtraction fill / copy (`p - parties < total` / `p - party_indices < player_count`) 85 (204 B) / 65
// (191 B); `next_party < 0 ? 0 : next_party` fill 71 (195 B, moves `player_count` to EAX with retail's `lea`, 7-push
// rotation and `and eax, ecx` clamp tail, but keeps `next_party` in EBP). Flag diagnostics (reverted) on r223: no
// `/arch:SSE` 46 (breaks 0x91e30); `/Op` 46 (same code); `/O2 /Os` and `/O1 /Oi` 112 each (146 B, break 0x91e30/0x91fc0).
// M3 lane GC r28 (14 untried compiled fast trials with 0x91e30 and 0x91fc0 MATCH every run and 0x7e210 832 unless
// noted; control 34 at 190/190 B, +0x14; body unchanged): on r223 (`(extra_count, party_indices, player_count)` +
// one-expression clamp, 46 at 192 B), guarded `if (player_count < total)` with inner `fill_party = next_party`,
// `__forceinline` `update_max_ptr(long *, long)`, `__forceinline` `fill_parties_ptr(..., long const *)`,
// `long *next_slot = &next_party` in copy+fill, `dword` `team_count`/`maximum_team_size`, `player_count + extra_count`
// fill bound, `src`/`dst` pointer copy + standard fill, `long const fill_val = next_party`, and `__forceinline`
// `clamp_nonneg_diff(imbalance, open_slots)` all 46 (`192 B`, `player_count` in EDX); `long` `flag_parties`/`use_parties`
// in `0x91f00` only (keeping `0x91e30` `bool`) 63 (`202 B`, `0x7e210` `835`, on main order 59 at `200 B`);
// `existing = total - extra_count` for copy+fill 67 (`193 B`, EDX); `for (i = 0; i < extra_count; i++) parties[player_count + i] = next_party`
// 61 (`190 B`, `+0x0`, `player_count` in EDI, `0x7e210` `835`); `party_indices[i] >= next_party - 1` 61 (`190 B`, EDX).
// Body unchanged at 34.
// M3 lane 6 r301 (fast screen with 0x91e30 and 0x91fc0 MATCH and 0x7e210 832 unless noted; control 34 at 190/190 B,
// aligned 29, register-masked 4). Forms not in the notes above: the party list parameter itself walked in the copy
// loop (`parties[i] = *party_indices++;`, the maximum read through `*party_indices`) 82 at 172 B (0x7e210 836: the
// list then stays in ECX but the copy is rebuilt around it and the maximum takes a register with `cmovle`), with
// the step as its own statement 82 (same code); the copy loop as `for (i = 0; ; i++) { if (i >= player_count)
// break; ...` 34 (same code); the clamp as `0 >= excess ? 0 : excess` 43; the result as `!((excess < 0 ? 0 :
// excess) > maximum_imbalance)` 34 (same code). The player count still arrives in EDX in each. Body unchanged.
// M3 lane GC r32 (28 compiled untried fast trials across 2 batches with 0x91e30 and 0x91fc0 MATCH every run and
// 0x7e210 832 unless noted; control 34 at 190/190 B, +0x14, al 29, mk 4; body unchanged): `#include <algorithm>`
// `std::fill(parties + player_count, parties + total, next_party)` on main / r223 (`(extra_count, party_indices,
// player_count)` + 1-expr clamp) 52 / 52 (190 B, outlined call, `player_count` in EAX, al 24 / 22), guarded on r223 54
// (193 B, EDX); `std::max` on r223 copy / clamp / both 100 (`0x7e210` 836) / 62 / 118 (`0x7e210` 836); fill value
// `player_count > 0 ? next_party : 0` on main / r223 61 / 61 (200 B, `player_count` EAX, al 20 / 18, mk 7),
// `next_party > 0 ? next_party : 0` on r223 71 (195 B, EAX); `long const *end = party_indices + player_count; for (i =
// 0; &party_indices[i] < end; i++)` on main / r223 28 / 25 (190/190 B, al 19 / 16, mk 12: `end` takes EDX so
// `player_count` takes EAX with retail's plain `mov eax, [esp+0xc]; rep stosd`, matching prologue, fill, 7-push call
// and clamp tail; NOT kept: non-retail pointer-compare copy loop `cmp ecx, edx; jb` vs retail's signed down-counter,
// worsening mk 4 -> 12); `dst < parties + player_count` copy 65 (190 B), guarded `do-while` `++src != end` 50 (190 B,
// EDX), ptrdiff copy bound 73 (196 B, ECX, `0x7e210` 836); `{ long next : 32; long imbalance; }` bitfield struct 54
// (192 B, EDX); `extern "C"`, `<=` ternary max, `remaining > 0` while copy, `union` byte-buffer `parties`, `next_party`
// before `total`, and `parties` first with bare `next_party` all 46 (192 B, EDX); `for (long j = player_count; total >
// j; ++j)` 47 (EDX); guarded `dword` copy / fill 50 / 55 (EDX); negative-offset copy / fill 89 (`0x7e210` 836) / 56;
// limit-based accept `!(imbalance - open_slots > maximum_imbalance) && 0 <= maximum_imbalance` 54 (197 B, EDX). Body
// unchanged at 34.
// M3 lane 11 r220 (fast screen with 0x91e30 and 0x91fc0 MATCH; control 34). Allocator reading: the player count is
// coloured second (priority 63) with EAX, EDX, EDI, EBX and EBP free and EAX and EDI each one point worse, so it takes
// EDX; a forced-ranking search shows that one pick moved to EAX gives 3 (left: the entry add's operand order and the
// clamp's two registers). EAX's point stays with either loop removed (frame views only, not screened), so it comes
// from the entry block, not the fill. Forms: the maximum as `next_party > party_indices[i] + 1 ? next_party :
// party_indices[i] + 1` 34; the incremented party in a named local used twice 34; `if (0 < player_count)` around the
// copy loop 34; the capacity product written the other way round 34 (the same code each); the element stored ahead of
// the maximum test 82 (170 B). Body unchanged.
// M3 lane 13 r213 (fast screen with 0x91e30 and 0x91fc0 MATCH; control 34): the copy-and-maximum loop run backwards
// 84 (206 B); the party read through an element pointer used three times 34 (same code); the copy as its own loop with
// the maximum then taken over the copy 88 (169 B); next_party declared `register` 34 and the copy bound written
// `player_count > i` 34 (same code each). Allocator reading unchanged (next_party pending at 42 with the fill's EAX use
// when the count is coloured). Body unchanged.
// M3 lane GB r104 (34 compiled untried fast trials across 2 batches with 0x91e30 and 0x91fc0 MATCH every run and
// 0x7e210 832 unless noted; control 34 at 190/190 B, +0x14; body unchanged): on lane 16 r223's base
// (`(extra_count, party_indices, player_count)` + one-expression clamp, 46 at 192 B, `0x7e210` updated in lockstep),
// by-value stack parameter struct groupings testing entry candidate counts N=10..13: 2-field `{team_count,
// maximum_team_size}` 48, `{flag_minimum, flag_maximum}` 46 (`0x7e210` 866), both 48 (866), 3-field first 48 (854),
// 3-field `{flag_parties, flag_minimum, flag_maximum}` 53 (842), 3-field `{flag_minimum, flag_maximum, use_parties}` 53
// (857), 4-field first 48 (849), 5-field first 55 (834) all keep `player_count` in EDX (with `total` moving to EBP on
// the 53/55 forms), while grouping >= 4 non-entry parameters (4-field party 69 at 190 B, 888; 5-field last 69 at 190 B,
// 900; two 3-field structs 71 at 190 B, 873) skips the EAX window directly by moving `next_party` into EAX (`cmovle`)
// and `player_count` into EBX. Other untried forms on r223: 64-bit shift identity `(long)(((__int64)next_party << 32)
// >> 32)`, `*(dword const *)&next_party`, `*(int const *)&next_party`, per-element `memcpy`, `if (player_count !=
// total)`, `-(total - cap)`, commuted subscripts `i[party_indices]`, `while` copy with `>` ternary, `while` fill with
// separate `j++`, inline `open_slots` helper, `next_party` before `total` + guarded copy, and `inline` linkage on
// `balance_teams_can_add` all 46 (192 B, EDX; `inline` on main order 34); 1-arg `__forceinline` clamp helper 35 (190 B,
// EDX); `unsigned long player_count` 47; `>=` ternary max 47; `total - player_count` commuted fill `i + player_count`
// 55; `next_party - 1 < party_indices[i]` 61 (190 B); ternary return 66 (205 B); `if (extra_count > 0)` + `dst` fill 67
// (191 B, EDI, 835); `p != &parties[total]` fill 69 (190 B, no rep stosd); guarded `do-while` fill 71 (195 B, no rep
// stosd); `if (extra_count != 0)` fill 77 (200 B, 835). Body unchanged at 34.
// M3 lane GA r111 (12 compiled untried fast trials with 0x91e30 and 0x91fc0 MATCH every run and 0x7e210 832 unless
// noted, 0 caveats; control 34 at 190/190 B, +0x14; body unchanged): defining `0x91f00` before `0x91fc0` and `0x91e30`
// on main / r223 (`(extra_count, party_indices, player_count)` + one-expression clamp, 0x7e210 updated in lockstep)
// 34 / 46 (190 / 192 B, `player_count` still EDX); single combined copy+fill loop on main / r223 83 (174 B, 840) / 81
// (176 B, 836); `extra_parties = parties + player_count` fill on main 67 (191 B, 835); `if (excess < 0) excess = 0;`
// clamp on main / r223 46 / 47 (190 B); on r223: `if ((imbalance - open_slots < 0 ? 0 : imbalance - open_slots) >
// maximum_imbalance) result = false;` 46 (191 B), `clamped = 0; if (imbalance - open_slots > 0) clamped = ...` 45
// (190 B), strict `candidate > next_party` 63 (191 B), a count local filled from `player_count` 46 (192 B), and two-step
// `open_slots = -total; open_slots += team_count * maximum_team_size;` 46 (192 B). Still blocked by Pass-1 colouring
// (`player_count` EDX vs EAX).
// M3 lane GA r113 (17 compiled untried fast trials with 0x91e30 and 0x91fc0 MATCH every run and 0x7e210 832 unless
// noted, 0 caveats; control 34 at 190/190 B, +0x14; body unchanged): on main order, two separately scoped loop indices
// (`copy_i`/`fill_i`), commuted `extra_count + player_count` with `maximum_team_size * team_count`, `while` fill with
// separate `i++`, prefix `++i` in both loops, and all locals declared bare at top all tie 34 (190 B, `player_count`
// EDX); `long imbalance = NONE;` at top 66 (190 B, `+0x2`, EDX); naming both `party` and `candidate = party + 1` in
// copy loop 73 (190 B, `0x7e210` 836, EDX). On r223 (`(extra_count, party_indices, player_count)` + one-expression
// clamp, `0x7e210` updated in lockstep): `s_parties_arr` struct with `operator[]`, separately scoped `copy_i`/`fill_i`,
// unforced `0 > imbalance - open_slots`, all locals bare at top, `__forceinline` tail call+clamp helper, and `added =
// extra_count` local copy all 46 (192 B, EDX); empty `if (party_indices[i] + 1 < next_party) ; else ...` 47 (192 B,
// EDX); ternary call return 66 (205 B, EDX); naming both `party` and `candidate` 68 (190 B, `0x7e210` 836, EDX);
// `next_party == NONE ? 0 : next_party` fill value 72 (196 B, moves `player_count` to EAX). Still blocked by Pass-1
// colouring (`player_count` EDX vs EAX).
// M3 lane GB r112 (20 compiled untried fast trials with 0x91e30 and 0x91fc0 MATCH every run and 0x7e210 832 unless
// noted, 0 caveats; control 34 at 190/190 B, +0x14, al 29, mk 4; body unchanged): on main order, commuted `1 +
// party_indices[i]`, `imbalance_out = &imbalance` pointer used twice, and `if (player_count != 0)` copy guard all tie
// 34 (190 B, `player_count` EDX). On lane 16 r223's base (`(extra_count, party_indices, player_count)` +
// one-expression clamp, `0x7e210` updated in lockstep): commuted `1 + party_indices[i]`, explicit `if (player_count <
// total)` around standard fill, `total = player_count; total += extra_count`, `imbalance_out = &imbalance` pointer,
// `open_slots = cap; open_slots = open_slots - total`, `if (player_count != 0)` and empty `if (player_count <= 0) {}
// else` copy guards, `bool has_players = player_count > 0` copy guard, `(0 <= imbalance - open_slots ? ... : 0)`
// clamp, `&parties[0]` call arg, `int` copy + `long` fill indices, and split parameter orders `(extra, team..max,
// parties, player)` (`0x7e210` 855) and `(parties, team..max, extra, player)` all score 46 (192 B, `player_count` EDX);
// split `(player, team..max, parties, extra)` 45 (`0x7e210` 855, EDX); strict `<` ternary max 47 (192 B, EDX); uninit
// `result` with `if (call) ... else result = false` 63 (203 B, EDX); `open_slots = cap - (player_count + extra_count)`
// 71 (190 B, `+0x3`, frees EAX for `next_party` via `cmovle` and matches retail's 7-push rotation and `and eax, ecx`
// clamp tail, while `player_count` stays EDX). Still blocked by Pass-1 colouring (`player_count` EDX vs EAX).
// M3 lane GD r57 (15 untried compiled fast trials with 0x91e30 and 0x91fc0 MATCH every run and 0x7e210 832, 0 caveats;
// control 34 at 190/190 B, +0x14, al=28, mk=4; body unchanged): inner `max_party` inside `if (player_count > 0)`
// copied to `next_party` after the copy loop on r223 (`(extra_count, party_indices, player_count)` + one-expression
// clamp, `0x7e210` updated in lockstep) / main 60 (`192 B`, `next_party` held in EAX from `xor eax, eax`, `player_count`
// still EDX) / 56 (`190 B`); `dword total` on r223 / main 47 (`192 B`) / 35 (`190 B`); on r223: `next_party` before
// `capacity`/`open_slots`, post-copy `start = player_count` fill local, and guarded `i != total` fill all 46 (`192 B`,
// EDX); `if (excess <= 0) excess = 0;` 46 (`190 B`, EDX); positive conjunction clamp `imbalance - open_slots <=
// maximum_imbalance && 0 <= maximum_imbalance` 54 (`197 B`, EDX); `remaining = total - player_count` indexed fill 55
// (`194 B`, EDX); guarded `do-while` copy with prefix `++i` 58 (`190 B`, EDX); `next_party - 1 <= party_indices[i]` 61
// (`190 B`, EDX); `if (imbalance > open_slots)` `if/else` clamp 63 (`203 B`, EDX); single-expression `result = call &&
// clamp` 65 (`204 B`, EDX); `open_slots = cap - (extra_count + player_count)` 71 (`190 B`, EDX). Still blocked by
// Pass-1 colouring (`player_count` EDX vs EAX). Body unchanged at 34.
// M3 lane GA r123 (15 untried compiled fast trials with 0x91e30 and 0x91fc0 MATCH and 0x7e210 832 every run,
// 0 caveats; control 34 at 190/190 B, +0x14; body unchanged): single-exit `if (!result) goto done;` on main / r223
// (`(extra_count, party_indices, player_count)` + one-expression clamp, `0x7e210` updated in lockstep) 34 / 46 (190 /
// 192 B, `player_count` EDX); splitting `if (player_count > 0)` so `next_party` and its `0` leave the entry block on
// main / r223 72 (202 B) / 76 (204 B, `next_party` still overlaps `player_count` inside the branch, EDX); on r223:
// `i += 1` in both loops, `bool has_extra = player_count < total` fill guard, interleaved `(extra, team, max_size,
// parties, flag_p..use_p, player, max_imb)` (`0x7e210` 832), and `if (result && clamp > maximum_imbalance) result =
// false;` all 46 (`191..192 B`, EDX); `(parties, player, team..max_imb, extra)` 45 (`192 B`, EDX); a file-local
// forced-inline fill-and-balance helper 49 (`192 B`, EDX); `if (imbalance - open_slots < 0)` `if/else` clamp 56
// (`199 B`); `party_indices[i] + 1 - next_party >= 0` / `party_indices[i] - next_party >= -1` 60 / 62 (`195 / 197 B`);
// `deficit = open_slots - imbalance` negated clamp 67 (`205 B`); `open_slots = -(player_count + extra_count) + cap`
// with `total` after 71 (`190 B`). Still blocked by Pass-1 colouring (`player_count` EDX vs EAX). Body unchanged at 34.
// M3 lane 16 r254 (6 fast screens with 0x91e30 and 0x91fc0 MATCH and 0x7e210 832 every run; control 34 at 190/190 B,
// +0x14; body unchanged). Aimed at a fill start or a fill value the allocator keeps apart from the player count and
// the maximum: a copy of the count for the total and the copy loop with the fill stepping the parameter itself 34; the
// maximum held in a 32-bit bit-field 34; the fill under its own `if (player_count < total)` with the value named
// inside it 34; the copy loop counted down on a copy of the count beside the index 34 (the same code each: the copies
// fold back into the parameter and the bit-field into a plain long); the maximum and the imbalance as one two-element
// array with the call taking the second element's address 43 (190 B, +0x2: the maximum stays a first-pass candidate
// and the count stays in EDX); the fill through a start and an end pointer 63 (199 B, no `rep stosd`). Still the one
// exchange (the player count in EDX where retail has EAX); allocator reading unchanged.
// M3 lane 15 r213 (fast screens with 0x91e30 and 0x91fc0 MATCH and 0x7e210 832..836 every run; control 34 at
// 190/190 B, +0x14; body unchanged). On the main order: the fill value as `next_party < 0 ? 0 : next_party` 71 (195 B)
// and as `next_party == NONE ? 0 : next_party` 72 (196 B); the capacity named first with open slots as `capacity -
// total` 84 (175 B). On the extra-count-first order with the one-expression clamp (46 at 192 B, EDX) and the caller's
// call updated to match: no named total, the sum at its three uses 73; the fill start read through a pointer to the
// count parameter 63 (192 B); the fill start through a `long const &` 63; `__assume(player_count >= 0 && extra_count
// >= 0)` 46 and the count call taking `player_count + extra_count` 46 (the same code each). A first-pass compile-only
// screen of 288 spellings (six declaration orders, four copy tests, three fills, two maximum initialisations, two
// imbalance placements) kept the count in EBX every time. Allocator reading: the count ranks 63 and finds EAX scored
// one higher only because the fill value (`next_party`, the `rep stosd` source) wants it, so it takes EDX; it would
// need about 43..47, below the loop's party value at 48, to land in EAX. Still the one exchange.
// M3 lane 7 r293 (H2M_FAST with 0x91e30 and 0x91fc0, MATCH each run; control 34). Allocator reading: the player count
// ranks 63 (entry block +56, preheader +10, fill guard +4, fill +16, -23 over the copy loop) and is coloured second; it
// sees EAX at score 1 (the fill value's pending EAX preference from the `rep stosd`) and EDI at 1, so it takes EDX; a
// forced-ranking search's best is that one pick into EAX (34 -> 3). Forms: the copy bound written `i < total -
// extra_count` 72; the fill counted by a separate `remaining` down to zero 62; the clamp in one expression without the
// excess local 45 (192 B); the maximum test as `!(party_indices[i] + 1 < next_party)` 35; the fill through a `long *`
// cursor at `&parties[player_count]` 35. Body unchanged.
// @retail 0x91f00
bool balance_teams_can_add(long player_count, long const *party_indices, long extra_count, long team_count,
	long maximum_team_size, bool flag_parties, long flag_minimum, long flag_maximum, bool use_parties,
	long maximum_imbalance)
{
	long total = player_count + extra_count;
	long open_slots = team_count * maximum_team_size - total;
	long next_party = 0;
	long parties[MAXIMUM_PLAYERS];
	long i;
	for (i = 0; i < player_count; i++)
	{
		if (next_party <= party_indices[i] + 1)
			next_party = party_indices[i] + 1;
		parties[i] = party_indices[i];
	}
	for (i = player_count; i < total; i++)
		parties[i] = next_party;
	long imbalance = NONE;
	bool result = balance_teams_by_count(total, parties, team_count, maximum_team_size, flag_parties,
		flag_minimum, flag_maximum, use_parties, &imbalance);
	if (result)
	{
		long excess = imbalance - open_slots;
		result = (excess < 0 ? 0 : excess) <= maximum_imbalance;
	}
	return result;
}
