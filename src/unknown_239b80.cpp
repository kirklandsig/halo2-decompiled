// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_239B80.CPP: two-dimensional polygon helpers (convex hulls,
   clipping against lines and point-in-polygon tests over point2f
   arrays) */

#include "unknown_11c920.h"
#include "unknown_0259d0.h"
#include <float.h>
#include <string.h>

#define k_real_epsilon 0.0001f
#define MAXIMUM_POLYGON_POINTS 48
#define FLAG(bit) (1 << (bit))
#define TEST_FLAG(flags, bit) (((flags) & FLAG(bit)) != 0)
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))

struct vector2f { real i, j; };

/* a line in the plane: points p with dot(n, p) == d */
struct plane2f
{
	vector2f n;
	real d;
};

PRIVATE __forceinline bool polygon_clip_intersection_23a430(plane2f const *plane,
	point2f const *first, point2f const *second, long count, short capacity, point2f *output)
{
	real fraction = 0.0f;
	real dx = (first->x - second->x);
	real dy = first->y - second->y;
	real denominator = plane->n.i * dx + plane->n.j * dy;
	if ((denominator < -0.0001f || denominator > 0.0001f) && count < capacity)
	{
		real dot = (first->y * plane->n.j) + (first->x * plane->n.i);
		fraction = (dot - plane->d) / denominator;
		output->x = first->x - dx * fraction;
		output->y = first->y - dy * fraction;
		return true;
	}
	return false;
}

/* clips the polygon against the line, keeping the points on the side the normal points to; returns the new count */
// @retail 0x23a430
short function_23a430(short count, point2f const *points, plane2f const *plane,
	real epsilon, short capacity, point2f *output)
{
	point2f copy[128];
	long sides[128];
	if (points == output)
	{
		memcpy(copy, points, count * sizeof(point2f));
		points = copy;
	}
	long original_count = count;
	long positive = 0;
	long negative = 0;
	for (long i = 0; i < original_count; i++)
	{
		real distance = points[i].y * plane->n.j + points[i].x * plane->n.i - plane->d;
		if (distance > epsilon)
		{
			sides[i] = 1;
			positive++;
		}
		else if (0.f - epsilon > distance)
		{
			sides[i] = 0;
			negative++;
		}
		else
			sides[i] = NONE;
	}
	long result = 0;
	if (!negative)
	{
		memcpy(output, points, original_count * sizeof(point2f));
		return (short)original_count;
	}
	if (!positive)
		return 0;
	long previous = original_count - 1;
	for (long current = 0; current < original_count; previous = current++)
	{
		long side = sides[current];
		if (side == 0)
		{
			if (sides[previous] == 1)
			{
				point2f const *previous_point = &points[previous];
				if (polygon_clip_intersection_23a430(plane, &points[current], previous_point, result, capacity, &output[result]))
					result++;
			}
		}
		else
		{
			point2f const *current_point = &points[current];
			if (side == 1 && sides[previous] == 0)
			{
				point2f const *previous_point = &points[previous];
				if (polygon_clip_intersection_23a430(plane, previous_point, current_point, result, capacity, &output[result]))
					result++;
			}
			if (result < capacity)
				output[result++] = *current_point;
		}
	}
	return (short)result;
}


static inline real normalize2d(vector2f *v)
{
	real m = (real)sqrt(v->i * v->i + v->j * v->j);
	if (fabs(m) < k_real_epsilon)
		return 0.f;
	real inv = 1.f / m;
	v->i = inv * v->i;
	v->j = v->j * inv;
	return m;
}

/* whether the displacement from one point to the other is longer than the epsilon on either axis */
static inline bool points2d_differ(point2f const *from, point2f const *to)
{
	return !(fabs(to->x - from->x) < k_real_epsilon && fabs(to->y - from->y) < k_real_epsilon);
}

/* whether the two points lie within the epsilon of each other on both axes */
PRIVATE __forceinline bool clip_points_equal_23a6f0(point2f const *a, point2f const *b, real epsilon)
{
	return fabs(a->x - b->x) < epsilon && fabs(a->y - b->y) < epsilon;
}

/* two pi, set up at run time */
real g_55e470;

long function_239d50(long count, point2f const *points, point2f *hull);
short function_239e50(short count, point2f const *points, short *indices);

/* 0 when every point is the same, 1 when they are on one line, 2 otherwise */
// @retail 0x239b80
short function_239b80(short count, point2f const *points)
{
	point2f first;
	plane2f line;
	vector2f *normal = &line.n;
	short state = NONE;

	for (short i = 0; state < 2 && i < count; i++)
	{
		switch (state)
		{
		case NONE:
			first = points[i];
			state = 0;
			break;
		case 0:
			{
				bool valid = false;
				line.n.i = first.y - points[i].y;
				normal->j = points[i].x - first.x;
				if (normalize2d(normal) != 0.f)
				{
					line.d = normal->i * points[i].x + normal->j * points[i].y;
					valid = true;
				}
				else
				{
					line.d = 0.f;
				}
				if (valid)
					state = 1;
			}
			break;
		case 1:
			if (!(fabs(normal->i * points[i].x + normal->j * points[i].y - line.d) < k_real_epsilon))
				state = 2;
			break;
		}
	}

	return state;
}

// @retail 0x239cb0
long function_239cb0(long count, point3f const *points, point2f *hull)
{
	point2f points2d[MAXIMUM_POLYGON_POINTS];

	if (count > MAXIMUM_POLYGON_POINTS)
		count = MAXIMUM_POLYGON_POINTS;
	for (long i = 0; i < count; i++)
	{
		points2d[i].x = points[i].x;
		points2d[i].y = points[i].y;
	}

	return function_239d50(count, points2d, hull);
}

// @retail 0x239d50
long function_239d50(long count, point2f const *points, point2f *hull)
{
	point2f unique_points[MAXIMUM_POLYGON_POINTS];
	short indices[MAXIMUM_POLYGON_POINTS];

	short unique_count = (short)count;
	memcpy(unique_points, points, sizeof(point2f) * (count > MAXIMUM_POLYGON_POINTS ? MAXIMUM_POLYGON_POINTS : count));
	for (long i = 0; i < unique_count - 1; i++)
	{
		for (long j = i + 1; j < unique_count; j++)
		{
			if (fabs(unique_points[i].x - unique_points[j].x) < k_real_epsilon &&
				fabs(unique_points[i].y - unique_points[j].y) < k_real_epsilon)
			{
				unique_points[j] = unique_points[unique_count - 1];
				unique_count--;
			}
		}
	}

	short hull_count = function_239e50(unique_count, unique_points, indices);
	if (hull_count >= 3)
	{
		for (long i = 0; i < hull_count; i++)
			hull[i] = unique_points[indices[i]];
	}
	else
	{
		hull_count = 0;
	}
	return hull_count;
}

/* gift wrapping: the indices of the convex hull of the points, starting from
   the lowest */
// score 119 (was 128): the closure is the file's positive equality helper on (current, first) in float, as retail's
// closure (no fxch, the current point as the minuend, a float epsilon), and the compaction names its length (r295).
// Before that, GA r50's unrotated do/while with the bounds test inside and the compaction in its else, and the
// departure flag as a bool (retail keeps a byte), give retail's frame of 0x14 and 784/784 B. Earlier 128 (was 144),
// 144 (was 144), 144 (was 161), 161 (was 169); one note, the rounds' entries below.
// MiniMax E (11-20): no new form, no lower score (144): the frame is still 0x18 against retail's 0x14 because the
// departure flag is a dword local here and a byte in retail's dead indices home (our hull count then takes a dead
// argument home at +0x34 where retail has its own slot at +0x10), and the count stays in EBX across the candidate scan
// where retail re-reads it from its home before the index store. The body stands.
// MiniMax I (11-20): no new form, no lower score (144): the departure flag as a bool gives retail's frame of 0x14 and a byte flag in a dead argument home, but the home is then the count's (the count is kept in a register) where retail re-reads the count from its own home and keeps the flag in the indices home, and the score rises to 264 (762 bytes against retail's 784); the body stands.
// M3 lane 14 r112 (fast with 0x239d50; control 144, aligned 137, masked 65): retail's pass loop is the hull count itself,
// short, in its own cell at +0x10 (reloaded into EBX at the loop top, `cmp bx, word [count]`, top-tested, back edges from
// the two departure tests), the flag a byte in the dead indices home, the heading zeroed before the lowest scan, and the
// compaction calls memcpy. A body written that way (hull count as the while counter, early returns) 269 at 757 B
// (frame 0x14 and the byte flag in an argument home as in retail, 0x239d50 still matches, but the loop is rotated and
// points/indices swap ESI/EBP); on main's body: bool flag 264 (0x239d50 80), plus short hull count 252 (793 B), plus the
// heading first 251, plus memcpy 241 (785 B, 0x239d50 still 80); bool flag with memcpy alone 256 with 0x239d50 MATCHING
// (memmove is what breaks the caller with a byte flag).
// MiniMax E (11-17): no new form, no lower score (144): retail keeps the hull count in a frame slot of its own at +0x10
// with EBX holding the copy, re-reads the count from its argument home as a word for both the hull and the candidate
// bound, keeps the departure flag as a byte in the dead indices argument home and starts the previous heading at zero
// before the lowest scan; this build keeps the count in a register for the whole function, the flag as a dword of its
// own and the heading after the scan, so the frame stays 0x18 against retail's 0x14. The forms this round added to the
// earlier list: the previous heading initialised at the top of the block (215), the departure flag as a byte (the
// matched caller 0x239d50 drops to 80 with it), the hull count driving the hull loop on its own with the index
// written from it (260), and the count's bounds read from the argument home as words (the same code).
// MiniMax I (11-17): no new form, no lower score (144): a short hull count gives retail's 0x14 frame and puts the
// departure flag's byte in an argument home (236), but the flag has to stay a dword to keep the matched caller 0x239d50
// (a bool flag drops it to 80), so the frame stays 0x18; the one-counter while form (260), the two-continuation form
// (326) and the pass counter as a short (261) all move the loop shape or the homes away from retail's.
// MiniMax H (11-18): score 144 (was 144): no new form, no lower score; the frame stays 0x18 against retail's
// 0x14, retail keeps the departure flag as a byte in the dead indices argument home where this build keeps a
// dword of its own, and retail starts the previous heading at zero before the lowest scan where this build
// takes it after; the byte flag and the short hull count were measured again and they move the argument homes
// (236) or the loop shape (260). Seventeen further forms (the flag as a byte, bool, char, short and unsigned
// char, the hull count as a short and as an int, the hull count as the loop counter, the pass counter as a
// short) all measure 174 to 264, the compaction's copy as memcpy instead of memmove measures 145, and the
// permuter found nothing below 144.
// Earlier score line (144, was 161): earlier 161 (was 169); frame 0x18 against retail's 0x14; the count, the departure flag and the hull count still live
// in their own homes where retail keeps them in the dead argument homes.
// MiniMax G (11-12): score 161 (was 169): the departure update is now a short-circuit with the hull's first index
// passed to the difference helper first, and the compaction runs through memmove; the frame is still 0x18 against
// retail's 0x14, and the count, departure and hull-count homes still differ.
// MiniMax D (11-11): no new form, no lower score (169); the one-counter body still rotates the pass test to the loop's foot and keeps the count in a register where retail reloads it from its home, so the two-counter body is kept.
// Earlier score line (169, was 169): earlier 169 (was 170); at 170 (was 170) native output ordinal separates iteration from produced length;
// frame 0x18 versus 0x14, count/departure homes, equality and compaction still differ.
// MiniMax C (11-10): score 169 (was 169): no lower score this round. The frame is still 0x18 against
// retail's 0x14; retail's outer pass has one dword counter in EBX, stored at F-0x10, reloaded at the
// loop's head and compared as a word with the count home, it copies the count into EDX for the scan
// bound and reads the count home again for the current index where this build keeps the count in EBX
// and compares the scan index against it, its departure flag is a byte in the dead index argument's
// home where this build has a dword of its own, and its compaction is the CRT's memcpy where the
// reduced image has it inline. The single-counter forms were measured again: the while over the
// counter 242, the same with a short comparison 201 (this one matches retail's frame), a for over the
// same counter 259, the short comparison with the departure flag as a byte 262 (this one puts the
// flag in retail's index home and the counter in the frame), the departure flag as a byte on its own
// 256, and casting the count in the scan or in the current index 169 each. A 5400 second permuter run
// (3398 tries) reached 158, but every gain comes from forms that are not allowed: a pointer local used
// once (162 on its own), moved declarations, and the compaction with its source and destination
// swapped, which changes the copy. Measured apart, each of the permuter's other edits is 169 or worse
// (the comparison of the two points with the arguments swapped 171, the compaction bound as a word 176)
// and 176 or worse together, so the body stands.
// MiniMax C (11-10): score 169 (was 169): no lower score this round. One hull counter driving the outer
// pass (`while ((short)hull_count < count)` with `indices[hull_count] = current; hull_count++;`)
// gives the frame 0x14 and retail's homes for the distance, the best angle, the previous angle and the
// angle, but the counter then sits in the dead index argument's home and the pass test rotates to the
// loop's foot: 203. The same counter with the departure flag as a byte puts that flag in retail's index
// home and the counter in the frame: 223. A short hull counter 275 (751 bytes); moving the heading's
// initialization ahead of the lowest scan 262 (757 bytes). Retail's shape is one dword counter at F-0x14
// compared as a word with the count home, the scan bound copied into EDX, the departure flag a byte in
// the index home, the pass test at the loop's head, and the compaction a CRT call where this body has it
// inline.
// MiniMax C (11-10): score 169 (was 170): the departure test is the negated difference predicate assigned
// straight to the flag, so the flag is written in the branches; the frame is 0x18 against retail's 0x14, and
// the count and departure homes, the scan bound and the compaction still differ.
// MiniMax S (11-08): no new form, no lower score (170); the frame is 0x18 against retail's 0x14, and the count and departure homes, the scan bound, the equality test and the compaction still differ.
// MiniMax G (11-06): a bool departure flag 248, the angle zeroed before the lowest scan 207, both together 204, the
// hull counter merged into the pass counter as a while loop with the increment at the top 272, and a 16-bit copy of
// the count as the scan bound 170 (the same code); no lower score.
// Earlier at 203: frame 0x14 agreed; count/departure homes, scan bound, equality and compaction differed.
// Round 132 (m3 lane 5, fast): index store and increment as two statements 203; `best_distance` declared
// after the index store 203; departure as `if (!left_start && !points2d_equal(...)) left_start = true;` 227
// (767 B); NONE exit tested before the current/heading updates 273 (753 B); the two equality exits joined
// with `||` 203. Retail's compaction is the CRT call 0x320890 and its hull loop has no entry guard.
// Round 27 (lane 9): memmove for the compaction (retail calls the CRT) with a bool flag and the heading set before the scan gives
// retail's count home +0x10, scan bound EDX and early heading/flag stores, but points takes EBP and the flag lands in points' home
// (retail: indices in EBP, the flag in its home) 265 (759 B); with the flag declared first 265; long flag 242; memcpy kept 250;
// `left_start = left_start || !points2d_equal(...)` 273.
// Frame 0x14 agrees; retail keeps `count` in memory (ebx only as temporaries:
// the call argument, then the hull count), ours gives `count` ebx for the whole body.
// Earlier: scan/count registers, equality scheduling and compaction inline boundary differ. Tried direct index output 261; plain lowest scan 250; full current index 299; full candidate counter 256; native completion returns 279; plain scan direct output 250; plain scan append then count 250.
// Full count tests 274; current-point snapshot 271; byte start state 250; float workspace names 250; still-at-origin state 264; inline classifier declaration 250; forced equality declaration 250.
// Unsigned word result 275; unsigned first/candidate ordinals 247/209 (caller lost); native compaction ordinals 285;
// monotonic departure 263; compaction shared exit 279; heading initialized after lowest scan 234.
// signed-word departure state 208; native selected-next index 273; departure before classifier 218; unsigned compaction ordinals 248; lowest constants after current index 234.
// Round 212: Unsigned-word/native-long departure 208/203; result lexical home 208; native lowest-scan ordinal 612; entry heading lifetime 237. Result/departure slots, bound and compaction boundary remain.
// Round 229: Equality-helper false-first/true-first/separate/early rejection results with long
// departure 260/260/260/212; with Boolean departure 249/249/249/234. Original helper/body restored.
// Departure/output/both/current/heading names 203 each; byte departure 234; late departure and
// lowest-coordinate order 203/203; heading before scan 220.
// Shared difference predicate early returns bool/byte/short/long 220/220/202/213;
// initialized difference result bool/byte/short/long 271/271/250/250. All restored.
// On the long departure state: signed-word/unsigned-word/unsigned-native/int result
// 257/257/203/203; native input count 259, with signed/unsigned word result
// 268/268; observed signed-word input count 203. Caller checked with each.
// Round 152: Classifier rejection with entry result, long/bool/byte/short departure
// 262/262/262/259; post-classification result 256/256/256/251. All restored.
// Equality input contracts (pointer order, first/second/both native references), each
// with long/Boolean departure: 203/227/203/234/203/234/203/234. Helper and body restored.
// Round 59: retail keeps the hull count at +0x10 and the departure flag as a byte in the index
// output's argument home, sets the heading and the flag before the lowest scan, copies the count for
// the scan bound, does not rotate the hull loop (test at its head, three back edges) and stores the
// flag as `x = 0; if (...) x = 1`. Tried: departure bool/char/short 234/234/208, each with the heading
// set before the scan 252/252/227 (bool: retail's two homes), long with it 220; on bool + heading
// first: flag set only when unequal 265 (751 B, aligned closest), loop test without the short cast 245,
// heading before the flag 250, flag after the current index 251.
// Round 102: the overlapping compaction copy is retail's CRT call (`memmove`, as matched
// memmove callers): 230 (759 B; `count` then leaves ebx, but `points`/`indices` move); with a
// bool flag and `left_start = left_start || !points2d_equal(...)` (retail's two direct stores) 247;
// plus heading/flag stored before the scan and a done flag in the hull condition (retail's
// unrotated loop and j-loop registers) 229; best declaration order of those 227; lowest_y
// declared first 203. One use of `count` fewer moves it to memory (diagnostic only).
// Round 105: on the done-flag form `count` keeps a callee-saved register whichever single use is
// removed (outer bound, scan bound, the current index's start, the call argument), so it is not one
// use over a threshold; renaming count/hull_count/left_start changes nothing. With `current = count`
// declared before the classifier call: 153 (784 B; done flag, kept only on a match), lowest_y before
// lowest_x 151; the hull-loop declarations after the index store 155; memcpy for the compaction 215;
// the increment at the end of the pass 176; the flag as `if (!left_start)` 246; the two final exits
// as an else-if 151. There points/current/count sit in EBX/ESI/EDI (retail: points ESI, current
// EDI, count in memory, the hull count cached in EBX).
// Round 16: count read through its address at the first-scan/hull bounds 203 each; explicit false/true
// departure branches with Boolean state and early heading, with memmove/memcpy 253/286; existing
// displacement helper 203; shared start-point pointer 253; read-once start index 265, with memmove 263.
// Original body restored.
// Round 239: separate lowest-scan/hull-pass/candidate-scan bound values, all
// seven combinations 203 each; all bounds with overlapping CRT compaction 230.
// Original bounds, equality helper, compaction and body restored; caller intact.
// Round 382: all four coordinate epsilon thresholds in four producer orders,
// with/without both candidate-angle thresholds, 204/204/204/204/204/204/204/204.
// Original threshold expressions and complete executable body restored.
// Round 385: Natural nonterminal continuation pairs with long/bool departure
// and memcpy 340/340/338/338, with memmove 323/340/307/307. Original terminal tests restored.
// Round 387: Parameter-derived current index live before classification, with Boolean departure, CRT overlap compaction and constant heading combinations 245/215/236/277/261/247/250/251; no added completion flag. Original body restored.
// Round 233: Complete current/candidate coordinate carriers at each candidate,
// squared-distance expression in seven subsets, then overlap CRT compaction:
// 253/287/278/203/253/287/278/289. All original coordinate reads, arithmetic and body restored.
// Round 182: native unsigned-word input count, long/bool departure and
// late/early heading crossed with memcpy/memmove 260/232/258/239/253/259/261/266;
// matched caller becomes 34 in each reduced trial. Original signature and body restored.
// Round 181: lowest/candidate-distance/ranking rejection subsets 203 each (seven forms); complete rejection graph with explicit stdcall 203. Original body and contract restored.
// Round 185: Coupled entry heading/departure bool/byte/short/long with memcpy/memmove
// 259/267/259/267/259/249/259/244; actual output cursor, long/bool departure and CRT combinations
// 249/266/277/264, with early heading 268/250/276/263. Cursor frame grows to 0x1c and four memcpy forms lose
// the caller. All state lifetimes, ordinals, original compaction and body restored; native result/departure
// homes and count register remain.
// Round 309: Advancing native lowest/candidate/both point cursors 203/200/200; duplicate
// index cursor alone/with lowest/candidate/both 231/230/229/228; all with overlap CRT 229.
// The 200 forms gain only three; original scans and full body restored. Count/departure homes remain.
// Round 171: retail's hull loop is tested at its head with the entry and all three back edges
// jumping to one `hull_count < count` test, and its three early exits skip the compaction: the
// shape of a completion flag in the loop condition (`while (!done && ...)`, compaction under
// `if (!done)`); an ordinary while, `for (;;)` with the test or with the compaction inside it at the
// head all compile to our rotated loop (203). On the flag form (match-only): 151; with the
// departure flag as `if (!left_start) left_start = ...` 246 (793 bytes); with memcpy 215. Without the
// flag: Boolean departure, heading first, memmove, `||` update and `current` at function scope 253
// (746 bytes); direct returns 262; short hull count 257; `current` at function scope 245, with the
// Boolean departure 215; the heading at function scope 231. Original body restored.
// Round 51 (lane 11, fast): on round 105's done-flag form (153; ours keeps count coalesced with current in
// ESI across the classifier call and reloads points into EBX after it, retail keeps points in ESI and
// reloads current = count from memory): short hull count without casts 249 (754 B, caller 0x239d50 80);
// the index store split from the increment 153; that store before best_distance 153; the hull test before
// the done flag 201. On the original: the departure flag declared first at function scope, long/bool,
// 224/218 (767 B; retail's flag sits in the index argument's home, ours gives that home to the hull count).
// Round 480: Shared native point-difference distance/angle/both producers
// 203/213/213; with squared-length sum 203/213/213; paired squared terms
// with/without the named sum 213/213. Original body restored; count/departure homes remain.
// Round 41 (lane 14): retail's first departure test compares the y term with `fxch; fcompi; jb` (the exit
// test does not). Boolean departure with heading first and the `||` update 264, with memmove 273 (748 B,
// points/indices in EBP/EBX); that with `|=` 295; long departure with `||` and memmove 236; done-flag
// diagnostic on the memmove form 229.
// Round 480: Shared native point-difference distance/angle/both producers
// 203/213/213; with squared-length sum 203/213/213; paired squared terms
// with/without the named sum 213/213. Original body restored; count/departure homes remain.
// Round 495: Standard duplicate search with long/short result and short/long outer
// ordinal 243/243/235/235; overlap CRT forms 261/251/268/268. Original body restored;
// count/departure homes and persistent bound allocation remain.
// Round 348: independent short/native output ordinal with long/bool departure and
// memcpy/memmove 261/250/260/262/170/259/248/264; native ordinal with original
// long departure and memcpy retained at 170, 785/784 bytes, plain confirmed.
// On that graph, short/word produced length 242/242; earlier current/pass lifetimes
// 249/260; one native count for all admitted phases 274. Follow-ups restored.
// Round 351: Heading/departure/current lifetimes on the retained native output-ordinal graph;
// 204/215/254/244/209/245/244/228. Original executable source restored.
// Round 275: Native current/next indices together, crossed with Boolean departure,
// early heading and overlap CRT compaction 269/272/269/281/275/262/273/284. Every form loses
// the matched caller; original word indices, helper and complete body restored.
// Round 362: Independent produced-length increment, crossed with short/native output ordinal, long/bool departure and memcpy/memmove.
// 280/258/275/261/239/234/211/249. Original executable source restored.
// Round 470: Distinct lowest/candidate/compaction ordinal identities, subsets
// 1/2/4/3/5/6/7, then all with output ordinal named: 170/170/170/170/170/170/170/170. Original body
// restored; extra frame word and count/departure/bound/compaction homes remain.
// F338: Produced length derived from the output ordinal only at terminal/exhausted exits,
// long/short ordinal, long/bool departure and memcpy/memmove: 259/266/283/268/270/277/231/274.
// All restored; the extra frame word and count/departure/compaction homes remain.
// N331: Completion on the native output-ordinal graph, bool/byte/short/long with memcpy
// 226/226/244/246, overlap CRT 279/279/281/283. NOT kept: conditional completion requires
// an exact match; every form regresses and loses the reduced caller (80). Original body restored.
// DH306: complete candidate-ranking decision as bool/byte/short/long 170 each;
// both complete lowest and candidate decisions 170 each. Original body restored;
// extra frame word, count/departure homes and compaction boundary remain.
// M330: Eager-length bound/output-index advance/native compaction-extent ownership,
// four forms with memcpy then memmove: 294/212/212/298/317/220/220/319. The 220
// forms recover frame 0x14 and 784 bytes but regress; original body restored.
// Round 543: Eager produced-length exits on the native output-ordinal graph, classifier/
// geometry/compaction returns and combinations: 256/185/275/256/254/222/254; all with
// overlap CRT copy 255. All regress; original stores, exits and complete body restored.
// F346: Completed lowest-coordinate, candidate-ranking and hull-geometry lifetimes in
// seven subsets 170 each; all with overlap CRT 259. NOT kept: 762/784 bytes, caller 80.
// Original complete executable body restored.
// Round 43 (m3 lane 2, fast): short hull count as `while (hull_count < count)` with
// `indices[hull_count++] = current`, bool departure and direct `return hull_count` exits 243 (753 B;
// frame 0x14 as retail, but the count stays in ESI and the departure byte lands in the points home);
// that with previous_angle declared before the lowest scan 273, with a long count 271; the original
// with previous_angle declared first 207; the original's pass loop as `while (hull_count < count)`
// with `indices[hull_count] = current; hull_count++;` 267 (756 B). Original body restored.
// B385: Existing complete 2D magnitude with component/aggregate displacement, scalar/native
// angle producer and memcpy/memmove: 170/170/180/180/259/259/259/259. No byte match;
// native vector grouping, shared header and complete original executable source restored.
// B391: Actual lowest/current/candidate external point references, subsets 1-7, then
// complete external coordinate references: 170/170/170/170/170/170/170/170. Original
// complete body restored; extra frame word, count/departure and compaction homes remain.
// DH316: Unsigned-word/signed-64-bit pass, long/bool departure and memcpy/memmove:
// 257/254/187/264/319/299/299/292. NOT kept: all regress; two word CRT forms lose the
// caller. Original pass, state, copy, helpers and entire executable body restored.
// AC508: Actual unrounded distance/angle/delta domains, wide subsets 1/2/4/3/5/6/7:
// 234/216/255/249/263/265/259; native float CRT pair 170. NOT kept: no exact precision match;
// original body restored. Extra frame word and count/departure/compaction homes remain.
// F356: Existing equality predicate with shared/native/scalar/absolute coordinate producers, original long then Boolean departure:
// 208/208/170/170/254/254/248/248. NOT kept: no qualifying match or gain; original complete body restored.
// Lane 13 r58 (fast): one retail-shaped body (short hull count, `while (hull_count < count)` with
// `indices[hull_count++] = current`, bool departure and heading declared ahead of the lowest scan, memmove
// compaction) 265 (759 B; frame 0x14 as retail, but points in EBP and indices in EBX where retail has ESI/EBP, and
// the zeroed count via a zero register); on it departure declared first 265, `current` declared first 264, a
// separate `hull_count++` 265, memcpy 275 (751 B), the `||` departure update 273 (748 B).
// N354: Existing epsilon equality at departure/completion/both 171/170/171;
// both with bool/byte/short/word departure 248/248/175/175, overlap CRT 259.
// NOT kept: tie/regression; original helper bindings, state and complete body restored.
// F363: Native point-owned predicate, instance/static with bool/byte/short/long
// results: 170/164/171/170/170/164/171/170. NOT kept: six-point byte gain below
// threshold; extra frame word remains. Original helper, point type and body restored.
// B399: Complete scalar distance producers on the native output-ordinal graph: double
// displacements 172; native/wide squared length 170/172; native/wide paired squares 170/172;
// double displacements with native/wide sum or wide squares 173/172/172. Original body
// restored; extra frame word, count/departure homes and compaction remain.
// P303: Native-width lowest/candidate/compaction ordinals on the retained output-ordinal graph,
// subsets 1/2/4/3/5/6/7: 654/262/180/642/651/259/635; unsigned native candidate 262.
// NOT kept: every form regresses, some lose caller 0x239d50; original scans, output ordinal and body restored.
// F365: Lowest/distance/ranking rejection on the retained native output ordinal, masks 1/2/4/3/5/6/7, then classifier early return:
// 170/170/170/170/170/170/170/256 fast. NOT kept: no qualifying byte match; complete original body and helpers restored.
// B418: Native lowest-point state, aggregate/component initialization and both
// current-declaration priorities: 170 each; all four with prior heading before scan
// 207/207/206/206. NOT kept: grouped state needs a match; original body restored.
// B420: One spatial equality result serves departure and geometric completion,
// bool/byte/short/long with long then Boolean departure: 301/301/298/301/313/313/297/297.
// NOT kept: no exact match; original complete body restored.
// B424: Exact endpoint termination of admitted lowest/pass/candidate scans,
// subsets 1/2/4/3/5/6/7 then all with duplicate outer scan: 170/170/170/170/170/170/170/170.
// NOT kept: no exact match; original signed bounds and complete body restored.
// B427: First-hit duplicate search completed before copying, short/native outer and
// inner ordinals with memcpy/memmove: 251/251/248/255/252/264/252/262. NOT kept: no match or gain;
// complete original body restored. Extra frame word and count/departure homes remain.
// B430: Complete coordinate-bound producers on the retained native output ordinal,
// four producer orders, without/with paired angle bounds: 179 each. NOT kept: no
// match or gain; original body restored. Frame remains 0x18 versus native 0x14.
// F393: Actual classifier result short/long/int/dword, then complementary admission bool/byte/short/long:
// 170/170/170/170/170/170/170/170. NOT kept: no byte match; original complete body/helpers restored;
// extra frame word and produced-length/departure/count/compaction homes remain.
// P345: Actual advancing output cursor retaining the independent pass bound/eager length,
// long/short pass, long/bool departure and memcpy/memmove: 251/267/251/276/299/258/253/266.
// NOT kept: no byte match; original complete body restored; extra frame word remains.
// B451: Actual output cursor supplies produced length from its difference to
// indices, plain for/while, long/bool departure and memcpy/memmove: 266/271/250/275/266/271/250/275.
// NOT kept: no eligible exact count/storage graph. Original full body restored;
// extra frame word and count/departure/compaction homes remain.
// T58: Whole-scan current-point pointer/reference, indexed/advancing candidate, original/overlap CRT:
// 228/228/259/259/222/222/249/249. NOT kept: no eligible match or gain; complete original source restored.
// Extra frame word, produced-length/departure homes and compaction remain.
// MiniMax A (11-05): retail's compaction copies the first (i - j) entries from `indices` to `indices + j` (`lea ecx, [ebp + eax*2]` is the destination) where this body copies them the other way round, a behaviour difference; changing the direction alone leaves the score at 170 because the copy is still expanded inline; one 16-bit hull counter driving the outer loop with the increment at the top of the body, a bool departure and that copy 243 (frame 0x14 and the first loop as retail, but the count argument takes EBP, the points argument drops out of a register and the code shortens to 753 bytes); the same counter with a long hull count 227 and with a long departure 255; the short hull count alone 242 and a bool departure alone 248; no lower score.
// MiniMax A (11-05): one 16-bit hull counter with `while (hull_count < count)` and a bool departure 245 (frame 0x14 and the first loop's `mov edx, ebx` as retail, but the points argument drops out of a register, the indices argument takes EBP and the code shortens); the same counters both 16-bit with the two-counter body 259 (the same rotation); a 16-bit pass counter with the long hull count 261 (the frame stays 0x18); no lower score.
// M3 lane 15 r60 (fast with 0x239d50): retail's compaction pushes the size, `&indices[j]`, then `indices` (EBP), so the copy's
// destination is `indices` as here (the direction claim in the MiniMax line above is backwards). Retail-shaped body (short hull
// count, `while (hull_count < count)` with `indices[hull_count++] = current`, bool departure and heading before the lowest scan,
// `return hull_count` exits, memmove) 271 (750 bytes: points take EBP, the hull count ESI, indices reload into EBX each pass, the
// loop test is duplicated at the bottom); that with points2d_equal `__forceinline` 271 (same code); points2d_equal
// `__forceinline` on this body 170 (same code); the retail-shaped body with `goto finished` exits 265 (759, as lane 13 r58), with
// a long departure 242 (as lane 9 r27); this body with a short hull count 242 (795, 0x239d50 then 80); `hull_count = pass + 1`
// stored before the index 210.
// P385: Candidate geometric-admission outcome bool/byte/short/long, positive then complementary:
// 170/170/170/170/170/170/170/170. NOT kept: no exact frame/count/departure or compaction repair;
// original magnitude, ranking, loops, copy and complete body restored.
// Lane 11 round 80 (fast with 0x239d50; m = register-masked aligned count, this body m 85). Retail's loop head is
// top-tested with no bottom copy, the hull count lives at +0x10 (reloaded into EBX at the head and after the scan), the
// departure flag sits in the indices argument's home and the count is compared from its argument home. Short hull count
// with `while (hull_count < count)`, bool departure, heading before the scan and goto exits 275 (751 bytes, m 86), with
// return exits 273 (753), with a top `if (hull_count >= count) break;` 275; a `done` flag loop with the pass in an if/else
// and the compaction in its else arm 271 (754, m 78). With memmove for the compaction: goto form 265 (759, m 65), `done`
// form 242 (791, m 56: retail's top-tested head, flag home and three epilogues, but the hull count in ESI and the count in
// EBX), return form 271 (750). On the 242 form: departure as `? false : true` or `== false` 242 (same code), written out
// with `!(<)` and `>=` 230 (764, caller 0x239d50 lost), as `if (!left && !equal) left = true` 236 (762, caller lost), as an
// if/else pair 236 (762, caller lost); a long hull count with short casts 243; a `short total` scan bound 242 (same code);
// the lowest-point scan as an inline helper 242 (same code), on the goto form 260 (762); the append as an inline helper
// taking the hull count by address or reference 242 (same code), as the `while` condition with goto exits 242 (same code
// as the `done` form), with return exits 256 (767). Grid of 20 over those choices: long departure 243-251, heading and
// flag declared after the scan 248-251, return exits 254-257, nothing below 242. All restored.
// Round 224 (m3 lane 3, fast with 0x239d50; aligned counts in brackets, this body 104): retail's departure update is
// direct byte stores (0 between the two coordinate tests, 1 on a difference). `if (points2d_equal(...)) left_start =
// false; else left_start = true;` gives them with no setcc: on this body 168 at retail's 784 bytes [97] (a two-point
// gain, not kept), with memmove as well 169 (784) [102]; with a bool flag 256 (767); bool flag, that update and the
// angle declared before the scan 204 (784) [93]. This body's registers are retail's (count EBX, indices EBP, points
// ESI reloaded in the inner loop), and they come only with the long pass against a widened count (the extra frame
// word): a short pass 276 (751, points EBP); short pass and short hull count 226 (767); short hull count 239 (0x239d50
// then 80); `(short)pass < count` 211 (765, frame 0x14 but points EBP), with a cast index 227; cast index only 227
// (767, frame 0x18). Retail-shaped body (short hull count as the while counter, bool flag, angle first, memmove):
// return exits 271 (750) [109], goto exits 265 (759) [98]; with the if/else update and gotos 273 (748) [93]; with
// the equality written out in `left_start = !(...)` and gotos 267 (757) [88], then a long hull count 267 [89], five
// declaration orders 266-267 or 238 [88-89], memcpy 275 [96], a long current 282 (0x239d50 lost); the top test
// inside `for (;;)` with the compaction under it compiles as the goto form (273/267). Each of these keeps points in
// EBP, the hull count in ESI and reloads indices from its argument home, and rotates the loop test to the bottom;
// retail tests at the top (three back edges) and reloads the hull count from +0x10 at each join. An inline
// duplicate-removal helper taking the count by pointer: not inlined 331 (663), forceinline 271 (same code).
// Lane 6 r167 (fast with 0x239d50, which stays matched; base 169, aligned 174, masked 86): the compaction through memmove
// (retail's CRT call 0x320890; the copy overlaps) 170 at 784 B but masked 65, the compaction block then as retail's; the
// three exits as `return hull_count;` with no label 186 (768 B); points2d_differ as `>= eps || >= eps` 173 (788 B), as
// `!(< eps) || !(< eps)` 170 (masked 85); memmove plus the heading declared ahead of the lowest scan 204 (masked 63). Our
// pass counter sits in the dead indices home and the departure flag in the frame, retail the other way round.
// Round 70 (m3 lane 15, fast with 0x239d50): the departure as `equal ? false : true` 171 (786 B); the if/else departure (the
// 168 form) with the flag declared first at function scope 252, with the left-start exit nested 168 (re-measure: the 168
// form's code), with `short next` declared first in the pass 170, with previous_angle declared beside the current index 206; `bool
// left_start` with the plain update and the nested exit 248. Lead: retail stores the departure byte directly (0 between the
// coordinate tests, 1 on a difference) and its y test is `fxch; fcompi; jb` where the exit test's is `fcompi; jbe`, so the
// two comparisons are not one expression in retail; no form here gives the fxch.
// M3 lane 16 r108 (fast with 0x239d50, which stays matched unless noted; m = register-masked aligned count, this body m 92):
// a retail-shaped completion-flag body (match-only: the flag is set inside tests): heading and a bool departure flag set
// before the lowest scan, one long hull counter in `while (!done && (short)hull_count < count)` with `indices[(short)
// hull_count] = current; hull_count++;`, the three exits setting the flag, the compaction under `if (!done)` through
// memmove 228 (763 B, m 34: frame 0x14, the flag in the indices home, the hull count at +0x10, the top-tested head and
// retail's compaction call; left: the count keeps EBX where retail gives EBX to the hull count, so the hull count is
// read from memory at each use and `current = count` copies EBX where retail reloads the count's home); on it `short
// current = count` before the classifier call 134 (784 B, m 35, points/current move to EBX/ESI), current declared first
// in the block 227, the lowest-point state declared first 230, a long `hull_count < count` 128 (784 B, m 54, frame 0x18
// again), a short hull count 227 (765 B, caller 80), the flag at function scope or as a long 228 (same code), a long
// departure 239 (793 B), `for (hull_count = 0; ...)` with `indices[(short)hull_count++]` 227, current before the call
// with the long compare 184 (792 B), `short next` outside the loop 228 (same code), the equality helper's parameters
// declared the other way round, `(b, a)` with the calls `(&points[indices[0]], &points[next])` and the same arithmetic,
// 217 (791 B, m 35: the departure block then has retail's registers, indices[0] in ECX and next in EAX, but the closure
// test gains an fxch retail lacks), a positive equality helper `(b, a)` negated at the departure 208 (setcc departure).
// The same flag alone on this body 258 (768 B, caller 80). Diagnostic (value-changing): bounding the candidate scan by a constant takes the count out
// of the callee-saved registers (scan bound copied `mov edx, ebx` as retail) and gives the hull count ESI, so the
// candidate scan's bound is what keeps the count in EBX here.
// Round 171 (m3 lane 5, fast with 0x239d50): the candidate scan (j loop) as a static inline helper returning the next
// index and writing the best angle through a pointer 519 (511 B, not inlined), as __forceinline 171; a short hull
// count with memmove 233 (0x239d50 80); the departure flag renamed to sort before hull_count (same-size name-order
// tip) 169 (same code). NOT kept (6 points, under the 8-point bar; coordinator 11-11): the departure update as `left_start = left_start ||
// points2d_differ(...)`, the direct form of the flag set under `if (!left_start)`, 163 (plain; 785 B; it gives retail's direct departure stores, 0
// between the coordinate tests and 1 on a difference, as dwords). With memmove for the compaction as well 162 (784 B,
// masked 51 -> 37, plain 162; the compaction block is then retail's apart from the hull count's home), not kept
// (memmove alone is 170). On the 162 form: the flag bool/byte/char 264 (762 B, the function then returns `ret 8`: a
// parameter moves to a register), a short hull count 255 (0x239d50 80), `return hull_count` for the three gotos 183
// (763 B), a short pass counter 250, `(short)pass < count` 240, the difference predicate as `>= eps || >= eps` 169, as
// `!(< eps) || !(< eps)` 169. Left on 162: the frame word (widened count), the rotated pass loop, the long flag's
// dword stores and the hull count in the dead index home.
// m3 lane 1 r98 (fast with the file's functions; 0x239d50 matched unless noted, 0x23a6f0 129 as in the full build; control 161).
// New, all fruitless: `short current = count;` at function scope before the classifier call (on this two-counter body) 264
// (762 B, 0x239d50 80); that with the heading set before the lowest scan 241 (762 B, 0x239d50 80); `indices[hull_count] =
// current; hull_count++;` keeping the pass loop 248 (794 B); `previous_angle = best_angle;` ahead of `current = next;` 163;
// the compaction bound without the cast (`i < hull_count`) 161 (784 B, different code, no gain). Re-measured on this base:
// the heading before the lowest scan 211 (784 B); `++hull_count;` for `hull_count = pass + 1;` 270 (810 B; lane 13 r58 ran
// a separate increment on its while body); the current-first form with the first departure call in retail's operand order
// 264 (same score). Retail computes both departure differences as next - first (`fld [next]; fsub [first]`): the first call's
// (first, next) order on main is not retail's, which costs 1-2 points here (round 171's 162/163).
// m3 lane 3 r239 (fast with the file's functions; 0x239d50 matched throughout; control 161). Retail's closure test has no
// fxch (`fld eps; fcompi st(1); jbe` on both coordinates, falling into the epilogue): a positive `fabs < eps && fabs < eps`
// test, where `!points2d_differ(...)` compiles the second coordinate as `fxch; fcompi; jae`. On this body the closure as a
// positive points2d_equal helper (N354's completion form re-measured on this base) 159 (784 B); `hull_count = pass + 1;`
// after the candidate scan 204; one positive equality helper for both tests with `left_start || !points2d_equal(...)` 168.
// Done-flag family (match-only; lane 16 r108's body re-measured 228 at 763 B): with the positive closure 229 (masked 45 ->
// 42, the fxch gone), plus `short current = count;` before the classifier call 150 (784 B), plus the departure as
// `left_start = left_start || points2d_differ(next, first)` 150, or lowest_y declared before lowest_x 148 (masked 47 each).
// Left in every family: retail caches the hull count in EBX at its top-tested loop head and reads the count from its home.
// P485: First departing index/one-based position owns hull departure history,
// short/word/long/dword 279/277/193/193 and 277/277/188/188. NOT kept: no byte
// match; original Boolean-valued history, eager length, loops and whole body restored.
// Native frame 0x14, count/departure argument reuse and scan bound remain.
// M3 lane 15 r83 (fast, 0x239d50 matched each time): `__assume` on points, on indices, on both, and `count <=
// MAXIMUM_POLYGON_POINTS` 161 each (same code); one hull counter (`while ((short)hull_count < count)`, `indices[(short)
// hull_count] = current; hull_count++;`) with the closure as `if (!left_start || points2d_differ(...)) continue; goto
// finished;` 331 (695 B). Compile-only: that closure on this body is the same code; the one-counter `while`, `for (; c; )`
// and `for (;;) { if (!c) break; ...}` all rotate the pass loop (test copied to its foot).
// m3 lane 1 r103 (fast with the file's functions, 0x239d50 matched in each; masked = register-masked aligned count; control
// 161). Completion-flag family (match-only): `while (!done && (short)hull_count < count)` with `indices[(short)hull_count] =
// current; hull_count++;`, heading and a bool departure flag set before the lowest scan, `short current = count;` at
// function scope before the classifier call, the departure as `if (!left_start) left_start = points2d_differ(&points[next],
// &points[indices[0]]);`, `if (next == NONE) done = true; else { departure; if (next == indices[0]) done = true; else if
// (left_start && <positive closure, both coordinates `< eps`>) done = true; }`, memmove compaction under `if (!done)`: 120
// (784 B, masked 38; the lowest score so far). Left: points EBX, current ESI, count EDI and the hull count ECX in the hull
// loop where retail has points ESI, current EDI, the count read from its home and the hull count EBX; the closure's success
// jumps to a shared exit where retail falls into its own epilogue. On it: current declared after the classifier call 215
// (791 B, masked 35: the prologue is then retail's exactly, but the count keeps EBX in the hull loop and the hull count takes
// ECX), declared just before the lowest scan 216, the departure flag declared first 215; the closure through
// `!points2d_differ(...)` 134 (masked 33: retail's closure layout with an fxch retail lacks), the same as `done = next ==
// indices[0] || left_start && !points2d_differ(...)` 134 (same code); the positive closure as `!(>= || >=)` 131 (791 B), as
// a separate `if` 149, constant first 120 (same code). Same code as the 120 form: current declared before the hull count;
// as the 215 form: the flag declared before the scan, `indices[(short)hull_count++]`, previous_angle after left_start.
// Without the flag, on this body: `if (!left_start) left_start = points2d_differ(&points[next], &points[indices[0]]);` 170
// (masked 61), with a bool flag 264 (762 B, 0x239d50 80).
// More r103 flag forms (on the 215 form, current declared after the call; all match-only, none lower): main's `left_start =
// left_start || points2d_differ(...)` 215 (same code), the flag declared at function scope 215, heading and departure flag
// after the lowest scan 244, the closure through `!points2d_differ` 227 (763 B), `for (hull_count = 0; ...; )` 243, `count >
// (short)hull_count` 215, memcpy for the compaction 234 (755 B, the copy inlined); the lowest-point scan as an inline helper
// returning the index (current from its result) 216 (791 B), forced inline with current declared first 244; as plain
// `static inline` it is not inlined (680 B, 343).
// P492: Float root/angle/equality-absolute API subsets 1/2/4/3/5/6/7,
// then standard float overloads: 161/161/161/161/161/161/161/161.
// NOT kept: extra frame word and count/departure/produced-length homes
// unchanged; original numeric APIs, predicate and complete body restored.
// m3 lane 4 r199 (fast with the file's functions; 0x239d50 matched throughout; control 161). Retail read in full: one dword
// hull counter at F+0x10, top-tested (`mov ebx, [F+0x10]; cmp bx, word [count]`), `indices[(short)hull_count] = current`
// then the increment stored back, all three pass exits and the compaction's `j < i` exit into one epilogue returning BX,
// the departure flag a byte in the indices home, `if (!left_start) left_start = differ(next, first)` (its y test with the
// fxch), the closure positive (both coordinates `fld eps; fcompi; jbe head`, no fxch), the heading zeroed and the flag
// cleared before the lowest scan, current reloaded from the count home after the classifier call. As plain C (one hull
// counter in `while ((short)hull_count < count)`, `return hull_count;` at the three exits, that departure and closure, bool
// flag and heading before the lowest scan): 262 (731 B: points EBP, count ESI, the pass test moves); current declared
// before the call 262 (same code); the closure as `!points2d_differ(...)` 269 (747 B); a long flag 290; the heading and
// flag after the lowest scan 289; the departure as `left_start = left_start || differ(next, first)` 262 (same code).
// On this body: the three gotos as `return hull_count;` with the positive closure 170 (763 B).
// M3 lane 11 r103 (fast with 0x239d50, matched each time). Lane 1 r103's completion-flag form re-measured 120 (784 B; current
// declared at function scope before the classifier call). On it: current assigned after the classifier call 215 (791 B,
// prologue exact but `count` takes EBX for the whole function), current assigned just before the lowest scan 216, the loop
// test as `(short)hull_count < count && !done` 211 (767 B), the candidate scan as a forceinline helper taking the count by
// value 189 (784 B; on the after-call form 212). Diagnostic only (volatile parameter reads, not keepable this round): with
// both `current = count` after the call and the loop test reading the count through a volatile view, 117 (767 B): retail's
// prologue, current reloaded from the count's home, points ESI, current EDI and the hull count cached in EBX; left were the
// lowest-point init order (lowest_y first), the loop entry `jmp` to a top test comparing with the count's home, the
// departure block's ECX/EAX naming and retail's separate epilogue for the classifier-fail path. Either read alone 216/215.
// So retail never gives `count` a register; a plain read through its address (`*&count` or a const pointer) is folded
// away (215).
// M3 lane 13 r96 (fast with 0x239d50/0x239b80, both MATCH unless noted; control 161; the 144 form plain-confirmed with the
// file's functions). Kept: the difference helper measures the displacement from its first point to its second (`to - from`)
// and both calls pass (first hull point, next): 161 -> 144 (784 B). Retail subtracts first from next in both the departure and
// the closure and loads the first index before next's (`movsx ecx, [ebp]` then `movsx eax, dx`), which this gives (main had
// `a - b` with the closure's arguments the other way round). Before it: the departure call alone with (next, first) 162
// (retail's subtraction, but next's index loads first). On the 144 form: a positive equality helper negated at the departure
// 161; the departure flag `bool` 264 (762 B, 0x239d50 80); `(short)pass < count` 240; one long hull counter in `while
// ((short)hull_count < count)` 236 (759 B); the heading zeroed before the lowest scan 213. Diagnostic (match-only): lane 1
// r103's completion-flag body with this helper convention, a positive written-out closure and `current` at function scope
// 116 (784 B; count EDI, points EBX, current ESI, hull count cached in ECX where retail has count in its home, points ESI,
// current EDI and the hull count cached in EBX).
// M3 lane 10 r110 (fast with 0x239d50 and 0x239b80, both matched each time; control 144). Reading: retail's hull loop is
// top-tested with every back edge jumping to its head, which is what jump threading of a completion flag gives (any plain
// loop here is rotated); retail never makes `count` a register variable (after the classifier call `current` is reloaded
// from count's home and the lowest scan bounds on an EDX copy of the call's EBX argument). Without a flag: one hull counter
// in `while ((short)hull_count < count)` with a bool departure flag, `if (!left_start) left_start = points2d_differ(...)`, the
// positive written-out closure and the three gotos 267 (757 B: frame 0x14 and the stack convention as retail, `count` in
// memory, but points takes EBP for the whole function and the flag the points home, indices reloaded into EBX; the loop is
// rotated); that with a long flag 247 (759 B), the closure as `!points2d_differ` 265, the departure as `left_start =
// left_start || ...` 267, `short current = count;` before the classifier call 251 (746 B); the compaction inside the loop's
// exit test (`for (;;) { if ((short)hull_count >= count) { compaction; break; } ... }`, breaks for the gotos) 267 and 251 (the
// same code: the compiler moves it out and rotates). On main's body a bool flag 264 (762 B: count passed in EAX, 0x239d50
// 80). Completion-flag family (match-only) re-measured: current before the call 116 (784 B), the flag declared after the
// heading 116 (same code), current after the call 216 (791 B; prologue, frame, flag slot, points ESI and indices EBP all
// retail's, but `count` keeps EBX for the whole function so the hull count only gets ECX); on that, `dword hull_count` 216,
// lowest_y declared first 216, the closure as `!points2d_differ` 217.
// P536: Explicit unrounded distance/heading/short-circuit absolute-result carriers,
// subsets 1/2/4/3/5/6/7 then complete with both coordinate differences named:
// 144/144/162/144/162/162/162/162. NOT kept: no exact result-transport/frame recovery;
// original real consumers, private predicate and complete body restored.
// P538: Actual missing-successor outcome at the terminal edge, positive/complementary
// bool/byte/short/long: 144/144/144/144/144/144/144/144. NOT kept: no native frame,
// count/departure-home or compaction repair; original producer, terminal edge and complete body restored.
// P547: Complete point2f displacement/opposite-heading producers, original/aggregate/shared
// difference combinations: 154/154/144/154/154/144/154/154. NOT kept: no native frame/count-home
// recovery; original scalars, closure helper, compaction and complete body restored.
// P549: Persistent multiuse selected-distance/angle/delta workspaces, seven subsets,
// then all with the existing successor ordinal retained across passes: eight at 144.
// NOT kept: extra frame word, count/departure/produced-length homes and loop head remain.
// Original complete body and declaration scopes restored.
// P551: Standalone complete lowest-point replacement/retention outcomes in
// bool/byte/short/long: 144/144/144/144/144/144/144/144. NOT kept: no exact frame/count-home repair;
// original body restored. Candidate decisions, all lazy observations and compaction unchanged.
// Round 252 (m3 lane 3, fast with 0x239d50/0x239b80, both matched; control 144). Main's candidate scan is retail's apart
// from frame offsets; the outer region differs in who holds EBX (ours the count, reloaded after the scan; retail the hull
// count, reloaded from +0x10) and in the widened count's frame slot. Main's closure as `if (!left_start ||
// points2d_differ(...)) continue; goto finished;` on the two-counter loop 144 (same code); `hull_count = pass + 1;` ahead
// of the index store 207; `dword hull_count` 144; `dword left_start` 144 (same code each); a `point2f const *origin =
// &points[current];` local for the candidate scan's four reads 216. Re-measured lane 15 r83's one-counter `continue` form
// 331 (695 B: the difference helper is then called out of line twice). Body unchanged.
// P583: Inclusive final-ordinal lowest/pass/candidate bounds, seven subsets, then
// one immutable shared final ordinal: 279/260/260/248/238/249/238/266. NOT kept: no exact native bound/frame
// recovery; original signed loops, observations and complete body restored.
// P586: Independent native real-home identities for the minimum pair, previous heading,
// selected distance/heading/turn and candidate distance/heading/turn: eight at 144.
// NOT kept: no frame/count/departure-home recovery; original complete body restored.
// b8H (11-17) walk against retail, fast build on r836: no logic or structure difference found, 144 unchanged.
// Walked 0x239e50-0x23a15d block by block against ours (same work on the same side of every jcc, NaN included):
// hull count 0 at 0x239e65 and the == 2 gate at 0x239e72/0x239e76; lowest scan 0x239eb0-0x239ef9 (branches at 0x239eba,
// 0x239ebf, 0x239ecc, 0x239ed8, 0x239ee5; FLT_MAX 0x44aed4, eps 0x45dbdc, -eps 0x45ddfc, -FLT_MAX 0x4409d4 read);
// candidate scan 0x239f55-0x23a016 (distance > 0.000244140625 from 0x45de54 at 0x239f7d-0x239f81, atan2(pj - cur) at
// 0x239f87-0x239f91, wrap by g_55e470 at 0x239fb0, accept/skip at 0x239fc4-0x23a009); departure 0x23a040-0x23a084 and
// closure 0x23a089-0x23a0d4 (both next - first, first index loaded before next's at 0x23a048); compaction
// 0x23a0e7-0x23a14f (2*(i - j) bytes from &indices[j] to indices, hull count = i - j as a dword at 0x23a13e).
// One codegen-only NaN difference, not a source one: our closure's y test compiles with fxch + jb (a NaN dy leaves the
// loop), retail's is fld eps; fcompi; jbe 0x239f10 at 0x23a0d4 (a NaN dy continues). The written-out positive closure
// gives retail's form but scores 159 (lane r239), so it is not applied. Still different: frame 0x18 against 0x14,
// the dword departure flag against retail's byte in the indices home, and the hull count's home.
// m3 lane 11 r110 (fast with 0x239d50 and 0x239b80, both matched each time; control 144): the count bound as
// `short const &limit = count;` for the hull and candidate-scan bounds 144 (same code: the binding folds, count keeps
// EBX); a redundant `if (0 < count)` guard around the candidate scan 149, around the hull loop 247; the first hull
// index bound as `short const &first = indices[0];` for its six reads 144 (same code); the departure as
// `if (!left_start) left_start = points2d_differ(...)` 162.
// m3 lane 7 r174 (fast with 0x239d50 and 0x239b80, both matched each time; control 144): `hull_count = pass + 1;` moved
// after the candidate scan (ahead of `current = next`) 187; the hull count indexing and incrementing itself beside the pass
// counter (`indices[hull_count] = current; hull_count++;`) 248 (794 B); best_distance declared last of the pass's four 144
// (same code); the pass loop tested on `(short)hull_count < count` with the pass counter kept for the index 250 (795 B); a
// `point2f const *point` for the lowest scan's six reads 144 (same code). Retail's outer region caches the hull count in EBX
// (its home +0x10 reloaded after the candidate scan, which leaves EBX unused); ours caches the count there instead.
// Duplicate scan from the second index 265, with cached key 265, search before
// the suffix move 222. A short suffix count 144, with a short hull-pass ordinal
// 249. Current after the successor transfer 144, heading published on
// continuation 177, both index and heading published on continuation 253.
// NOT kept: the 144 forms leave the extra frame word and the departure home.
// Input end-pointer bounds with the original short ordinals in the lowest/candidate/both scans 211/250/231;
// derive the ordinal at selection in the lowest/candidate/both scans 270/263/279; candidate/both with byte departure
// 249/297. NOT kept: the lowest-only bound gives frame 0x14 but changes the register allocation at +0x4;
// every candidate endpoint form regresses and loses the matched caller 0x239d50. The 0x18 frame and hull-count home remain.
// m3 lane 13 r109 (fast with 0x239d50 and 0x239b80, both MATCH unless noted; control 144). Re-measured: a bool departure
// flag alone 264 (762 B: the count then arrives in EAX, 0x239d50 80). New: the bool flag with the count read once through
// its address for the classifier call (`short const *const count_home = &count;`, a match-only form) 262 (762 B: the stack
// convention stays and 0x239d50 matches, the flag takes the indices home as retail, but the frame is 0x10 because the hull
// count moves into the count's dead home); every count read through that pointer 262 (same code: folded, the count keeps
// EBX). On the completion-flag body (match-only): bool departure and done flags, `current` at function scope, the positive
// written-out closure and the count_home call 117 (784 B; frame 0x14 and the flag byte in the indices home as retail; left:
// count EDI, points EBX, current ESI and the hull count cached in ECX where retail has the count in memory, points ESI,
// current EDI and the hull count in EBX); that with a short hull count 250 (749 B). Retail never caches the count in a
// register, even in the candidate scan where EBX is free, so the count is not a register candidate there at all.
// M3 lane 15 r99 (fast with the file's nine functions; 0x239d50 MATCH unless noted; [n] = aligned differing lines, control 144
// [137]). Diagnostic: count as a by-value one-short record parameter 144 (same code: the member is promoted like a scalar). A
// named copy of count for the classifier call and the first scan's bound 144 (same code). One short hull counter in `while
// (hull_count < count)` re-measured 236 (759 B) [147], with a bool flag 236 [122]: the frame, the count's EDX copy for the first
// scan and its word reads from the home in the hull loop are then retail's, but points takes EBP, the hull count ESI and indices
// only a per-pass EBX. A 24-form grid on that one-counter body (heading and flag before the lowest scan, the `if (!left_start)`
// departure, the positive written-out closure): exits as three returns, a completion flag or the gotos; a short or long
// counter; current declared before or after the classifier call; a bool or long departure flag. Returns: 261, 267, 261, 291
// (733 B) with the short counter and 262, 269, 262, 290 (731 B) with the long one [93-104]. Flag with a short counter 254, 254,
// 236, 265 (749-762 B; 0x239d50 80 in all four, the count arrives in EAX). Flag with a long counter: current before + bool 116
// (784 B) [109] (lane 1 r103's form), before + long 229 (794 B), after + bool 216 (791 B) [84: retail's prologue; left: count
// in EBX for the whole function with the hull count cached in ECX], after + long 238. Gotos: 251, 252, 267, 247 (746-759 B)
// [113-159], the same with the long counter 251, 252, 267, 247. The completion flag as direct conditions (`done = next ==
// NONE; if (!done) { departure; done = next == indices[0] || left_start && !points2d_differ(...); }`) 162 (797 B), the `||`
// departure 162, the written-out closure 159 with either departure; `if (next == NONE) done = true; else { departure; done =
// ...; }` 121 (791 B), with the written-out closure 116: the gain does not hold in the direct form, so the flag stays
// match-only. On the after + bool flag form: a named copy of count for the call and the scan 216 (same code), for the scan
// alone 216, current started at NONE 215, the candidate scan as a guarded do/while 264 (759 B, 0x239d50 lost). Reading: with
// one hull counter and no flag our build already splits the count as retail does (EBX for the call, EDX for the first scan,
// its home afterwards); with the flag it gives retail's points ESI, current EDI and indices EBP but keeps the count in EBX. No
// form gives both.
// M3 lane 14 r114 (fast with 0x239d50 and 0x239b80; control 144; one-object link screen first, 32 forms): retail's hull loop
// is not inverted (the `(short)hull count < count` test sits at the loop head, reached by a jmp over the alignment pad, and
// every back edge from the closure goes to it), the hull count is the only pass counter (reloaded into EBX from +0x10 at
// the head and after the candidate scan), and the departure flag is a byte in the indices home. On the one-counter
// `while` body: short counter, bool flag, heading and flag declared before the lowest scan, gotos 265 (759 B; screen best,
// frame 0x14 as retail, but the loop is inverted); the same with a long counter 264; the declarations after the lowest scan
// 266; the three exits as returns 265 (749 B); short counter with a long flag 242 (759 B). The loop's end written as
// `if (!left_start || points2d_differ(...)) continue; goto finished;` on that body (screen only) loses 25 rows.
// Still-at-start state as bool/byte/short/long with short-circuit update 264/264/265/265;
// explicit update 262/262/260/263. NOT kept: the 0x14 frame returns, but each form shortens
// the body by at least 21 bytes and changes the matched caller's convention.
// The pass bound still occupies a separate word. The result and departure homes differ. shared short ordinal for
// lowest/candidate 144, lowest/duplicate row 144, lowest/duplicate search 144, candidate/duplicate row 144,
// candidate/duplicate search 144, lowest/candidate/duplicate row 144, lowest/candidate/duplicate search 144,
// shared long lowest/candidate ordinal 651. NOT kept: The seven shared short scan ordinals tie without moving any
// stack home. The shared long ordinal lengthens the function to 1095 bytes.
// M3 lane 4 r219 (fast with 0x239d50 and 0x239b80, both MATCH each time; control 144): the count read once through
// `short const *const count_home = &count;` for the classifier, a bool flag and the compaction through memcpy (retail
// calls the CRT memcpy) 256 (767 B); count_home with memcpy 145; count_home alone 144 (same code). One hull counter
// `while ((short)hull_count < count)` with `indices[(short)hull_count] = current; hull_count++;`, the bool flag and the
// heading set before the lowest scan, memcpy and main's gotos 260 (757 B): frame 0x14, the hull count at +0x10, the flag
// byte in the indices home and the early heading are retail's; left: the pass loop is rotated (retail tests at its head,
// reached by a jmp, with the closure's back edges going there), and the candidate scan loses its `0 < count` guard, so our
// compiler knows count > 0 inside the pass loop while retail re-reads the count from its home every time. On that 260
// form: the pass bound or the classifier argument through a forceinline `short const &` accessor 260/260 (folds, the
// count stays in EBX); `for (;;)` with the bound test first 260 (rotated the same way).
// M3 lane 12 r148 (fast with 0x239d50 and 0x239b80, both MATCH each time; main 144). On lane 1 r103's completion-flag body
// (match-only; re-measured 116, frame 0x14, flag byte and hull-count home as retail): the hull append through a forced-inline
// helper taking the hull count by pointer 116 (same code: the pointer is scalar-replaced); the compaction through memcpy
// 217 (the copy is expanded inline as `rep movs`; it gives retail's prologue to +0x1d, points in ESI and count in EBX, but
// retail calls the CRT's memmove at 0x320890, as matched 0x18e470 does); `if (classifier != 2) return 0;` with the hull
// count declared after it 237; `if (done) return hull_count;` ahead of the compaction in place of `if (!done)` 169 (763 B);
// the heading declared and zeroed at function scope before the classifier call 121. Body unchanged.
// M3 lane 13 r123 (fast with 0x239d50 and 0x239b80, both MATCH each time; main 144, difflib-aligned 137, register-masked 58).
// What still keeps the count in EBX on the completion-flag form (match-only; `current = count` after the classifier call,
// re-measured 216 at 791 B, aligned 84, masked 37: only the count's EBX against retail's home reads with the hull count
// cached in EBX, the scan's EDX copy, and the exit and compaction epilogues differ). On it: the lowest scan through a
// forced-inline helper taking the count by value 216 (same code), the candidate scan through one returning the next index
// with the heading through a pointer 213 (784 B, aligned 95), both 213 (same code as the second: by-value copies of the
// count fold back into it); the hull count as a one-member aggregate local (diagnostic) 216 (same code, scalar-replaced);
// the count read through a `short const &` local for the pass test, the pass and candidate tests, every use after the
// call, or bound inside the block 216 each (same code: the reference folds). Without the flag, re-measured: one hull
// counter in `while ((short)hull_count < count)` with a bool departure flag and three returns 269 (747 B, aligned 143), with
// main's gotos 265 (759 B, aligned 118), with a long flag 252 (752 B), with `return (short)hull_count` 269 (same code).
// Reading: retail's hull count and count both behave as values the candidate scan's sqrt/atan2 may change (reloaded after
// it, never held across it), which no folded spelling reproduces. Body unchanged.
// M3 lane 2 r111 (fast with 0x239d50 and 0x239b80, both MATCH unless noted; control 144, aligned 84, masked 36): the
// completion-flag body (match-only; bool departure and done flags and the heading ahead of the lowest scan, one long
// counter in `while (!done && (short)hull_count < count)`, positive closure, compaction under `if (!done)`) rebuilt 210
// (784 B, frame 0x14, masked 19: left are the count in EBX, the hull count cached in ECX and the pass test repeated at the
// foot). A grid of {short, long with casts} counter x {`indices[hull_count++] = current`, store then increment} x {flag
// exits, three returns}: the append spelling never changes the code; long + flags 210, short + flags 236 (762 B, the count
// arrives in EAX, 0x239d50 80), long + returns 269 (747 B), short + returns 265 (749 B). Diagnostics, all removed: the
// `standard` marker on main's body and on the four flag/return bodies 221/231/292/265/295 with 0x239d50 at 34 each; the
// count's address stored to a global gives retail's memory compare in the candidate scan and a reload after it, but the
// count is still cached in EBX through the pass loop (flag body 171 at 794 B, masked 22; short counter 222 at 784 B; main's
// body 234); the hull count's address stored to a global gives retail's top-tested pass loop behind a jump (240 at 784 B)
// with other registers. Retail loads the count into EBX only as the classifier's argument, copies it to EDX for the lowest
// scan, reads its home again for `current = count` after the call and compares it from memory either side of the index
// store; EBX then caches the hull count.
// M3 lane 2 r115 (fast with 0x239d50 and 0x239b80, both MATCH each time; control 144, aligned 58 with registers and
// slots masked; body unchanged). Reading of retail's entry: EBX and EDI are only the classifier's argument registers;
// after the call the count is copied EBX -> EDX for the lowest scan, `current` is loaded again from the count's home
// (so `short current = count;` stands ahead of the call and is rematerialised after it), and from the pass loop on the
// count has no register at all (three compares against its home per pass) while the hull count owns EBX with its cell
// at +0x10. Re-measured: the one-counter body with main's gotos 265 (759 B); the completion-flag body (match-only)
// with `current` after the call 216 (791 B, aligned 84 unmasked), with `current` ahead of the call 116 (784 B). In both
// flag bodies ours gives the count a callee-saved register for the pass loop (EBX or EDI) and the hull count only ECX.
// Diagnostics, each reverted at once (an unreachable call taking the address, or the address stored to a global): the
// hull count's address taken unreachably on the one-counter body 230 (762 B: `inc dword [hull count]`, the scan's
// bound compared from memory, the loop still rotated); with the count's as well 238 (792 B); with all three parameters'
// too 252; the count's address taken unreachably on the flag body 216 (same code) and on the `current`-first flag body
// 212 (784 B: the count still cached in EDI); stored to a global on the flag body: both 240 (784 B, aligned 182), the
// hull count's alone 242 (768 B), the count's alone 178 (807 B, aligned 88), both on the `current`-first body 245. So
// neither an address-taken nor an escaping count or hull count gives retail's allocation; what ranks the hull count
// above the count for the fourth callee-saved register is still open.
// M3 lane 6 r214 (fast with 0x239d50, MATCH throughout; control 144): a retail-shaped body (one long hull counter as
// `while ((short)hull_count < count)`, bool flag, heading zeroed before the lowest scan, memmove, return exits) whose
// pass body ends in a `return` with the not-closed paths as `continue` (no latch block, to test for retail's top-tested
// head) 345 (655 B: the two difference tests merge into one); with a long flag 295 (683 B); with a short hull counter
// 343 (657 B); the plain return-exit form re-measured 269 (747 B); on it `short current = count;` at function scope
// ahead of the classifier call 271 (748 B). Body unchanged.
// Compaction after the complete walk uses input count 195, republished result 264, separate
// compacted count 250, or named input bound 195. Starting each scan at the first index with
// a predecessor gives 195/257/247/195. NOT kept: all retain the extra frame word and raise the score.
// Equality bounds in lowest scan, hull walk and candidate scan, all seven
// subsets 144. Direct post-test hull walk 267. NOT kept: equality leaves the
// 0x18 frame, and the post-test walk reaches 0x14 but shortens the body to
// 759 bytes and moves the caller to 80.
// Start index held for one output pass, each candidate, the lazy tie result, or the ranking rejection.
// Short and long start indices: 263/249/144/144/237/229/247/247.
// NOT kept: The short read before ranking reaches frame 0x14 but passes count in EAX and raises the score. The two short tie-only forms tie. The pass bound still adds a frame word, and the count and departure homes differ.
// Completed lowest-point scan extent as pass/candidate/compaction bound, seven subsets:
// 144/251/154/225/155/256/256. Signed-word pass with the completed extent at both traversal bounds 244.
// NOT kept: the two-bound form recovers frame 0x14 but raises the score and changes the caller.
// Round 499: sole produced length with equality bound, top and bottom in signed word, full width and unsigned word,
// then signed word with Boolean departure.
// Fast scores in order 251/260/253/249/273/246/228/224.
// NOT kept: Seven forms recover the 0x14 frame. The best scores 224 at retail length and changes the matched caller
// 0x239d50. Every form raises the target score.
// The wider pass bound still occupies the extra frame word, and retail’s count and departure homes differ.
// Separate signed-word loop bounds on pass, candidate, lowest/candidate,
// pass/candidate, lowest/pass or all three 144 each. A signed-word pass
// with its own bound, alone or with a signed-word candidate bound 250/250.
// NOT kept: the copies fold, and the short pass keeps the extra frame word.
// The result and departure homes remain.
// Independent append increment with long or short pass 270/249, pass advanced from published length 144/263,
// pass advanced from incremented length 242/237, short pass and short length incremented independently 249,
// short feedback with fixed compaction prefix 249. NOT kept: the forms reaching frame 0x14 shorten the
// function to 760–762 bytes and regress. The long published-length form ties at frame 0x18.
// M3 lane 14 r135 (fast with 0x239d50): one hull counter as the while variable, seven combinations of a bool/long flag,
// short/long hull count, the short compare and the heading first 233-265 (759-762 B, the loop rotated); main's body with a
// bool flag 264 (the count moves to EAX, `ret 8`, 0x239d50 80) and with the count read once through its address 262 (frame
// 0x10, caller matched; the hull count takes the count's home); the one-counter body with a bool flag, a long hull count, the
// heading first and `short current = count;` above the classifier call 156 at 784 B (count on the stack, frame 0x14, flag
// byte in the indices home and hull count at +0x10 as retail; left: the rotated pass loop, points/current/count in
// EBX/ESI/EDI, the closure's fxch); on it a positive two-axis equality helper for the closure 153, a short hull count 251,
// the short compare 251, the heading after the scan 222, return exits 248.
// M3 lane 16 r165 (fast with 0x239d50 and 0x239b80, both MATCH throughout; control 144): one long hull counter in a
// two-part loop condition `while ((short)hull_count < count && next != NONE)` (no flag; next started at current, the
// two closure exits under `if (next != NONE)`, the compaction skipped after a NONE exit) 251 (793 B: points and indices
// lose their registers); the departure flag declared at function scope ahead of the hull count 262 (764 B); the lowest
// scan's two coordinates in their own `{}` block 144; the classifier's result named before its test 144; a named point
// pointer in the lowest scan 144 (the last three the same code).
// M3 lane 1 r147 (fast with 0x239d50 and 0x239b80; control 144): loop indices widened to long: the lowest scan's 645
// (1095 B, the scan unrolled), the candidate scan's 251 (0x239d50 34), the compaction's two 288 (739 B, 0x239d50 80), the
// lowest and candidate scans' 651 (1095 B), all four 619 (1072 B).
// M3 lane 12 r167 (h2m fast with 0x239d50 and 0x239b80, MATCH in each unless noted; control 144): the pass loop as
// `while ((short)hull_count < count)` with `indices[hull_count] = current; hull_count++;` at its top 248 (759 B: frame 0x14
// and the scan bound copied into EDX as retail, but still rotated, points in EBP); with `indices[hull_count++] = current`
// 248 and with a bool flag 248 (same code); a long compare 260 (764 B); main's loop with `++hull_count` 270 (810 B), with
// `indices[hull_count] = current` 272 (807 B, 0x239d50 80). Body unchanged.
// The frame stays at 0x18 rather than 0x14. The departure flag and produced count still need the dead
// argument byte and EBX. Tried candidate decision from three ranking branches 144, three ranking
// branches with one start-index read 144, candidate rejection gates with one start-index read 144,
// distance and ranking rejection gates 144, three ranking branches with Boolean departure 264, three
// ranking branches and one start read with Boolean departure 264, candidate rejection gates with
// Boolean departure 264, distance and ranking rejection gates with Boolean departure 264. NOT kept: The
// four ranking forms tie with the original departure width. A Boolean departure shortens the body and
// changes the caller.
// M3 lane 2 r131 (H2M_FAST with 0x239d50 and 0x239b80, MATCH unless noted; control 144): the completion-flag body (lane 1
// r103 / lane 13 r96, compaction under `if (!done)`) re-measured 116 (784 B, masked 39); with the compaction unconditional 173
// (762 B); on 116, count read through a const volatile view of the parameter in the hull loop test 224 (794 B), there and in
// the candidate loop 229 (0x239d50 34), in all three loops 235 (0x239d50 34), in the candidate loop alone 242 (0x239d50 34).
// On 116 the homes left are points (retail ESI, ours EBX after the classifier call), current (retail EDI) and count (never
// a register in retail). Body unchanged.
// M3 lane 12 r174 (h2m fast with 0x239d50 and 0x239b80, both MATCH throughout; control 144): ours keeps a long copy of
// count in a frame cell for `pass < count` (the 0x18 frame's extra dword), holds count in EBX through the pass loop and
// gives the hull count the dead indices home, where retail's counter is the hull count itself in its own cell. The pass
// bound compared as a word, `(short)pass < count`, 240 (784 B, frame 0x14, points then EBP); the closure written `if
// (!left_start || points2d_differ(...)) continue; goto finished;` 144 (same code); both 240; the departure flag declared
// beside previous_angle after the lowest scan 240; `hull_count = pass + 1;` ahead of the index store 207. Body unchanged.
// M3 lane 4 r246 (H2M_FAST with 0x239d50 and 0x239b80, MATCH unless noted; control 144). Completion-flag family (match-only):
// lane 1 r103's body (`while (!done && (short)hull_count < count)`, `if (!left_start) left_start = differ(first, next)`, the
// positive written-out closure, memmove under `if (!done)`) with `current = count` after the classifier call and BOTH that
// read and the hull test through the parameter's volatile view 109 (767 B), with lowest_y declared before lowest_x 107: the
// prologue, lowest scan, candidate scan and departure are then retail's instruction for instruction. Left: the hull test
// (`movsx ecx, word [count]; movsx eax, bx; cmp eax, ecx` for retail's `cmp bx, word [count]`, and retail's `jmp` over the
// head's alignment), the compaction's scratch naming, retail's own epilogue for the compaction's normal end, the eps load
// ahead of the count load. On 107: the current read placed after the lowest-point declarations 107, the compaction compare
// written `indices[i] == indices[j]` 107; with only the current read volatile 217, with the hull test through a plain or
// cast address read instead 217 / 217, both through address reads 216, both through a `short const *const` to the count 216
// (the count then takes EBX for the whole body). Reading: the volatile views keep the count out of the register allocation
// (its lowest-scan bound then reuses the classifier's EBX argument, `mov edx, ebx`, as retail); one plain hull-test or
// current read gives it a register. A grid of 32 plain flag bodies (test `(short)hull_count < count` or `count >
// (short)hull_count`, long/short hull count, current set after the call or initialised at function scope, lowest_y/x
// first, bool/long flag) best 114 (784 B: current at function scope, lowest_y first, long hull count; the count in ESI,
// points EBX); the short hull count 235-254. The lowest scan as a forced-inline helper (returning the index from a passed
// start, starting from its count, or writing through a pointer) 216 / 216 / 216, through a pointer with current at
// function scope 114. Body unchanged.
// The widened append bound still holds an extra frame word. Use the minimum scan’s visited count as
// append bound, candidate bound, both, or both with one append counter: short 144/251/225/246,
// long 645/675/616/616. NOT kept: the short append-bound form ties. Other short forms raise
// the caller score. The long count unrolls the minimum scan and grows the body.
// M3 lane 1 r154 (H2M_FAST with 0x239d50 and 0x239b80, both MATCH each run; control 144): lane 1 r103's completion-flag
// body (match-only) rebuilt 118 (784 B, masked aligned 25); with lowest_y declared before lowest_x 116; that with memcpy for
// the compaction 218 (first +0x1d); on 116 the count read through a `short const &` bound at entry, at every read or only
// at the current/hull/candidate reads, 116 / 116, and through a `short const *` to the parameter 116 / 116 (all the same
// code: the view folds and the count keeps its register; only the volatile view of the earlier rounds moved it); the
// done flag replaced by three `return hull_count;` exits with the compaction unguarded 262 (731 B: the hull loop rotates).
// Retail leaves EBX free in the candidate loop yet still reads the count from its home there, so the count is memory
// resident by some property of its source (not register pressure). Body unchanged.
// M3 lane 15 r134 (h2m fast with 0x239d50 and 0x239b80, both MATCH; control 144, aligned 137): the bound written count
// first (an uncounted loop) on the pass loop, the candidate scan, the lowest scan, all three, and the compaction's outer
// loop 144 each (same code). The one-counter form (`while ((short)hull_count < count)`, bool flag, heading before the
// lowest scan, memcpy, main's gotos) re-measured 260 (757 B); with `while (count > (short)hull_count)` 210 at 784 B
// (aligned 128: frame 0x14 and the entry as retail, but `count` stays in EBX and the pass loop still rotates, the hull
// count in EAX); both with `current` and the hull test reading the count through a const volatile view of the parameter
// 216/216 (784 B, aligned 125). Body unchanged.
// M3 lane 13 r147 (h2m fast with 0x239d50 and 0x239b80, both MATCH unless noted; control 144, difflib-aligned 28 groups):
// the compaction's search as `for (j = 0; j < i && indices[j] != indices[i]; j++) {}` with the copy under `if (j < i)`
// 252 (frame 0x14, but the count then arrives in EAX with `ret 8` and 0x239d50 drops to 80); `if (j != i) break;` for
// `if (j < i)` 144 (same code); `if (classifier != 2) return 0;` with the hull count declared after it, on main's body,
// 261 (764 B, 0x239d50 80); the classifier result in a named short 144 (same code); the lowest scan bounded by a
// `short const` copy of the count 144 (same code: the copy folds, no EDX bound). Body unchanged.
// M3 lane 16 r178 (H2M_FAST with 0x239d50 and 0x239b80, both MATCH; control 144). Retail's pass loop is not rotated: the
// entry jumps over the header's alignment to a top test block (`mov ebx, [hull]; cmp bx, word [count]; jge`) and the
// three continuing paths of the closure tests jump back to it, so the closure's last compare falls through to the return.
// On main with one counter (`indices[(short)hull_count] = current; hull_count++;`, main's gotos): the loop as `for (;;)`
// with a top `if ((short)hull_count >= count) break;` 236 (759 B, frame 0x14 as retail; it is rotated all the same, the
// same code as) `while ((short)hull_count < count)` 236; that with `current` initialised at function scope ahead of the
// classifier call 236 (766 B); with a bool departure flag 236; with the candidate bound written `count > j` 258 (762 B).
// M3 lane 13 r149 (H2M_FAST with 0x239d50 and 0x239b80, both MATCH each run; control 144): a retail-shaped body (one long
// hull counter with short casts, a top-tested `while ((short)hull_count < count)`, the index store then `hull_count++`, a
// bool departure flag set under `if (!left_start)`, the three closure exits as `return (short)hull_count;`, the compaction
// after the loop) 248 (747 B: frame 0x14, but points in EBP, indices spilled, the hull loop still inverted); with a short
// hull count and `indices[hull_count++] = current;` 246 (749 B); with the departure flag declared ahead of the classifier
// call 249; with a long departure flag 241 (752 B); with the closure as `if (!left_start || differ) continue; return
// hull_count;` 360 (667 B). Body unchanged.
// M3 lane 4 r256 (H2M_FAST with 0x239d50 and 0x239b80, both MATCH unless noted; control 144, aligned 84; body unchanged).
// 1 to 4 unused initialised longs at the top of main's body (diagnostic) 144 each, 1 to 7 on the completion-flag body
// with `current` initialised at function scope 114 each, 1 to 3 on the flag body with `current` set after the call 216
// each (all the same code: this function does not follow the local count). The count declared `long` with `(short)count`
// at its five uses, on main 144 and on the flag body 216 (same code in both, and 0x239d50 drops to 11: the parameter is a
// short). On the flag body (216 at 791 B, aligned 50): memcpy for the compaction 235 (755 B: it expands in line, so
// retail's CRT call is the overlapping copy as written), the candidate bound through a `short point_count = count` copy
// declared in the pass loop 216 (same code: the copy folds), `current` initialised at function scope 114 (re-measure),
// that with memcpy 218. Reading of the 114 form against retail: the two are mirror images at entry. Retail loads points
// into its register (ESI) and copies it to the classifier's argument register, loads the count straight into the
// argument register and never gives it one of its own; ours loads the count into its own register and copies that to
// the argument, and loads points straight into the argument register. So the count outranks points here and ranks below
// both points and the hull count in retail; no spelling of the count's reads changes that rank.
// M3 lane 2 r145 (h2m fast with 0x239d50 and 0x239b80, both MATCH unless noted; control 144, aligned 84; body unchanged).
// Retail read again: one memory-resident hull counter ([esp+0x10], loaded into EBX at the loop head, `cmp bx, word
// [count]; jge` to the compaction), the index store then the increment at the head, the count never in a register
// after the lowest scan, the three closure tests returning EBX straight from the loop (the compaction runs only when
// the loop test fails), the departure flag a byte in the indices argument's home, previous_angle zeroed ahead of the
// lowest scan. The one-counter body (`while ((short)hull_count < count)`, `indices[(short)hull_count] = current;
// hull_count++;`, bool flag set under `if (!left_start)`, three `return (short)hull_count;` exits) re-measured 248 at 747
// B (the count stays in memory as in retail; points EBP, indices spilled, hull count ESI, where retail has ESI, EBP and
// EBX, and the loop rotated); the three exits as `goto finished;` to the one return 236 (759 B, rotated); the index
// store as `indices[(short)hull_count++] = current;` in a `for (; ...; )` head 248 (same code); previous_angle zeroed
// ahead of the lowest scan 270; the body ending in `return` with `if (!left_start) continue; if (differ) continue;` 357
// (669 B, 0x239d50 8). A forced-ranking search on the 236 form (40 single decisions) finds nothing below 236: the
// register exchange and the rotated loop are not one allocator decision away.
// M3 lane 8 r234 (H2M_FAST with 0x239d50 and 0x239b80, both MATCH unless noted; control 144, aligned 137, masked 56; body
// unchanged). Frame view: here the hull count (12 references) joins the dead indices argument home and the dword departure flag
// makes the sixth cell; in retail a one-byte flag is packed first into that argument home, so the hull count opens the frame
// (+0x10), and that needs the count's own home still live, which is the count staying in memory through the pass loop. Thirty
// forced single allocator decisions on main's body (colour picks, priorities, range cuts): none below 144. Forms: the departure
// update as `if (!left_start) left_start = points2d_differ(...)` 162; `current` as a long 281 (746 B, 0x239d50 34); the lowest
// scan's index as a long 645 (1095 B: the scan unrolls); `hull_count = pass + 1` ahead of the index store 207; the departure
// flag declared after the lowest scan 240.
// The result and departure homes still differ. Post-pass short/long hull counter with one terminal continuation
// 254/237, completion test 245/254, three terminal returns 256/239, one merged terminal return 256/239.
// NOT kept: the short counter reaches the frame size with different homes and every form raises the score.
// Minimum point with coordinate/whole-point updates 144/244, with heading initialized first 215/233,
// with the start index seeded before the classifier 264/224, and with both changes 242/216.
// NOT kept: the aggregate copy moves the frame away from retail. The early start index variants
// that reach frame 0x14 shorten the body to 762 bytes. Every early start variant changes the caller.
// Duplicate span as short, published before/after the copy with the nested breaks
// 144/146, and with the single exit 231/231. Long span with breaks 144/161,
// and with the single exit 230/230. NOT kept: the breaks keep frame 0x18.
// The single exit recovers 0x14 but shortens the body and loses the matched caller.
// M3 lane 14 r155 (H2M_FAST with 0x239d50 and 0x239b80, both MATCH each run; control 144; body unchanged). The closure
// through the file's existing two-axis equality helper (moved above this function) 152, with its arguments the other way
// 150; on lane 1 r103's completion-flag body (match-only; rebuilt here 119 at 791 B) 148 / 118 (that helper compares in
// double, `fld qword` for retail's single epsilon). On the flag body: the lowest scan's result in its own local copied into
// `current` before the hull loop 242 (784 B); `current` assigned after the classifier call 217 (791 B, exact to +0x28,
// points ESI and current EDI as retail); on that a named pointer per point in the lowest scan 217 (same code) and a named
// pointer to the current point for the candidate scan 238. Allocator reading of the 217 form: count, points and the hull
// count all start at priority <= 0 and are split; count's piece from the entry to the end of the hull loop (priority 21)
// takes EBX one pass before the hull count's hull-loop piece (76) is formed, so the hull count is left ECX. A forced-ranking
// search over priorities and colour picks finds nothing below 217; only splitting the hull count's range at the candidate
// scan (150-155 in that search) gives retail's EBX hull count with the count read from its home, so the split point is
// the cause.
// Duplicate search before compaction, with paired indices, outer cursor, stopped cursors, or saved span
// 222/221/215/251 for short ordinals and 266/279/276/278 for long. NOT kept: all increase
// the score and change the matched caller. The widened pass bound and departure home still differ.
// The separate pass-bound spill and the reported departure home still differ.
// Separate departure and closure arms with dword/bool state 233/230,
// index first and shared coordinate test 278/284, single coordinate result 278/275,
// and index first with distinct state continuations 293/279.
// NOT kept: the separate arms recover 0x14 and 784 bytes but raise the score.
// The other forms shorten the body and five change the matched caller.
// M3 lane 16 r190 (fast screen with 0x239d50 and 0x239b80, both MATCH; control 144, aligned 137, masked 58; body
// unchanged). Retail's pass-loop head read once more: after the index store it sets `next` to NONE in EDX, tests the
// candidate count against the count's home, stores the hull count, then the best angle (its cell) and the best delta
// (XMM1). Forms: the best distance declared last of the four bests 144 (same code); `next` and the three bests ahead of
// the index store and the hull count 146 (aligned 141); the bests in distance, delta, angle order with `next` after
// the hull count 146; the heading zeroed right after the departure flag, ahead of the lowest scan (retail's store
// order), 213 (aligned 135, masked 56); the candidate differences formed candidate minus current and passed to atan2
// 266 (760 B: the distance and the angle then share them, retail forms them twice).
// The extra frame word, persistent count and hull-count home still differ.
// Cursor-derived ordinals for the minimum/candidate/both scans 270/262/256;
// pointer-pair duplicate compaction alone and with minimum/candidate/both
// scans 286/269/267/265. Candidate identity compared as a pointer 254.
// Every cursor form raises the score and six change the matched hull caller.
// M3 lane 16 r191 (h2m fast with 0x239d50 and 0x239b80, both MATCH unless noted; control 144, aligned 137, masked 56).
// Ranking read: every piece of the hull count has a weighted cost at or below zero (stored each pass, read at the end),
// so the count's piece over the lowest scan keeps EBX. Forms: `current` declared at function scope (from the parameter)
// 264 (762 B, 0x239d50 80); the lowest point as a point2f (copied whole on a new low) 244 (796 B); a pointer to the
// scanned point in the lowest scan 144 (same code); the point2f with `current` at function scope 224 (784 B, aligned
// 171, 0x239d50 80); the candidate offset through this file's point-difference helper into a vector2f 144 (same code).
// M3 lane 4 r264 (h2m fast with 0x239d50 and 0x239b80, both MATCH each run; control 144; body unchanged): the pass
// loop under a redundant `if (0 < count)` guard 247 (frame 0x14 as retail, but points in EBP and the hull count in
// ESI); the classifier result named and tested through a const reference 144 (same code); the departure flag
// declared after the lowest scan, just ahead of the pass loop, 240; the hull count set through a reference local 144
// (same code); the three exits as `break` with the compaction under `if (pass == count)` 230.
// M3 lane 8 r244 (fast screen with 0x239d50, which MATCHES in every form below unless noted), at 144. Frame reading:
// objects are packed smallest first, then by falling reference count, trying the argument homes before new slots;
// retail's byte departure flag is packed first and takes the indices home because count's home stays live (count
// is re-read from it), so the hull count (12 references) gets a slot of its own; ours packs the dword hull count into
// the indices home and gives the flag a sixth slot (frame 0x18). Forms: the flag as bool 264 (762 B; 0x239d50 80),
// with memcpy for the compaction 256 (767 B); the pass loop as the hull count itself (`while ((short)hull_count <
// count)`, `indices[(short)hull_count] = current; hull_count++;`, no pass counter) with the bool flag and memcpy 204 at
// retail's 784 B and frame 0x14, every instruction through the classifier call as retail (lead: left are count kept
// in EBX, where retail re-reads it from its home for `current` and gives EBX to the hull count at the loop head, and
// the heading's zero store, which retail makes before the lowest scan); that with the heading declared before the
// flag 260 (757 B), after `current` 262 (757 B); the one-counter loop with the bool flag and memmove 236 (759 B), with
// the dword flag 236 (759 B).
// M3 lane 11 r176 (fast screen with 0x239d50 and 0x239b80; control 144): the candidate index as a long 251 (0x239d50 34);
// the lowest scan's index as a long 645 (1095 B, the scan unrolled); the chosen candidate as a long 246; the chosen
// candidate declared once ahead of the pass loop and reset per pass 144 (same code); the compaction's indices as
// longs 259 (768 B, 0x239d50 80). Body unchanged.
// M3 lane GB r35 (83 valid fast trials + 2 diagnostics across b1-b5 with 0x239d50, 0x239b80, 0x239cb0, all MATCH unless
// noted; control 144 at 784/784 B, +0x2, fr 0x18; body unchanged): retail's unrotated hull loop (top test reached via jmp,
// compaction cold, three back edges from closure) is produced cleanly without any done flag by `do { if ((short)hull_count
// >= count) { /* compaction */ goto finished; } ... current = next; previous_angle = best_angle; if (current == NONE) goto
// finished; if (!left_start) left_start = points2d_differ(&points[indices[0]], &points[current]); if (current ==
// indices[0]) goto finished; } while (...);` with `bool left_start = false;`, `real previous_angle = 0.f;` before the
// lowest scan, `lowest_y` before `lowest_x`, `short current = count;` first in the `== 2` block, and `memmove` compaction:
// matches retail to +0x28, frame 0x14, byte flag at +0x30, hull_count in EBX at +0x10, points ESI, indices EBP, current
// EDI, count out of EBX, and the entire candidate scan and departure block: 154 (784 B, al 93, mk 38) with `!(left_start
// && !points2d_differ(...))` or 156 with `!left_start || points2d_differ(...)`; with positive closure (`!(left_start &&
// fabs < eps && fabs < eps)` or `points2d_equal` helper, removing closure fxch) 175 (758 B, al 83, mk 28; 178 with current
// last; 176 with angle/flag/current orders; 162 with `>= eps || >= eps`; 175 with `count > i`, copied low count, dim local,
// const count, dword hull_count, `__stdcall`, forceinline predicates, pointer lowest scan, or forceinline candidate/compact
// helpers; 178 with forceinline lowest helper, `count <= (short)hull_count`, `count > j`, `if (< count) ... else compact`,
// or postinc; 179 with `||` departure; 157 without `(short)` cast on top test: fr 0x18, drops back-edge `mov edx` and snaps
// epilogue 1 + compaction to retail; 222 without `(short)` on `indices[]`; 232 with `(short)(i - j)`, caller lost; 233/238
// with short hull_count or `__stdcall` short hull_count, caller lost; 234 memcpy; 238 long flag or late heading; 216
// replacing points2d_differ with `!points2d_equal`). Exit variations on the do-while form: `break;` 209 (784 B, mk 40) /
// 216 (and_not, mk 35, epilogue 1 before compaction, count back in EBX); direct returns 172/182; `break` + compaction
// return 169/182 (154 with differ; 157 with inner compaction return); `goto` inside `if (==2)` 169; `goto compact` 169/241;
// compaction after do-while 183/212; `if (count > 0)` low guard 258; flag outer 264. Hoisting `short current = count;`
// before `if (==2)` scores 123 (792 B, `break`, existing `points2d_differ`) or 117 (791 B, `goto`/`break`, positive
// closure; 119 `lowest_x` first; 130 `break`+compaction return; 172 `goto` in `if`), NOT kept (declaration hoisted outside
// `if (==2)` for the score, breaks +0x4, swaps all four registers to al 183, +7..8 B over retail). Diagnostic (volatile
// count reads, removed): on the 175 form, volatile top test alone 211; volatile `current = count` and top test 115 (784 B,
// +0x28, fr 0x14, al 87, mk 32), confirming that extending lowest-scan `edx` into `current` and the top compare is what
// forces the back-edge `mov edx` reload and keeps epilogue 1 from falling through before compaction.
// M3 lane 12 r200 (H2M_FAST with 0x239d50, 0x239b80 and 0x239cb0, all MATCH; control 144, difflib-aligned 137). Lane GB
// r35's do-while body (`goto finished` exits, the top test inside the loop, differ closure) re-measured 154 but only 45
// aligned differences: `current = count` copies the lowest scan's EDX bound where retail reloads count's home (which
// also moves the loop padding), the top test reads count from EDX, the closure's last test jumps to the exit where
// retail falls into a duplicated epilogue, and the compaction's scratch registers rotate. A forced-ranking search on it
// (30 decisions) found nothing below 154. On that body: `current` read once through count's address 154 (same code);
// diagnostic own-parameter volatile reads for `current` and the top test 123 (the test becomes movsx + cmp; reverted);
// `if (classifier != 2) return hull_count;` ahead of the block 230; the departure as `left_start = left_start ||
// points2d_differ(...)` 155. Body unchanged.
// M3 lane 11 r181 (fast screen with 0x239d50, 0x239b80 and 0x239cb0; control 144; body unchanged): the departure flag as a
// `byte` 264 (762 B, 0x239d50 80, as the bool); with memcpy for the compaction 256 (767 B, 0x239d50 matches); that with one
// hull counter (`while ((short)hull_count < count)`, the index store then `hull_count++`) 204 (784 B, frame 0x14); on it
// `short hull_count` 245 (751 B), the departure as `if (!left_start) left_start = points2d_differ(...)` 203. Ranking read
// on the 204 form: the count's last piece takes EBX (rank 32) and every hull-count piece has a weighted cost at or below
// zero, so the hull count never gets the register retail caches it in at the loop head.
// M3 lane 16 r204 (fast with 0x239d50, 0x239b80 and 0x239cb0, all MATCH unless given; control 144, aligned 137; body
// unchanged). Reading of retail's two sources for the count: the entry load into EBX feeds the classifier call and, by
// a register copy into EDX, the lowest scan's bound, while `current` and every test of the pass loop read the count's
// argument home. Forms: the scan's bound in a block-scope copy of the count declared after `current` 144, declared
// ahead of it with `current` set from the copy 144, `current` and the scan index declared apart from the loop header
// 144 (same code each: the copies fold); the classifier test as an early `return 0` ahead of the block 261 (763 B,
// aligned 98); the count saved into a local at the top with the parameter then reused as the current point (the form
// that keeps a saved copy apart in 0x19e1c0) 268 (762 B: the count then arrives in ECX, and 0x239d50 34).
// M3 lane 11 r186 (fast screen with 0x239d50, 0x239b80 and 0x239cb0, all MATCH unless given; control 144): `short current =
// count;` declared at the top with `hull_count` (a parameter copy, ahead of the classifier call) 264 (762 B: the count then
// arrives in a register, 0x239d50 80); the departure flag as a bool set by `if (!left_start) left_start = differ` 264 (762
// B, 0x239d50 80; frame 0x14 with the flag in the indices home as retail, the count kept in EBX throughout). The one-counter
// loop (`while ((short)hull_count < count)`, the index store then `hull_count++`, bool flag, the flag's if-form, memcpy)
// with `current` set from the count at the top 216 at 784 B: the prologue is retail's through the classifier call, but
// `current` takes a home of its own (+0x14) where retail reloads the count's argument home after the call, the loop is
// tested at the bottom where retail tests it at the head, and memcpy expands inline (retail calls the library); that
// with memmove 278 (746 B: the count moves to a register again); with `indices[hull_count++] = current;` 213. Body
// unchanged.
// AC671: keeping the closure origin after departure as a pointer 284 or index 247; the index gives the 0x14 frame
// and 784 bytes, but the register assignments differ at +0xe. A pointer to the winning candidate 239; the current
// index selecting the winner with a fixed incoming point 191; updating the outgoing heading when a candidate wins
// 228; tracking the minimum by point address 213; maintaining both angular tie bounds 253; holding the initial
// point for both geometric closure checks 258. Body unchanged.
// The published vertex as anchor 144; selecting the next index in current from that anchor 266.
// Departure at emission 245, initial coincident prefix length 250, first outside vertex 279.
// Closure length computed on exit 216, inclusive emitted length 282, extending a seeded open
// prefix 228. The coincident prefix reaches 0x14 and 784 bytes but changes the matched caller.
// M3 lane 1 r189 (fast screen with 0x239d50, 0x239b80 and 0x239cb0, all MATCH unless given; control 144). The allocator
// splits the count: one piece keeps EBX over the pass loop and the rest goes uncoloured, where retail keeps it in a
// register only through the lowest-point scan. Forms: the lowest-point scan index `long` 645 (1095 B); the candidate
// scan index `long` 251 (0x239d50 34); both 651 (1095 B); the current point named once for its four uses 144, the
// candidate point named once for its four uses 144 (same code each). Body unchanged.
// M3 lane GA r50 (67 fast trials across 6 batches with 0x239d50, 0x239b80, 0x239cb0, all MATCH unless noted; control 144,
// al 99, mk 65): kept `do { if (hull_count < count) { ... if (current == NONE) break; if (!left_start) left_start =
// points2d_differ(&points[indices[0]], &points[current]); if (current == indices[0]) break; } else { <memmove compaction
// with `if (j < i) return (short)hull_count;`>; return (short)hull_count; } } while (!(left_start && fabs(dx) < eps &&
// fabs(dy) < eps)); return (short)hull_count;` with `bool left_start = false;`, `real previous_angle = 0.f;` before lowest
// scan, `lowest_y` before `lowest_x`, and `short current = count;` first in `== 2`: 104 (784/784 B, fr 0x14, +0x40, al 24,
// mk 19; matches retail's unrotated loop, byte flag at +0x30, hull_count in EBX/+0x10, points ESI, indices EBP, current EDI,
// positive closure without fxch, and Epilogue #1 directly after the loop ahead of compaction). Also tried on this shape:
// `!points2d_differ(...)` closure 120 (al 29, mk 24); return on NONE/indices[0] 104 (same code); `indices[i] == indices[j]`
// 104; `current` after lowest_x 107; `current` before `if (==2)` 120 (793 B, +0x4); `i < hull_count` 126; `sizeof(short) *
// (i - j)` 133; `break` at end of else 154; `memcpy` 222; dropping return after do-while 175 (108 with current before if;
// 169 with `sizeof(short) * (i - j)`; 174 `i < hull_count`; 253 `(short)(i - j)` losing 0x239d50; 290 long current losing
// 0x239d50); `if (>= count)` compaction at top of do-while with goto/early returns 154..179 (206..213 two-counter do-while);
// `while ((short)hull_count < count)` or `while (true)`/`do...while (true)` with compaction after loop 232..268 (rotated).
// Machine 3 review of GA r50 (fast with 0x239d50, 0x239b80, 0x239cb0, all MATCH): the 104 form's extra parts count only
// with a match and were taken out. Without the declaration order (left_start, previous_angle, lowest_y before lowest_x,
// current first) the score is 111; without the positive closure as well 127; with `left_start = left_start ||
// points2d_differ(...)` for the `if (!left_start)` form 128 (kept); the (short) casts on hull_count change nothing.
// M3 lane 16 r214 (fast with 0x239d50, 0x239b80 and 0x239cb0, all MATCH; control 128; body unchanged). The register
// webs differ only in the compaction (retail's scratch order edx/eax/ecx against ours eax/ecx/edx); the rest is order:
// the heading's zero store ahead of the lowest scan, `current` read from count's home, the pass test reading count
// from memory where ours keeps the scan's EDX copy, and the closure's fxch. Forms: one final return for the pass
// loop's exits and the classifier test (retail returns the hull count from its home on that path) 185 (756 B);
// memcpy for the compaction (retail's call is the library memcpy) 256 (763 B); the pass test without the (short)
// cast 136 (first difference +0x2); the heading declared first in the `== 2` block 123 (match-only: a declaration
// moved; first difference +0x40); that with `current` declared first as well 123 (same code).
// M3 lane 3 r337 (fast with 0x239d50, 0x239b80 and 0x239cb0, all MATCH; control 128, 32 after aligning the listings;
// body unchanged). Re-measured as a base: the heading declared ahead of the lowest scan 123 (aligned 27), with
// `current` first as well 123. What those 27 are: `current` and the pass test read the scan's register copy of the
// count where retail reads its home, the loop's entry jump, the closure's fxch, the compaction's scratch rotation and
// the classifier path's constant zero (retail reads the hull count's home there). On that base: volatile own-parameter
// reads of the count for `current` and the pass test (diagnostic, reverted) 213 (aligned 91); the closure as
// `!left_start || points2d_differ(...)` 123 (same code; 128 on main, same code).
// M3 lane GA r56 (22 fast trials + 3 diagnostics across 2 batches with 0x239d50, 0x239b80 and 0x239cb0, all MATCH
// unless noted; control 128 at 784/784 B, +0x2c; body unchanged). On HEAD 128: `short span = i - j; hull_count = span;
// memmove(..., sizeof(short) * span);` 122 (784 B, -6 under bar; on GA r50's 104 base drops 104 -> 99 at 784 B and
// matches the compaction scan registers edx/ax/ecx verbatim, leaving only `movsx ebx, ax; lea edx, [ebx+ebx]` vs
// retail's `sub ebx, esi; movsx edx, bx; shl edx, 1`); `short hull_count = 0` 255 (on 104 base 203; 0x239d50 80 in both,
// though compaction emits retail's exact `sub`/`movsx`/`shl` without widening `hull_count`); `hull_count = (short)(i - j)`
// 253 (on 104 206, 0x239d50 80); `switch (function_239b80(...))` 239 (single-exit 236 on 104: recovers `mov ax, word
// [esp+0x10]` at the fail epilogue instead of `xor ax, ax`); single-exit `break` compaction 238 (on 104 210, +span 209,
// `goto done` 175 at 758 B, inner `goto` + outer `break` 226: single exit removes zero-folding at fail epilogue but lets
// `count` keep EBX); inline `distance2d` 128 (same code). On 104 base: `memmove` before `hull_count = i - j` 226; inner
// `break` only 133; `short span` with `(short)hull_count` arg 206 (0x239d50 80); forceinline lowest helper 105;
// forceinline `points2d_equal` at both sites 262; forceinline compaction taking `&hull_count` 133; `while (current !=
// NONE && current != indices[0] && ...)` 104 (same code). Diagnostics (volatile count, reverted): short/long hull +
// single exit 219/211, long hull + span 214.
// M3 lane 2 r182 (whole-file screens with 0x239b80/0x239d50; control 128; body unchanged). Ranking read: the count's
// last piece spans the classifier block, the lowest scan and the pass-loop head (18) and takes EDX, so `current` copies
// it and the head compares DX after one reload, where retail's EDX copy covers the scan only; a forced-ranking search
// finds no single decision under 123. Forms: `indices[(short)hull_count++] = current;` 128 (same code); the compaction
// source as `indices + j` 128 (same code); the NONE exit tested on `next` ahead of the current/heading updates 211;
// `best_distance` declared after the index store 128 (same code); the departure as `if (!left_start) left_start =
// points2d_differ(&points[current], &points[indices[0]]);` 132.
// M3 lane 4 r295 (fast with 0x239d50, 0x239b80, 0x239cb0 and 0x23a6f0's file, all MATCH; control 128). Retail's
// closure compares on both axes as `fld eps; fcompi; jbe` with no fxch, the current point as the minuend and a float
// epsilon, where `!points2d_differ(...)` gives the departure's fxch form. The equality helper above (moved up from
// 0x23a6f0's block; that function's listing is the same with it here and with its `(double)` casts dropped): the
// closure through it as (first, current) 122, (current, first) 126 (both load the epsilon as a double, `fld qword`);
// the helper in float 120 / 124; the helper at the departure as well 189. The compaction's length named (`short span`
// for the hull count and the copy size) 122 alone, 115 with (first, current) (picked by score: retail subtracts the
// first point from the current one) and 119 with (current, first): kept, 119. On 119: the hull count `short` 281 (748 B;
// the count then arrives in EAX and 0x239d50 drops to 80, though retail reads the spilled hull count back as a word on
// the classifier path); the closure's arguments as pointer sums 119 and as `!left_start || !equal` 119 (same code each);
// the hull count stored after the copy 140; `current` read through the count's address (diagnostic) 119 (same code).
// Ranking read on 119: the count (priority 18, B1..B14) still takes EDX across the pass-loop head; a forced-ranking
// search over 215 count and hull-count decisions finds nothing under 119, the search's best over all kinds is 115 (the
// closure's first index in ECX) and 117 (the compaction length in EBX).
// M3 lane 7 r262 (h2m fast with 0x239d50, 0x239b80, 0x239cb0 and 0x23a6f0, all MATCH, 0x23a6f0 129 throughout; control
// 119, aligned 33). The heading's zero declared ahead of the lowest scan: right after `current` 117, first in the `== 2`
// block 114 (aligned 28), ahead of `lowest_x` 114 (match-only: a declaration moved). The compaction as `hull_count = i -
// j;` with the copy size `sizeof(short) * (short)hull_count` 124 (retail's `shl`, but subtracting sign-extended indices),
// with `(short)(i - j)` 146. On the 114 base: that compaction 119; `if (indices[0] == current)` 114 (same code); the
// closure's arguments as (first, current) 110 (aligned 24: retail's colouring, first index in ECX and current in EDX, but
// first minus current). The equality helper's parameters as (from, to) computing `to - from` like points2d_differ, every
// call swapped to match (0x23a6f0's listing the same): 107 on 119 (aligned 21) and 102 on the 114 base (aligned 16; left:
// the count's home reads for `current` and the pass test, the loop entry's jump and padding, the compaction's scratch
// rotation and the classifier path's zero). Not kept: a parameter order picked by score. On that 102 base the hull count
// `short` (compaction without the casts) 203 (792 B; 0x239d50 80). Body unchanged.
// M3 lane 14 r193 (fast screen with 0x239d50, 0x239b80 and 0x239cb0, all MATCH unless given; control 119). Retail's
// compaction (`mov ebx, edi; sub ebx, esi; movsx edx, bx; shl edx, 1`, the unextended difference stored to the hull
// count's home and returned) reads as a short hull count; a short hull count's whole candidate ranks -24 here (live
// across the candidate scan unreferenced) under the count's -6, so the count takes the free EBX and becomes a register
// argument. Forms: the lowest-point scan as a forceinline helper writing the index through `&current` 119 (same code;
// as a plain `static inline` it stays out of line, 314 at 715 B); that helper taking the count by const reference 119
// (same code); the count copied into a `short const` local at the top 119 (same code); the candidate offset through the
// file's polygon difference helper (moved above) 119 (same code); a short hull count with one exit (every exit a `break`
// to one `return hull_count;`, no casts) 202 (784 B; 0x239d50 80). A forced-ranking search over the count's and the hull
// count's ranks on the short forms: the search's best 217. Body unchanged.
// M3 lane 1 r203 (fast with 0x239d50, 0x239b80 and 0x239cb0, all MATCH; control 119; body unchanged): the first-index
// exit folded into the do-while condition ahead of the closure 119 (same code); the closure as an in-loop exit after the
// first-index exit, the loop `do ... while (true)`, 224 (784 B, first +0xc); the two exits as one `if (current ==
// indices[0] || left_start && <closure>)` 224; the first hull index read once per pass into a named short for both exits
// 224; the first hull point named once for the departure and the closure 261 (763 B). Ranking read: on main the count is
// split before colouring and its piece over the classifier block, the lowest scan and the pass-loop head (18) takes EDX
// after the long hull count's loop piece (34) has taken EBX; with a short hull count the hull count is split only after
// the indices take EBP, its pieces go uncoloured (weighted cost at or below zero) and the whole count (-6) takes the
// last free register, EBX, so it becomes a register argument. Only six webs sit elsewhere than retail's: an EAX/ECX
// scratch swap from the first-index exit through the closure, and the compaction's span and size pair.
// M3 lane 1 r205 (fast with 0x239d50, 0x239b80 and 0x239cb0, the last two MATCH each run; control 119; body unchanged).
// Retail read again: one return (the fail path reads the hull count's home as a word), a short hull count (the
// compaction stores the unextended `i - j` and sign-extends it for the copy size), the count never coloured at entry.
// Forms: a short hull count with one `return hull_count;` and every exit a `break` 202 (784 B; 0x239d50 80); that with
// the heading zeroed ahead of the lowest scan in three declaration orders 216 each (0x239d50 80); `next` declared at
// the top of the pass body 240 (793 B); all four pass locals there 252 (809 B). Diagnostics (not source, reverted): the
// short one-return body with the count's address escaping through a zero-length copy 115 at 793 B with 0x239d50
// MATCH (the count stays a stack argument, but its loop piece takes EBX and the hull count EAX); main's body with that
// escape 234 (802 B); both addresses escaping 218; the classifier argument and the scan bound from a separate volatile
// read of the count 258 (796 B) on main and 243 on the short body. Ranking read: the count is cut by a walk from its
// first use that keeps the registers free so far; on main it starts at `current = count` with five free, loses EDI and
// ECX to `current` and the scan index, EAX to the scan pointer, EBX to the hull count at the pass-loop head and EDX to
// `next`, so its EDX piece runs from `current = count` through the head test. Retail's piece starts at the scan's
// pre-test and stops before the head, so neither EDX nor EBX was free at `current = count` when retail cut the count.
// M3 lane 8 r274 (fast with 0x239d50, 0x239b80, 0x239cb0 and 0x23a6f0; control 119, aligned 25; body unchanged). The
// retail-shaped body (short hull count, one `return hull_count;`, every exit a break, the heading and the flag ahead of
// the lowest scan, `hull_count = i - j` feeding the copy size) 216 (0x239d50 80: the count arrives in EAX); with the
// length named `short span` on it 216 (same code: the copy folds); the compaction's two exits as direct returns 266
// (739 B), only the inner one 253 (752 B), only the outer one 266 (739 B); `short current = count;` at function scope
// after or ahead of the hull count on the one-return body 234 / 233 (765 B), on the two direct-return bodies 267 / 254;
// 0x239d50 80 in every one. Ranking read on the one-return body: `current` (8) colours ahead of the indices (1: the
// compaction block references four values there against five on main, where `span` is the fifth) and takes ESI, the
// hull count's entry-to-return piece takes what is left and the whole count (-6) the free EBX. A forced-ranking search
// on it: the indices ranked above `current` (or `current` at 0) leaves 69 differing instructions, the count back on the
// stack but cached in EBX through the pass loop; the search's best single decision (one of the closure's two point
// addresses coloured ESI, so that `current` takes EDI) leaves 37: the prologue, both scans, the departure and the
// compaction are then retail's, and what is left is `current` read from the scan's EDX copy, the closure's scratch
// pair and which copy of the return reads the hull count's home (retail: only the classifier path). So the short
// one-return shape is the nearest source, and the open quantity is what keeps `current` out of ESI when it colours.
// The classifier exit and provisional seed load still differ. Choosing the y limit by x band
// 251, selecting x within the y band 250. Refreshing the x, y or both bounds only on a new seed
// 119/236/233. Choosing the angular threshold by tie preference 195, rejecting by candidate
// role 256. Outer-y rejection before the x bands 250, heading zero before the y-limit scan 250.
// M3 lane GB r61 (25 fast trials across 2 batches with 0x239d50, 0x239b80, 0x239cb0 MATCH unless noted, 0x23a6f0 129;
// control 119 at 784/784 B, +0x28, fr 0x14, al 33, mk 15; body unchanged): `sqrtf`, `atan2f`, both, `i++` lowest scan,
// `delta = g_55e470 + delta`, `distance_squared` local, and `span << 1` copy size 119 each (same code); `hull_count = i -
// j` with `(short)hull_count << 1` 124; compaction `i < count` 180 (793 B); dropping line 1415 return 196 (755 B);
// dropping lines 1411 and 1415, or single-return `break`s with `long hull_count` + `short span`, 256 each (763 B); `word
// hull_count` 281 (0x239d50 80); `short hull_count = 0` with `long span = i - j` feeding `hull_count = (short)span` and
// `sizeof(short) * span` 137 (784/784 B, +0x28, first `short hull_count` form preserving 0x239d50 MATCH; with heading
// ahead of lowest scan 133, al 36, mk 17; dropping line 1415 199 at 752 B; single-return 259 at 760 B, all 0x239d50
// MATCH), whereas feeding `hull_count` or a `size_t`/`src` local into `memmove` folds `span` and reverts to 281/202/212
// with 0x239d50 80 (also `short hull_count` + single return + `sqrtf`/`atan2f` 202, 0x239d50 80).
// M3 lane GA r65 (30 untried fast trials across 2 batches with 0x239b80, 0x239cb0, 0x239d50 MATCH unless noted,
// 0x23a6f0 129; control 119 at 784/784 B, +0x28, fr 0x14; body unchanged): `point2f const *current_point = &points[current]`
// ahead of the candidate loop keeps `0x239d50` MATCH even on pure `short hull_count = 0` + single-return (`259` at 765 B,
// fr 0x10; + candidate ptr `259`; + early header `259`; + `if (!left_start)` departure `265` at 762 B, stops `edx` from
// extending to the pass head so the head reads `count` from memory; + `long span` `263`; + compaction return `275`; on
// HEAD `262`; on GB r61 `270`), while moving `current_point` inside the candidate loop ties `202` (0x239d50 80) on short
// single-return and `119` on HEAD. Also on short single-return: `short *src` `202` (0x239d50 80), compaction return `290`
// (0x239d50 80), `short span` with `memmove` before `hull_count = span` `264` (754 B, fr 0x14, 0x239d50 MATCH). On `short
// hull_count` + `long span` (all 0x239d50 MATCH): dropping line 1425 return `199` (752 B, same with early header),
// `break` at line 1421 `186` (765 B), two compaction `break`s keeping line 1425 `189` (764 B), early header + `(from, to)`
// equality `125` (784 B). On HEAD: pre-increments, `for`-delta, `count > (short)hull_count`, non-forceinline equality,
// forceinline differ, `(long)span << 1` all `119` (same code); `bool compacted` `161` (784 B); dropping line 1425 `196`
// (755 B); `atan2(-dy, -dx)` `236`; `lowest_index` `280` (0x239d50 80); `((long)(short)hull_count) << 1` `278` (0x239d50 80).
// M3 lane GC r3 (28 fast trials across 3 batches with 0x239b80, 0x239cb0, 0x239d50 MATCH unless noted, 0x23a6f0 129;
// control 119 at 784/784 B, +0x28, fr 0x14, al 25, mk 14; body unchanged): on pure `short hull_count = 0` without a
// `span` local, `memmove(..., sizeof(short) * (i - j))` keeps `0x239d50` MATCH across multi-return `129` (784 B, al 33,
// mk 19), single-return `257`/`229` (early `previous_angle`), `memmove`-first `266` (753 B), and dropping post-loop
// return `198` (753 B); `bool compacted` in `for (i)` on pure `short hull_count` single-return hits `167` (792 B,
// 0x239d50 MATCH, recovers retail's `mov ax, word [esp+0x10]` fail epilogue and `sub/movsx/shl` compaction);
// `short hull_count` + `long span` + `switch` `237` (0x239d50 MATCH); whereas `sizeof(short) * (short)span` breaks
// `0x239d50` (`278/201/202/209`, 0x239d50 80), as do `!clip_points_equal_23a6f0` departure (`211`), `j != i` (`202`),
// `long i, j` (`228`), `indices[i] == indices[j]` (`202`), `while (j < i)` (`216`), and `hull_count++` (`212`). On
// HEAD: `switch` `216`/`237`/`160` (with early `previous_angle`), `vector2d_from_points2d` `238`, `goto done` `196`,
// early `!= 2` return `243`, `(long)(short)hull_count * sizeof(short)` `124`, `!clip_points_equal_23a6f0` departure
// `189`, lowest-scan `point` ptr `119`, reordered pass locals `118` (-1, order-only, not kept), `long span` with
// `(short)span` copy size `278` (0x239d50 80).
// M3 lane GA r69 (23 compiled untried fast trials across 2 batches with 0x239b80, 0x239cb0, 0x239d50 MATCH unless
// noted, 0x23a6f0 129; control 119 at 784/784 B, +0x28, fr 0x14; body unchanged): on pure `short hull_count = 0` +
// `sizeof(short) * (i - j)` (0x239d50 MATCH throughout), early `previous_angle = 0.f` + `lowest_y` first `125` (784 B,
// mk 22, same with signed `2 * (i - j)`), + `current = count` first `122` (784 B, mk 25), `indices[hull_count++]` `129`;
// on pure `short hull_count` single-return with early `previous_angle`, `bool compacted` in `for (i)` `163` (792 B,
// 0x239d50 MATCH: recovers retail `mov ax, word [esp+0x10]` fail epilogue and `sub/movsx/shl` compaction), in both
// loops `230` (761 B, MATCH); `long hull_count` single-return + `bool compacted` `166` (784 B, MATCH); `short hull_count`
// + `long span` + `goto done` `199` (752 B, MATCH); `while` + `goto done` compaction-after forms `266-274` (743-758 B,
// MATCH); `short hull_count` single-return with `bool done`, top `if (hull_count >= count)`, `point2f lowest`, or
// lowest-scan ptr `216` each (784 B, 0x239d50 80), `goto done` `243` (762 B, 0x239d50 80). On HEAD: dropping `span` to
// `sizeof(short) * (i - j)` `153` (784 B) or `2 * (short)hull_count` `124` (784 B, +0x2c), compaction `break`s keeping
// post-loop return `174` (784 B), outer `short next` `119`, shared `short i` `119`.
// M3 lane 13 r196 (fast with 0x239d50, 0x239b80 and 0x239cb0 MATCH, 0x23a6f0 129; control 119 at 784 B, frame 0x14;
// body unchanged): the lowest scan reading y once into a local 233, x and y both 233; those two with the previous
// heading zeroed before the scan 232/238; the compaction source as `indices + j`, the distance test as
// `0.000244140625f < distance`, the first ranking test as `best_delta - k_real_epsilon > delta` and the lowest-scan
// tests with the point on the left are all the same code (119).
// M3 lane 13 r197 (H2M_FAST with 0x239d50, 0x239b80 and 0x239cb0 MATCH; control 119 at 784 B; body unchanged): the
// hull count as a short with the compaction `hull_count = i - j;` and `sizeof(short) * hull_count` 281 (748 B,
// 0x239d50 80); the candidate read through a const reference to points[j] 119 (same code); the lowest scan's point
// through a const reference 119 (same code); the short count with the candidate reference 281 (748 B, 0x239d50 80);
// the current point as a const reference ahead of the candidate scan 262 (763 B, frame 0x10).
// M3 lane 12 r233 (fast with 0x239b80, 0x239cb0 and 0x239d50 MATCH unless noted, 0x23a6f0 129; control 119 at
// 784 B; body unchanged): lane 7 r262's 102 (the heading zeroed first in the `== 2` block, the equality helper on
// (from, to)), held as a patch, rebuilds at 102, both parts match-only; on it the count's piece keeps EDX from
// `current = count` through the pass head, and a forced-ranking search (40 of 880 decisions) finds nothing under 100
// (the search's best keeps that span in EBX: 100). On that patch a short `current = count` copy at function scope
// ahead of the classifier call 125 (795 B, the count then stays in ESI from entry; the same on main 197, 792 B) and a
// short hull count with one return 236 (762 B, 0x239d50 80: the count arrives in EAX). On main the lowest-point state
// in a block of its own around the scan 119 and the classifier's result in a named local tested on the next line 119
// (same code each).
// M3 lane GB r74 (46 valid compiled fast trials across 4 batches with 0x239b80/0x239cb0/0x239d50/0x23a160/0x23a220
// MATCH unless noted and 0x23a6f0=129; control 119 at 784/784 B, +0x28; body unchanged): `if (!left_start) left_start
// = points2d_differ(&points[indices[0]], &points[current]);` matches retail's `jne 0x23a089` skip (118 alone; + early
// `previous_angle = 0.f` 113 at al=28, mk=11; + retail decl order `previous_angle, left_start, current, lowest_y,
// lowest_x` 112 at 784/784 B, al=26, mk=11; + inline closure or `(from, to)` equality helper 100 at 784/784 B, al=14,
// mk=11; on HEAD `if (!left_start)` + inline closure 106 at 784 B, NOT kept: helper body written out). Adding a
// hoisted `short target = indices[i];` ahead of `for (j)` on pure `short hull_count = 0` + `hull_count = i - j;
// memmove(..., sizeof(short) * hull_count);` keeps `0x239d50 MATCH` and matches all 34 compaction/memmove insns
// verbatim (`mov ebx, edi; sub ebx, esi; movsx edx, bx; shl edx, 1`), scoring 118 alone, 117 with `if (!left_start)`,
// 111 with retail decl order (NOT kept: hoisted `target` moves load above `test di, di; jle` plus decl order), and
// new record **99** (held as a patch; match-only; 784/784 B, +0x40, al=15, mk=15, 0x239d50 MATCH) with `(from, to)`
// equality or inline closure (`target` inside `for (j)` folds back to 203-281 with 0x239d50 80; `outer_tgt`/`else
// return` tie 99; `c1brk` 133; `no1482` 178-188; `1ret` 229; `bool done` 130; `early_ret != 2` 232). Other trials:
// `memcpy` + `if (!left_start)` 255/241; `short hull_count` + `sizeof(short)*(i-j)` + `if (!left_start)` 128/123/122
// (`1ret` 257/229, `goto` 190, `no1482` 189, `bool compacted` 162 at 789 B); `long hull_count` + `span` + `goto` 188;
// `if (hull_count >= count)` first 166; `switch` 159; separate `lowest` 211 (0x239d50 80); `long current` 245 (0x239d50
// 34); `long i` lowest scan 658; `byte_count`/`count_copy`/`(long)hull_count` 203 (0x239d50 80); `long span` on 99
// base 118.
// M3 lane GB r76 (142 valid compiled fast trials + 16 diagnostics across 10 batches with 0x239b80/0x239cb0/0x239d50/
// 0x23a160/0x23a220 MATCH unless noted and 0x23a6f0=129; control 119 at 784/784 B, +0x28; body unchanged): solved
// Epilogue 3 (`mov ax, word ptr [esp+0x10]` instead of `xor ax, ax`) and dropped `bool done`: a single `return
// hull_count;` at function end with `done_loop:;` right after `do-while` (inside `if (== 2)`), `if (j < i) goto
// done_loop;` and `break;` at the end of `else` keeps Epilogue 1 before compaction, Epilogue 2 after `for (i)`, cold
// `memmove` after Epilogue 2, and Epilogue 3 at `!= 2` (matching all 40 tail insns `0x23a0ff..0x23a15d`). On clean
// HEAD + `if (!left_start)` this single-exit form scores 114 at 785/784 B (-5 under bar, +1 B; 115 without `if
// (!left_start)`; 122 with `short hull_count` + `sizeof(short) * (i - j)`). Match-only leads (held as patches): on
// GB r74's `short hull_count` + hoisted `short target = indices[i]` + `(from, to)` equality (or inline closure), this
// single-exit form reaches **93** (`784/784 B`, +0x40, al=11, mk=11, 0x239d50 MATCH; `current` first in `if (== 2)`
// reaches **92**, al=11, mk=11; identical 93 with `if (hull_count >= count)` first, `bool done`, `while` lowest scan,
// `point2f lowest`, `while (!left_start || !eq)`, `if (!= 2) {} else`, `count > ...`, `next` outer/post-scan, shared
// `i`, `PRIVATE`, `__stdcall`, TU reorder, lowest-scan ptr, forceinline lowest helper, `short current;` at top; 94-95
// with other decl orders or forceinline candidate helper; 96 with `switch`; 98 at 785 B with `short const *pi =
// &indices[i]` moving load after `jle`; 170 with `short current = count` before `if (== 2)`; 210 with two `break`s and
// no `goto`; 226 with `done_loop:` outside `if (== 2)` or `if (j < i) return` 229). Without hoisted `target` on single-
// exit (`CL=1, E3=1, 0x239d50 MATCH`): `long hull_count` + `short span` reaches **96** (`785/784 B`, al=11, mk=8, held
// as a patch; same with `unsigned long` or `(long)span << 1`; 99 at 784 B with `long hull_count` + `(short)hull_count`
// or `short hull_count` + `int span` + `(short)span`; 104 with `sizeof(short) * (i - j)`; 116 with `long/int span`; 117
// with `sizeof(short) * (short)(i - j)` or `<< 1`), whereas pure `short hull_count` + `sizeof(short) * hull_count`
// (`target` inside `for (j)`, `if (i > 0)`, `short/unsigned short span`, `src`/`bytes`/`(long)hull_count`, `limit = i`,
// `while (j < i)`, `__stdcall`, postinc/preinc, forceinline compaction/candidate helpers) drops `0x239d50` to 80
// (203-236; `for (j = 0; j < i && indices[j] != indices[i]; j++)` 253; `short const *pc`/`&rc = count` 253 fr=0x10;
// `first = indices[0]` 314). Diagnostics (reverted): on the 93 base, making ONLY `current = count` a volatile read
// (plain `hull_count < count`!) drops to **7** (`784/784 B`, al=6, mk=6: 241/247 insns exact, `hull_count < count`
// automatically flips to `cmp bx, word ptr [esp+0x28]` with zero back-edge `edx` reload; **10** with al=6, mk=3 on
// the 96 base; **12** on `pi`; **31** on `(short)(i - j)`), and non-volatile value-changing `current = 0` or `NONE`
// also flips `hull_count < count` to `cmp bx, word ptr [esp+0x28]` (al=7), whereas `current = count + 1` keeps the
// back-edge `edx` reload (93) and unreachable `memmove(&count, &count, 0)` regresses (267/282), proving the two
// remaining pockets are (1) any direct `count` read for `current` in BB2 pulling `hull_count < count` into `count`'s
// `edx` split, and (2) `short hull_count` needing a fifth compaction value to keep `indices` above `current` without
// hoisting `indices[i]` above `test di, di; jle`.
// M3 lane 5 r298 (H2M_FAST with 0x239b80, 0x239cb0 and 0x239d50 MATCH, 0x23a6f0 129; control 119 at 784 B, aligned
// 25, masked 14). Most of the count is one row of shift from the head (retail zeroes the heading first and reads the
// current point's start from the count's home; ours keeps the count in EDX and reloads it for the pass head). Forms
// (declaration orders in the `== 2` block, match-only): departure flag, current, lowest x, lowest y 119 (same code);
// departure flag, lowest y, lowest x, current 119; heading, departure flag, current, lowest y, lowest x 113 (aligned 26,
// masked 11); heading, current, departure flag, lowest y, lowest x 112 (aligned 26, masked 11: left are the current's
// read from the count's home, the pass head's count compare against memory, the lowest scan's loop-head pad, the
// closure's operand order, the compaction's span and the third exit); current, heading, departure flag, lowest y,
// lowest x 112 (same code). The compaction as `hull_count = i - j;` with `sizeof(short) * (i - j)` 153. Body unchanged.
// w4b r1322 (wave 4, fast with 0x239b80, 0x239cb0 and 0x239d50, all MATCH; control 119 at 784/784 B): adopted retail's
// statement order in the `== 2` block (`short current = count;`, `bool left_start = false;`, `real previous_angle =
// 0.f;` moved ahead of the lowest scan, `lowest_y` before `lowest_x`) with the departure as `if (!left_start)
// left_start = points2d_differ(...)` 111 (784/784 B; 112 with the `left_start || points2d_differ(...)` form). Other
// declaration orders 111-116 (previous_angle first, current last, left_start/current swapped), none lower. Not
// reproduced: the 104 of GA r50 on this base; what is left is retail's `mov edi, [esp+0x28]` reading the count's home
// for `current`.
// M3 lane GD r36 (17 compiled untried fast trials with 0x239b80, 0x239cb0, 0x239d50, 0x23a160 and 0x23a220 MATCH
// unless noted, 0x23a6f0 42; control 111 at 784/784 B, +0x28, fr=0x14, al=26, mk=11; body unchanged): `inline` on
// `function_239b80` or `function_239e50` 111 each (same code, peers MATCH); `switch (function_239b80(...))` with
// explicit `case 0: case 1: break; case 2:` + single-exit `done_loop:` 111 (785 B, al=24, mk=9, E3=1); `for (i = 0,
// current = count; i < count; ++i)` + single-exit `done_loop:` 110 (785 B, al=23, mk=8, E3=1, -1 under keep bar);
// `if (count > 0)` splitting `current = count` 257 (753 B, 0x239d50 80); `short hull_count = 0` + single-exit
// `done_loop:` with `size_t`/`long` `bytes = sizeof(short) * (short)(i - j)` before or after `hull_count = i - j`
// 128 each (784 B, al=45, mk=31, CL=1 CS=1 E3=1, 0x239d50 MATCH: keeps `indices` above `current` without hoisting
// `indices[i]` above `jle`, but moves the `memmove` block ahead of the outer loop increment); `short hull_count = 0`
// with `long span = i - j; hull_count = (short)span; sizeof(short) * hull_count` 246 (multi-return 212; with `src`
// local 246; `(size_t)hull_count * sizeof(short)` 246; `short diff` + `long copy_bytes` 246; all 0x239d50 80);
// `(from, to)` equality helper at both departure and closure 263 (`static inline` or `__forceinline`; with `short
// diff` + `long copy_bytes` 255; with `size_t bytes` 223). Body unchanged.
// M3 lane 5 r306 (reduced-image screen with 0x239b80, 0x239cb0 and 0x239d50 MATCH each run; control 111 at 784 B, first
// +0x28: the body after the head is retail's one instruction out of step, since ours keeps the count in EDX for the pass
// head and copies it to `current`, where retail reads the count's home for `current` and compares it from memory).
// Forms: the lowest x and y declared at function scope ahead of the classifier call 169 (first +0x3); the lowest scan
// reading the point into named `real x` and `real y` locals 238; the pass block's `next` declared after the best angle
// and delta 111 (same code); the pass block's four locals declared ahead of the index store 109 (only the store, the
// increment and the hull count's spill swap places; a statement order, not kept); the lowest scan copying the point into
// a `point2f` local 259 (799 B); the scan arm setting `current` first 111 (same code); the scan arm storing y before x
// 110 (the two stores swap; a statement order, not kept); the NONE and closing-index exits joined in one test ahead of
// the departure update 220 (first +0x4); both scan loops' counters stepped the other way (`i++`, `++j`) 111 (same code).
// Body unchanged.
// M3 lane GC r38 (30 compiled untried fast trials across 2 batches with all 8 peers 0x23a430, 0x239b80, 0x239cb0,
// 0x239d50, 0x23a160, 0x23a220, 0x23a6f0 and 0x23a2b0 MATCH unless noted; control 111 at 784/784 B, +0x28, fr=0x14,
// al=26, mk=11). Measured, HELD by machine 3 (plain-confirmed 111 -> 99, 784/784 B, +0x28, al=14, mk=11, all 8 peers MATCH): unified
// `clip_points_equal_23a6f0(from, to, epsilon)` with `points2d_differ(from, to)` right above it (`to - from`), updating
// its call in 0x239e50 (`(&points[indices[0]], &points[current], k_real_epsilon)`) and both calls in 0x23a6f0 together,
// matching retail's closure block (`0x23a089..0x23a0d4`, `mov cx, [ebp]` / `mov al, [esp+0x30]` / `movsx edx, dx` /
// `movsx ecx, cx`, 122 consecutive insns exact from wrap loop through Epilogue 2). Also tried on the unified helper:
// multi-return `hull_count = i - j; sizeof(short) * (short)hull_count` 104 (`784 B, +0x40, al=22, mk=15`); single-exit
// `done_loop:;` inside `if (== 2)` with `if (j < i) goto done_loop;` + `break;` in `else` 95 (`785/784 B, +0x28,
// al=11, mk=8, E3=1`, NOT kept: +1 B over retail and in-block goto; same 95 with `2 * span`, outer `short next` used in
// all 4 post-scan tests, `short total = count` for all/scan/hull, `previous_angle` before `current`, reversed `count >`
// compares, De Morgan `while`, `point2f const *pt = &points[j]`, or `hull_count >= count` first; 98 with `current` last,
// `__forceinline` lowest-point helper, `while` lowest scan with `current` after `i`, or `sizeof(short) * (short)hull_count`
// at `784 B, +0x40, al=18`; `done:` at final return 225; `current = next` after `NONE` or bottom 240 with `0x239d50` 80;
// separate `lowest_index` 226 with `0x239d50` 80; `while (true)` 266; `!clip_points_equal_23a6f0` departure 232;
// `hull_count = i - j` + `(short)(i - j)` or `short span` 131 at `786 B`, `memmove` first 272; `short hull_count = 0` +
// `size_t copy_bytes = sizeof(short) * (short)(i - j)` 116 at `784 B, sh=1` with multi-return 122 or `i < (long)hull_count`
// 116, `long copy_bytes` 226 with `0x239d50` 80). Left at 99: `mov edi, [esp+0x28]; mov edx, ebx` + `cmp bx, word ptr
// [esp+0x28]`, compaction `sub/movsx/shl edx, 1`, and Epilogue 3 `mov ax, word ptr [esp+0x10]`.
// HELD by machine 3: each call computes the same difference either way, so the helper's argument order is picked by
// score; reverted until it is part of a byte match. Body unchanged at 111.
// M3 lane GD r43 (13 compiled untried fast trials with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0,
// 0x23a430 and 0x23a6f0 all MATCH unless noted; control 111 at 784/784 B, +0x28, ins 247/247, al 25, mk 9; body
// unchanged): 0x239b80 parameters as (points, count), PRIVATE 0x239b80, pre-increment hull_count/compaction loops,
// indices[(short)hull_count++], and inline distance2d helper all 111 (same code); split current decl/assign 114;
// drop span using sizeof(short) * (short)hull_count 116 (784 B, +0x40, al 32, mk 12); short hull_count with
// (size_t)sizeof(short) * (short)(i - j) 134 (784 B, +0x40, 0x239d50 MATCH, shl edx,1 inlined before inc edi),
// with sizeof(short) * (short)hull_count 212 (0x239d50 80); drop only post-loop return 186 (759 B), also break after
// compaction loop 228 (763 B); if ((short)hull_count == count) swap 165 (784 B); plain static inline lowest_point
// helper 358 (668 B). Body unchanged at 111.
// M3 lane GA r108 (18 compiled untried fast trials with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0,
// 0x23a430 and 0x23a6f0 all MATCH unless noted; control 111 at 784/784 B, +0x28, ins 247/247; body unchanged):
// `switch (function_239b80(count, points))` without `goto` (`case 0: case 1: break; case 2:` with return 235 at 787 B,
// with break 160 at 784 B, `case 2:` only 235 at 787 B, + `sizeof(short) * (short)(i - j)` 234 at 788 B matching `shl
// edx, 1`, with `short hull_count` 277 at 752 B breaking `0x239d50`); function-scope `short current = count` before
// classifier 157 (792 B, matches Epilogue 3); `long current = count` 245 (765 B, breaks `0x239d50`); top-tested
// `while`/`for` `((short)hull_count < count)` with early returns and post-loop compaction 231/231 (784 B, matches
// Epilogue 3; + `switch` 253); `point2f lowest` 253 (799 B); compaction `(long)(short)hull_count << 1` 116 (784 B,
// +0x40) and `sizeof(short) * (short)(i - j)` 138 (784 B, matches `shl edx, 1` with `0x239d50` MATCH); `__stdcall`,
// `point2f const *point = &points[i]`, `better` bool in lowest scan, `classification` local, and bare function-scope
// `short current` all tie 111 (same code). Body unchanged.
// M3 lane 15 r209 (reduced-image screens with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and
// 0x23a6f0, MATCH unless named; control 111, aligned 26, masked 11). Symbol count (diagnostic): 1, 2, 3 or 8 unused
// initialised locals at the top 111 each (same code), so the count home's memory reads, the closure's register roles
// and the compaction are not a count state. The hull count as a short with `hull_count = i - j` and its length
// `sizeof(short) * hull_count` 212 (764 B; the count then arrives in EAX and 0x239d50 goes to 80: with the long hull
// count the count stays a stack argument as in retail, so the caller's match rests on it). The first point's address
// named ahead of the departure test 231 (+0xe); the departure as `left_start = left_start || points2d_differ(...)`
// 112; the closure's two points written `points + current` and `points + indices[0]` 111 (same code). The candidate
// update's four stores in the reverse order (next, delta, angle, distance) 115; the first acceptance test named as a
// bool ahead of the `if` 111 (same code); the angle wrap as an empty-bodied `for` 111 (same code). Body unchanged.
// M3 lane GA r114 (23 untried clean fast trials + 5 `standard` diagnostics across 2 batches with 0x239b80, 0x239cb0,
// 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and 0x23a6f0 all MATCH unless noted, 0 caveats; control 111 at
// 784/784 B, +0x28, fr=0x14; body unchanged): `unsigned long`/`int hull_count`, `while (j < count)`, `bool done`
// do-while, `sqrt(dy*dy+dx*dx)`, `dpx/dpy` locals for `atan2`, `while (-k_real_epsilon > delta)`, flipped `best_delta`
// compares, `indices[(short)hull_count++]`, `short total = count` (before classifier for call+i, for `current`, or
// inside for `i` only), `(long)i < (long)count`, De Morgan `while (!left_start || !eq)`, and `short limit = count` for
// `hull_count < limit` and `j < limit` all tie 111 (same code, all 8 peers MATCH); `long count` param 111 (`0x239d50`
// 11); late `current = count` assign 114; compaction `bool found` 159 (792 B); `memmove` after `for (j)` 212 (784 B);
// `short hull_count` keeping `span` 212 (764 B, `0x239d50` 80); `if (count > 0) for (i != count)` 230; post-scan
// `short first_index = indices[0]` 247 (794 B, `0x239d50` 80); `hull_count = 0` split into `if`/`else` 267 (761 B,
// `0x239d50` 80). Diagnostics (reverted): `standard` marker on HEAD 187 (fr=0x10), on pure `short hull_count` +
// `done_loop:` + `hull_count = i - j; memmove(..., sizeof(short) * hull_count)` 257 (766 B, fr=0x14, `0x239d50` MATCH;
// same 257 with unified `(from, to)` equality, al=20: matches all 34 compaction/memmove insns verbatim without
// hoisting `indices[i]` above `jle`, while `hull_count = 0` claims `ebp` over `indices`), on `long hull_count` +
// unified equality 248 (with `done_loop:` 239, `0x239d50` 34). Body unchanged.
// M3 lane GD r53 (16 untried compiled fast trials with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0,
// 0x23a430 and 0x23a6f0 all MATCH unless noted, 0 caveats; control 111 at 784/784 B, +0x28; body unchanged):
// `(short)hull_count != count`, `(long)(short)hull_count < (long)count`, folding `current != indices[0]` into `while`,
// `if (current != NONE) { ... } else break;`, and direct returns on `NONE`/`indices[0]` all tie 111 (same code);
// `hull_count < count` and `hull_count < (long)count` 119 (784 B); `(short)hull_count * 2` and `(size_t)(short)hull_count
// * sizeof(short)` 116 (784 B); `short current = count` before `if` + `(short)hull_count` compaction 156 (791 B, E3=1),
// all three locals before `if` 245 (792 B, E3=1); `unsigned short current` 244 (784 B, E3=1); `long j` candidate scan
// 198 (`0x239d50` 34); compaction `long i` 148, `long j` 221 (`0x239d50` 80); early `if (!= 2) return 0;` 233 (787 B).
// M3 lane GB r115 (28 compiled untried fast trials across 2 batches checking all 8 matched peers 0x239b80, 0x239cb0,
// 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and 0x23a6f0 all MATCH unless noted, 0 caveats on 0x239e50; control
// 111 at 784/784 B, +0x28, fr=0x14, 247/247 insns; body unchanged): lowest-scan stepped pointer 110 (784 B, -1 under
// bar, swaps `add eax, 8`/`inc ecx`); `best_distance` after `hull_count++` 111 and `real const eps` 111 (same code);
// forceinline lowest out-param helper 112 (784 B); reversed `(points, count)` forceinline lowest helper 211 (765 B,
// `0x239d50` 80); `previous_angle` stored ahead of `current` 113; `polygon_difference_23a220` in candidate loop 231
// (784 B); hoisted current-point pointer 259 (763 B, fr=0x10); stepped candidate pointer 171 (784 B); pre-increment
// `++hull_count` 226 (784 B); `if (count > 0 && ...)` 208 (`0x239d50` 80); compaction `if (>= count)` early-return
// 165 (784 B); `while (j < i && indices[j] != indices[i])` 212 (long or short `hull_count`, 784 B); `break`+`break`
// single-exit 228/227 (763/764 B); `long hull_count`: `sizeof(short) * (i - j)` 145, `memcpy` 170 (800 B), `short *src`
// 138, `memmove` before `hull_count = i - j` 226, `(short)hull_count << 1` 116 (784 B, +0x40), `(unsigned short)span *
// 2` 134; `short hull_count = 0`: `sizeof(short) * (i - j)` (with or without `short span`) 121 (784 B, `0x239d50`
// MATCH), `long span = i - j; hull_count = (short)span; sizeof(short) * (short)span` 116 (784 B, +0x40, `0x239d50`
// MATCH), `memmove` before `hull_count = i - j` 132 (`0x239d50` MATCH), `(size_t)hull_count * sizeof(short)` or
// `hull_count << 1` 212 each (764 B, `0x239d50` 80). Body unchanged at 111.
// M3 lane GC r54 (22 compiled untried fast trials across 2 batches checking all 8 matched peers 0x239b80, 0x239cb0,
// 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and 0x23a6f0 all MATCH unless noted, 0 caveats; control 111 at
// 784/784 B, +0x28, fr=0x14, 247/247 insns; body unchanged): closure through `points2d_differ` (`!left_start ||
// points2d_differ(...)` or `!(left_start && !points2d_differ(...))`) 114 each (784 B, 248/247: matches closure register
// roles `cx/al/edx/ecx` except adding `fxch st(1)`); single-exit `done_loop:` inside `if (== 2)` with `points2d_differ`
// closure recovers Epilogue 3 (`mov ax, word ptr [esp+0x10]`) at 110 with `short span` (785/784 B, -1 under bar, +1 B),
// 114 with `sizeof(short) * (short)hull_count` (784 B, +0x40; same 114 with `long span` or `count > i`), 146 with
// `sizeof(short) * (short)(i - j)` (786 B, `shl edx, 1`, `0x239d50` MATCH), multi-return `(short)hull_count` 120 (784 B,
// +0x40), `if ((short)hull_count >= count)` with `break` or `bool done` 209 each (784 B), `short next = NONE` before
// `if (< count)` 251 (807 B, `shl edx, 1`), `long i` lowest scan 663 (1111 B); a `static inline` lowest-point helper
// returning `short` 350 (672 B, out of line; `__forceinline` 211 at 765 B, `0x239d50` 80); a `static inline` compaction
// helper returning `short` 307 (682 B, out of line); `short hull_count = 0` with `size_t` byte count `sizeof(short) *
// (short)(i - j)` 134 multi-return / 128 single-exit (both 784 B, `shl edx, 1`, `0x239d50` MATCH), with `2 * (int)hull_count`
// 212 (764 B, `0x239d50` 80), and with `(i - j) * sizeof(short)` 121 (784 B, `0x239d50` MATCH); `long hull_count` with
// `long` span cast `(short)` in copy size 116 (784 B, +0x40); `if (i > 0)` compaction guard and folding `NONE`/`indices[0]`
// into `while` both tie 111 (same code). Body unchanged at 111.
// M3 lane 12 r247 (reduced-image screens with 0x239b80, 0x239d50 and 0x23a6f0 MATCH; control 111 at 784/784 B,
// +0x28, masked 15 rows; body unchanged): the first index read as `*indices` 111 (same code); the candidate test with
// the first index on the left (`indices[0] == j || indices[0] != next`) 113; the closure's points as (first, current)
// 107 (masked 16: first index in ECX, flag in AL and current sign-extended in place in EDX as retail, but first minus
// current; the same reading as the earlier 110 on the 114 base, an argument order picked by score, not kept); the
// lowest-point tests with the point on the left (`points[i].y < lowest_y - k_real_epsilon || ...`) 111 (same code);
// the pass test as `count > (short)hull_count` 111 (same code). Body unchanged at 111.
// M3 lane 13 r218 (fast with all eight matched neighbours, MATCH each run; control 111 at 784/784 B, +0x28, aligned
// 26). Reading: the count's register piece (EDX, split late from the whole count, which is not coloured) takes the
// lowest scan's bound, `current = count` and the first pass test, so ours reloads the count into EDX on the closure's
// back edge where retail tests the count from its home; with EDX then free, retail sign-extends the current index in
// place and the closure's first index takes ECX. A forced-ranking search (128 single decisions) found nothing below
// 107 (the first index in ECX), 109 (the span in EBX). Forms: the lowest scan and its two coordinates in a block of
// their own 111 (same code); the first point's address named once after the NONE test and used by the departure test
// and the closure 231 (+0xe); `short next = NONE` first in the pass 111 (the NONE load moves up, aligned 28), with
// the scan block as well 111; the copy size as `span * sizeof(short)` 111 (same code). Body unchanged at 111.
// M3 lane 16 r256 (H2M_FAST with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and 0x23a6f0,
// all MATCH each run; control 111 at 784/784 B, +0x28). Forms: the current index declared after the flag, heading and
// lowest coordinates, just ahead of the scan 114; the lowest scan as a `while` loop with its own increment 111 (same
// code); the lowest x declared ahead of the lowest y 113; the current index declared after the flag and heading,
// ahead of the coordinates 112; the flag and heading declared after the lowest scan 118. Body unchanged.
// M3 lane 8 r301 (H2M_FAST with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and 0x23a6f0, all
// MATCH each run; control 111 at 784/784 B). The lowest scan storing the index ahead of the coordinates 111 (same
// code), storing y ahead of x 110; the heading stored ahead of the current index after the scan 113; `best_delta`
// declared ahead of `best_angle` 110; `best_distance` declared last in the pass 111 (same code). Body unchanged.
// M3 lane 12 r251 (fast screen with 0x239b80, 0x239cb0, 0x239d50, 0x23a160, 0x23a220, 0x23a2b0, 0x23a430 and 0x23a6f0,
// MATCH each run unless noted; control 111 at 784 B, aligned 25, register-masked 10). Reading: retail treats the hull
// count as a 16-bit value kept in a 4-byte frame cell: the compaction subtracts the two index registers whole (`mov
// ebx, edi; sub ebx, esi`), stores EBX unextended, widens it only for the copy size (`movsx edx, bx; shl edx, 1`), and
// the not-convex exit reads the cell as a word; and the count parameter stays in its home (`current = count` and the
// pass test read it there, only the lowest scan's bound is copied from EBX). Forms, with aligned counts: `short
// current = count` declared ahead of the first call, after or before the hull count, 157 each (792 B, aligned 66: the
// points then arrive in EDI and current takes ESI); the compaction as `hull_count = i - j` with the copy size from
// `(short)hull_count` 116 re-measured (aligned 32, masked 13: the span is narrowed after a second sign extension, not
// retail's rows); both together 156 (791 B, aligned 104). A `short` hull count: with the span local or with
// `hull_count = i - j` and the size from it 212 each (764 B, 0x239d50 DIFF: the count becomes a register argument
// and takes EBX whole, the hull count goes to EAX pieces); with the size from `i - j` 121 re-measured (784 B, aligned
// 37, masked 14); with the copy ahead of the store 132 (aligned 46). The long hull count stored as `(short)(i - j)`
// 209 (767 B, 0x239d50 DIFF). So the long count with short reads is still the only form that keeps the count
// parameter out of a register. Body unchanged.
// @retail 0x239e50
short function_239e50(short count, point2f const *points, short *indices)
{
	long hull_count = 0;

	if (function_239b80(count, points) == 2)
	{
		short current = count;
		bool left_start = false;
		real previous_angle = 0.f;
		real lowest_y = FLT_MAX;
		real lowest_x = FLT_MAX;
		for (short i = 0; i < count; ++i)
		{
			if (lowest_y - k_real_epsilon > points[i].y ||
				lowest_y > points[i].y && lowest_x + k_real_epsilon > points[i].x ||
				lowest_y + k_real_epsilon > points[i].y && lowest_x - k_real_epsilon > points[i].x)
			{
				lowest_x = points[i].x;
				lowest_y = points[i].y;
				current = i;
			}
		}

		do
		{
			if ((short)hull_count < count)
			{
				real best_distance = -FLT_MAX;
				indices[(short)hull_count] = current;
				hull_count++;
				short next = NONE;
				real best_angle = FLT_MAX;
				real best_delta = FLT_MAX;

				for (short j = 0; j < count; j++)
				{
					real dx = points[current].x - points[j].x;
					real dy = points[current].y - points[j].y;
					real distance = (real)sqrt(dx * dx + dy * dy);
					if (distance > 0.000244140625f)
					{
						real angle = (real)atan2(points[j].y - points[current].y, points[j].x - points[current].x);
						real delta = angle - previous_angle;
						while (delta < -k_real_epsilon)
							delta += g_55e470;
						if (delta < best_delta - k_real_epsilon ||
							!(delta > best_delta + k_real_epsilon) &&
							(j == indices[0] || next != indices[0] && distance > best_distance))
						{
							best_distance = distance;
							best_angle = angle;
							best_delta = delta;
							next = j;
						}
					}
				}

				current = next;
				previous_angle = best_angle;
				if (current == NONE)
					break;
				if (!left_start)
					left_start = points2d_differ(&points[indices[0]], &points[current]);
				if (current == indices[0])
					break;
			}
			else
			{
				for (short i = 0; i < (short)hull_count; i++)
				{
					short j;
					for (j = 0; j < i; j++)
					{
						if (indices[j] == indices[i])
						{
							short span = i - j;
							hull_count = span;
							memmove(indices, &indices[j], sizeof(short) * span);
							break;
						}
					}
					if (j < i)
						return (short)hull_count;
				}
				return (short)hull_count;
			}
		}
		while (!(left_start && clip_points_equal_23a6f0(&points[current], &points[indices[0]], k_real_epsilon)));
		return (short)hull_count;
	}

	return (short)hull_count;
}

PRIVATE __forceinline void polygon_difference_23a220(point2f const *a, point2f const *b, vector2f *result)
{
	result->i = a->x - b->x;
	result->j = a->y - b->y;
}

// The polygon's edges and the point's offset are both differences of two vertices: the edge
// runs from the current vertex to the next one (wrapping round the end), the offset from the
// current vertex to the tested point. A point that lies farther from an edge than the radius
// is outside the polygon, so the function returns false for it.
// @retail 0x23a160
bool function_23a160(point2f const *point, real radius, short count, point2f const *points)
{
	short total = count;
	bool result = true;
	real radius_squared = radius * radius;
	for (short i = 0; i < count; i++)
	{
		long next = (i + 1 >= total) ? 0 : i + 1;
		point2f const *current = &points[i];
		vector2f edge;
		polygon_difference_23a220(&points[next], current, &edge);
		vector2f offset;
		polygon_difference_23a220(point, current, &offset);
		real edge_j_value = edge.j;
		real edge_i_value = edge.i;
		real length_squared = edge_i_value * edge_i_value + edge_j_value * edge_j_value;
		if (length_squared != 0.f)
		{
			real cross = offset.i * edge.j - offset.j * edge.i;
			if (cross > 0.f && cross * cross > length_squared * radius_squared)
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* true when the point lies on the inner side of every edge of the polygon,
   to within epsilon */
// @retail 0x23a220
bool function_23a220(point2f const *points, short count, point2f const *point, real epsilon)
{
	bool result = true;
	for (short i = 0; i < count; i++)
	{
		point2f const *current = &points[i];
		long next = (i + 1 >= count) ? 0 : i + 1;
		vector2f offset;
		polygon_difference_23a220(point, current, &offset);
		vector2f edge;
		polygon_difference_23a220(&points[next], current, &edge);
		if (edge.i * offset.j - edge.j * offset.i < -epsilon)
		{
			result = false;
			break;
		}
	}
	return result;
}

/* clips the polygon against the line, keeping the points whose distance is not negative, and writes them to
   output (which may be the input array); a crossing point is added wherever an edge changes side, and a point
   that lands within epsilon of the first or of the previous output point is dropped. The result is 0 when
   nothing lies clearly on the kept side, the input unchanged when nothing lies clearly on the other side,
   and otherwise 0 when fewer than three points remain; when output fills up the input is copied back and
   NONE returned.
   point_mask, when given, has a bit per input point and comes back with a bit per output point: an input
   point keeps its bit, a crossing point always has it set */
// @retail 0x23a6f0
short function_23a6f0(point2f *output, short count, point2f const *points,
	plane2f const *plane, short capacity, dword *point_mask, bool *clipped, real epsilon)
{
	point2f copy[512];
	short result = 0;
	bool positive = false;
	bool negative = false;
	dword mask = 0;
	if (clipped)
		*clipped = false;
	if (points == output)
	{
		memcpy(copy, points, count * sizeof(point2f));
		points = copy;
	}
	short total = count;
	point2f const *previous = &points[total - 1];
	real previous_distance = (previous->y * plane->n.j) + (previous->x * plane->n.i) - plane->d;
	bool previous_inside = previous_distance >= 0.f;
	for (short i = 0; i < total; i++)
	{
		point2f const *current = &points[i];
		real distance = current->y * plane->n.j + plane->n.i * current->x - plane->d;
		bool inside = distance >= 0.f;
		if (distance > epsilon)
			positive = true;
		else if (0.f - epsilon > distance)
			negative = true;
		if (inside != previous_inside)
		{
			if (result == capacity)
			{
				result = NONE;
				break;
			}
			if (clipped)
				*clipped = true;
			real dx = previous->x - current->x;
			real fraction = 0.f;
			real dy = previous->y - current->y;
			real denominator = plane->n.i * dx + dy * plane->n.j;
			real unclamped;
			if (denominator != 0.f)
				unclamped = 0.f - (current->y * plane->n.j + plane->n.i * current->x - plane->d) / denominator;
			else
				unclamped = fraction;
			fraction = unclamped < 0.f ? 0.f : unclamped > 1.f ? 1.f : unclamped;
			output[result].x = dx * fraction + current->x;
			output[result].y = dy * fraction + current->y;
			mask |= FLAG(result);
			result++;
			if (result != 1 && (clip_points_equal_23a6f0(&output[result - 1], output, epsilon) ||
				clip_points_equal_23a6f0(&output[result - 1], &output[result - 2], epsilon)))
				result--;
		}
		if (inside)
		{
			if (result == capacity)
			{
				result = NONE;
				break;
			}
			output[result] = *current;
			SET_FLAG(mask, result, point_mask ? TEST_FLAG(*point_mask, i) : false);
			result++;
			if (result != 1 && (clip_points_equal_23a6f0(&output[result - 1], output, epsilon) ||
				clip_points_equal_23a6f0(&output[result - 1], &output[result - 2], epsilon)))
				result--;
		}
		previous = current;
		previous_inside = inside;
	}
	if (result != NONE)
	{
		if (result < 3)
			result = 0;
		if (!positive)
			result = 0;
		else if (!negative)
		{
			memcpy(output, points, total * sizeof(point2f));
			result = total;
		}
	}
	else
		memcpy(output, points, total * sizeof(point2f));
	if (point_mask)
		*point_mask = mask;
	return result;
}

// @retail 0x23a2b0
short function_23a2b0(short count, point2f const *points, short clip_count,
    point2f const *clip, short capacity, point2f *output, real epsilon)
{
    point2f buffers[2][512];
    for (short i = 0; i < clip_count && count > 0; i++)
    {
        short previous = i ? i - 1 : clip_count - 1;
        point2f *destination = i == clip_count - 1 ? output : buffers[i & 1];
        plane2f plane;
        plane.n.i = clip[previous].y - clip[i].y;
        plane.n.j = clip[i].x - clip[previous].x;
        real length = (real)sqrt(plane.n.i * plane.n.i + plane.n.j * plane.n.j);
        if (!(fabs(length) < 0.0001f))
        {
            real inverse = 1.f / length;
            plane.n.i *= inverse;
            plane.n.j *= inverse;
        }
        else
            length = 0.f;
        if (length != 0.f)
        {
            plane.d = plane.n.i * clip[i].x + plane.n.j * clip[i].y;
            count = function_23a430(count, points, &plane, epsilon, capacity, destination);
            if (count == NONE)
                return NONE;
        }
        else
        {
            plane.d = 0.f;
            memcpy(destination, points, count * sizeof(point2f));
        }
        points = destination;
    }
    return count;
}
