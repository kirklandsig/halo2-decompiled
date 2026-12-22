// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include "unknown_124f90.h"
#include "globals.h"
#include "unknown_0259d0.h"
#include "bit_vector.h"
#include <math.h>

struct s_portal_path_bsp;
struct s_14b240_owner;
struct s_bsp3d_disk;
void __stdcall function_18d730(s_portal_path_bsp *bsp, long cluster, point3f const *point,
	real range, long *indices, long *gains, long *portals, long *clusters, long *count);
real function_14b240(s_14b240_owner const *owner, s_bsp3d_disk const *disk, point3f const *point);
#include "unknown_21e230.h"
extern real g_4670fc;
extern long g_509420;
struct s_unknown_13bf00;
extern s_unknown_13bf00 *g_510c50;

struct s_loop_path_sound
{
	byte field_0[0x24];
	long tag;
	long field_28;
	long detail_tag;
	byte field_30[0x44 - 0x30];
	real range;
	dword flags;
	real inside;
	real portal;
	real outside;
	real fade_time;
	byte field_5c[8];
};

struct s_loop_path_bsp
{
	byte field_0[0x60];
	byte *portals;
	byte field_64[0xd8 - 0x64];
	s_loop_path_sound *sounds;
};

struct s_loop_path_choice
{
	real distance;
	real inside;
	real portal;
	real outside;
	long source;
	long tag;
	long cluster;
	real gain;
	s_decibels decibels;
	bool muted;
};

struct s_loop_path_target
{
	long tag;
	real gain;
	real step;
	s_decibels decibels;
	long priority;
	long cluster;
	long source;
	bool audible;
	bool muted;
};

struct s_loop_path_datum
{
	short salt;
	byte state;
	byte type;
	word flags;
	short field_6;
	real gain;
	long tag;
	s_decibels decibels;
	char source;
	char listener;
	short cluster;
};

struct s_loop_path_override
{
	byte field_0[0x3c];
	long tag;
	byte field_40[8];
	real suppression;
	real gain;
};

long looping_sound_new_attached(long tag_index, long object_index, short marker_index, long value);

struct s_loop_path_choices
{
	long count;
	s_loop_path_choice elements[2];
};

struct s_loop_path_targets
{
	long count;
	s_loop_path_target elements[3];
};

struct s_loop_path_existing
{
	long count;
	long elements[64];
};

PRIVATE inline real sound_inside_gain(s_loop_path_sound const *sound)
{
	if (sound->flags & 1)
		return sound->inside;
	return 1.0f;
}

PRIVATE inline long loop_path_source(s_loop_path_datum const *sound)
{
	return sound->type == 0 ? (long)sound->source : NONE;
}

PRIVATE inline real loop_path_pin(real value, real lower, real upper)
{
	return lower > value ? lower : (value > upper ? upper : value);
}

__forceinline s_decibels loop_path_decibels(s_decibels decibels)
{
	if (decibels.value < g_44a0b4.value)
		decibels = s_decibels(0xc2800000ul);
	else if (decibels.value > 0.0f)
		decibels = s_decibels(0ul);
	return decibels;
}

__forceinline real loop_path_linear(s_decibels value)
{
	s_decibels pinned = loop_path_decibels(value);

	real scaled = pinned.value * 0.05f;

	return (real)exp(scaled * 2.3025851f);
}

__forceinline s_decibels loop_path_logarithmic(real gain)
{
	real value = gain < 0.0f ? 0.0f : (gain > 1.0f ? 1.0f : gain);
	real decibels;

	if (gain > 0.0f)
	{
		real raw = (real)(20.0f * log10(value));
		if (!(raw < g_44a0b4.value))
			decibels = raw > 0.0f ? 0.0f : raw;
		else
			decibels = g_44a0b4.value;
	}
	else
	{
		decibels = g_44a0b4.value;
	}

	return loop_path_decibels(s_decibels(decibels));
}

PRIVATE inline real loop_path_fade_time(long source)
{
	s_loop_path_sound *definition = &((s_loop_path_bsp *)g_4e0348)->sounds[source];
	real fade_time = 2.0f;
	if (!(fabs(definition->fade_time) < 0.0001f))
		fade_time = definition->fade_time;
	return fade_time;
}

PRIVATE inline s_loop_path_datum *loop_path_get(s_record_pool *pool, long index)
{
	return &((s_loop_path_datum *)pool->data)[index & 0xffff];
}

__forceinline long loop_path_start(s_record_pool *pool, long tag, real gain)
{
	long index = NONE;
	if (tag != NONE)
	{
		index = looping_sound_new_attached(tag, NONE, NONE, 0);
		if (index != NONE)
		{
			s_loop_path_datum *sound = loop_path_get(pool, index);
			sound->flags |= 1;
			sound->gain = gain;
		}
	}
	return index;
}

// score 302 (was 639): frame 0x4e0, 3327/3327 B, and leading 678 bytes (+0x2a6) plus override block and fade tail match
// retail; inside byte now at +0x1f, spill/decibel homes at +0x10/+0x14/+0x18, pool in EDI, 0xfdff in EBP,
// targets.elements in EBP, g_4e0348 in EBX, both loop_path_start sites single-pointer. Remaining: fraction in XMM2
// (retail XMM0), portal load ahead of je, used/existing.count tail-merge, 0x100 hoisted into EBX from inlined 0x188f90
// instead of NONE (-1), g_44a0b4 load vs immediate 0xc2800000 at new-target init, and approach_126660 addss operand order.
// Earlier score 324 (was 424): frame 0x4e0, 3327/3327 B, and leading 512 bytes (+0x200) match retail; pool in EDI, 0xfdff in
// EBP, targets.elements in EBP, g_4e0348 in EBX, both loop_path_start sites single-pointer, and 0xc2800000 no longer
// hoisted in EBP. Remaining: inside byte at +0x1b (retail +0x1f), 0x100 hoisted into EBX from inlined 0x188f90 instead
// of NONE (-1), g_44a0b4 load vs immediate 0xc2800000 at new-target init, and existing.count++ / used-bit RMW shape.
// Earlier score 515 (was 913): the frame is 0x4e8 for retail's 0x4e0 (every home 8 higher), the override loop holds the
// target count in EBP where retail re-reads it after each store, and the pool takes EDX for EDI with no NONE in
// EBX and no hoisted 0xfdff mask.
// M3 lane GB r3 (fast with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90; control 837, 3327/3327 B, +0x2, all 8 companions MATCH; 43 trials, body unchanged): on main's 837 base: consistent 2-caller loop_path_fade_time (0x18bb80 idiom) + fade data_iterator_next_inlined 940 (3274 B, al 612, mask 499; keeping fade loop 936; direct g_4e0348 both loops 885; definition ptr both loops 940), + single-ptr loop_path_start 963 (alone 867), + 0x2195f0 linear shape 924 (alone 857 at 3327 B; scaled-only 851), all three 914 (mask 374), + approach_126660 961, + word* flags 961, + direct g_4ed28c 938, + reused iterator 937, + override order & scale local 961 (3242 B, mask 324); s_levels 3-real copy 923; s_decibels override += 838; flag_bits if-form 837 (same code), bitfield assigns 855. On counted-list + const-ref lead (+0x27, frame 0x4e0, 851 at 3302 B, al 332, mask 156): consistent 2-caller loop_path_fade_time 854 (al 326, mask 142: matches both fade-time address forms); separate fade iterator 833 (3327 B); s_levels copy 888; s_decibels 851; direct g_4ed28c 851; bg predicate / word_flags_set 851; no query flags local 855; !(fabs(-range) < 0.0001f) + distance local 856 (mask 139: removes fxch); existing slot pre-inc 835 (3327 B); flag_bits if-form 831 (3327 B, al 338, mask 151); flag_bits assigns 852 (al 300, mask 132: drops mov ebp, 0x200 hoist, moves pool out of EDX to EBP, puts NONE in EBX across target loop and hoists g_4e0348 into EBX for fade scan, matching 52 consecutive target-allocation/start instructions).
// M3 lane GB r12 (26 fast trials with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90, 0x11c1b0; control 837 at 3327/3327 B, +0x2, all 9 matched peers MATCH; body unchanged): on main's 837 base: 2-caller loop_path_fade_time (ternary/if) + fade data_iterator_next_inlined 937/940 (3278/3274 B, mk 416/419; reused iterator 940), single-ptr detail tail alone 837 (same code), + single-ptr loop_path_start 867 (3299 B), 0x2197f0 linear/log helper shape 863 (3327 B, al 681, frame 0x4d4), + fade helper/iter 924 (mk 385), `(long)source != NONE` in both scans 837 (same code), query tag/flags/scale locals + combined flags 4|2 repair 876 (3304 B), combined clean main 921 (3329 B, mk 379), tag read before sound ptr 937 (3292 B), bsp->sounds fade time in build loop 933 (3285 B), all four main tweaks 964 (3269 B). On clean count-first stacks (`{ long count; T items[N]; }` for targets[3]/choices[2]/existing[64], frame 0x4e0, no const-ref pin): base 935 (3239 B, +0x27, al 448, mk 159), flags before duplicate check 926 (al 441), hoisted bsp->sounds 975 (3221 B), tag read before sound ptr (`bsp->sounds[index].tag` then `sound = &bsp->sounds[index]`) 849 (3239 B, +0x27, al 404, mk 143: matches prologue and first 86 insns through query/dup loop, but -88 B short of retail without the 14 g_44a0b4 reloads); on it, bsp->sounds fade + fade abs-index + outside=portal=inside + !audible + single-ptr start 903 (3209 B, al 843, mk 287; approach_126660 903, mk 279; PIN_126660 903; byte flags 912; fade data_iterator_next_inlined 892, mk 181; g_4e0348 fade time 869, al 511).
// MiniMax E (11-19): score 846 (was 846): no new form, no lower score. Read from the listing again: retail zeroes
// ESI at the entry and keeps the primary at frame+0x18 while our body zeroes EBP and keeps the primary at frame+0x24,
// retail's four query arrays start at frame+0xdc with the gains first and ours start at frame+0xe0 with the clusters
// and the indices in the other two slots, and retail reads the query count as a full word from frame+0x00 where our
// body narrows it. Reordering the four array declarations left every displacement unchanged, so the homes are not set
// by the declaration order. This round made the query count and the choice count full words: 919 with the query count
// alone, 964 with the choice count alone and 965 with both, all worse than 846, so retail's full-word count is not
// reached that way. Read off the listing, the four array homes run gains, indices, portals, clusters in retail and
// gains, clusters, portals, indices here, with the portals in the same slot in both.
// Earlier score 846 (was 846): Frame 0x4e0 agrees. The entry zero uses EBP and the target count, primary source and query arrays have different homes.
// entry zero, target-count, primary and query-array homes differ in the 0x4e0 frame.
// unchanged in m3 lane 9 r133 (at the end of this note). Earlier 846 (was 858): MiniMax S's PIN_126660 clamps (11-15, below) on lane 1 r109's form. Earlier 858 (was 866): m3 lane 1 r109 at the end of this note. Earlier 866 (was 866): s1F walk 11-06: walked against retail block by block, no behaviour difference. Retail accesses the query and choice
// frame layout and register homes remain (earlier starts 919 and 886 below).
// MiniMax H (11-12): no new form, no lower score (866): retail still reads the shared global g_44a0b4 from memory fourteen times and keeps it in xmm4 where ours stays in xmm5 for the whole function, the prologue still zeroes a different register than retail (ours ebp, retail esi), and the zeroed count's home still differs (esp+0x24 here, esp+0x88 in retail), so every frame offset after it differs.
// MiniMax E (11-11, run 80): no new form, no lower score (866): retail reads the shared global g_44a0b4 from
// memory fourteen times and keeps it in xmm4 again after the pointer stores, while ours (a plain real declared
// in another file) stays in xmm5 for the whole function; a reload would need a volatile qualifier or the
// address of the global, both ruled out, and the global's definition and second declaration are outside this
// file; the two pool scans' iterator walks, the gains array sharing a slot with the later existing list and
// the zeroed count's home remain the other differences.
// MiniMax H (11-11): no new form, no lower score (866); the prologue still zeroes a different register than retail (ours ebp, retail esi, which retail also pushes before the zeroing), and the zeroed count's home differs (esp+0x24 here, esp+0x88 in retail), so every frame offset after it differs.
// MiniMax S (11-11): no new form, no lower score (866); the prologue still zeroes a different register than
// retail (ours ebp, retail esi, which retail also pushes before the zeroing), and the zeroed count's home differs
// (esp+0x24 here, esp+0x88 in retail), so every frame offset after it differs.
// MiniMax G (11-12): no new form tried this round, no lower score (866): the prologue still zeroes ebp where retail
// zeroes esi, and the zeroed count still sits at esp+0x24 instead of esp+0x88, so the later frame offsets differ.
// MiniMax S (11-15): 853 (was 866) on its base; 846 with lane 1 r109's forms (coordinator, fast): the six clamps of this function through the existing PIN_126660 macro
// instead of the local pin helper; the body now has retail's length (3327 bytes) and 0x18bb80 stays matched. Left:
// the prologue still zeroes ebp where retail zeroes esi, and the zeroed count's home differs (esp+0x24 here,
// esp+0x88 in retail), so the later frame offsets differ.
// MiniMax S (11-10): no new form, no lower score (866): retail reads the query count as a dword at the loop head and
// keeps the choice count and the two loop indices in ESI/EDI/EAX, while ours narrows the count to a word and holds the
// outer index in EBP; taking the long count directly instead moves the frame offsets and scores 919. Retail's four
// 64-entry arrays sit at F+0xdc (gains), F+0x1e0 (indices), F+0x2e0 (portals) and F+0x3e0 (clusters) with the choice
// and target records at F+0x28 and F+0x7c; ours place them at F+0xe0/F+0x1e0/F+0x2e0/F+0x3e0, and reordering the
// declarations does not move them.
// MiniMax E (11-05): no new form, no lower score; the entry zero, the target, primary and query-array homes
// and the choice carriers are as the earlier rounds left them.
// s1F walk (11-06), at 866: walked against retail block by block, no behaviour difference. Retail accesses the query and choice
// Earlier at 866 (s1F walk 11-06): walked against retail block by block, no behaviour difference. Retail accesses the query and choice
// counts as dwords (0x18aeef, 0x18af10, 0x18af84, 0x18af81); the `short` copies here narrow them (no observable difference:
// counts <= 64). As `long` it scores 942, so it is not kept without a match. Frame 0x4e0 agrees; on the long form the choice count
// and first-loop index stay in memory (retail: ESI/EDI), 3297 bytes (retail 3327). s1F also tried, on that base: grouping
// {count, items[]} structs for targets+existing 933 (3327 B, frame 0x4e4), existing only 938, plus choices 1024-1025 (3413 B);
// the three 1.0f defaults as separate statements (retail's store order) 942. Retail evidence for grouped lists: counts at
// 0x34/0x88/0xec directly below arrays at 0x38/0x8c/0xf0, and the query gains share the existing list's slot at 0xec.
// MiniMax E (11-05): no new form, no lower score; the entry zero, the target, primary and query-array homes
// and the choice carriers are as the earlier rounds left them.
// M3 lane 10 r86 (fast with 0x18bb80, 0x18ab70 MATCH; control 866, aligned 1116, masked 503): retail scales the three gains by a copy
// of the hoisted global (`movaps xmm0, xmm7`, then two field-first products and the last in place on the copy). The scale named once
// as a local in that arm 918 (masked 502); the existing in-place vector scale on the three gains, diagnostic only (needs a cast)
// 917; the 1.0f defaults chained the other way round (retail's store order) 866 (same code), with the named scale 918; that with
// long query/choice counts and the count read directly 941 (3297 bytes, masked 490), with the vector scale 953 (3281 bytes).
// Earlier 919 (was 919): count/array homes and choice registers differ in the 0x4e0 frame;
// count/array homes and choice registers differ in the 0x4e0 frame;
// Frame 0x4e0 agrees; entry zero, target/primary/query-array homes and choice registers remain.
// choice pointer/post-increment 931; byte choice count 922; duplicate break 959;
// unsigned target count 919; used-mask memset 919.
// frame 0x4e0 agrees; target/primary and query-array homes differ.
// Existing-count word 939; query-cursor word 927; completed append 929; early primary 940; primary word 925.
// Earlier 886 (was 919): Frame 0x4e0 agrees; entry zero, target/primary/query-array homes and
// Frame 0x4e0 agrees; entry zero, target/primary/query-array homes and
// choice register remain. byte target count 934; short query count 886; byte query count 914;
// byte query cursor 927; byte duplicate cursor 928; short query with byte target count 932;
// short query with byte query cursor 935; short query with byte duplicate cursor 922; short
// query with long choice count 957.
// Round 150: clamp result 952; decibel result 907; direct target gain 925; shared target step 889; live definition table 918; logarithm failed exit 1110; both clamp results 930; direct gain with shared step 920 (fast).
// First/second/both query pointer walks 944/941/951; duplicate/conversion choice pointer walks 947/1008; target pointer walk 899; existing-index pointer walk 919; unused local mask removed 904.
// With retained short query count: word first query ordinal 915; word second query ordinal 898;
// word choice-conversion ordinal 923; word duplicate ordinal 929 (retail length); all four word ordinals 894.
// Unsigned word query/choice/both counts 886 each; dword/byte/word inside result 921/886/910;
// unsigned first-query/duplicate ordinals 886/886. Original executable source restored.
// Choice/primary flag observations 886/886; shared neighboring gain 959; both flags 886;
// choice flags+gain 959; primary flags+gain 959; all 959; early choice flags with all 953. All restored.
// Round 126: Named squared blend term 886; repeated portal endpoint 909; existing pin/get forceinline
// 886/886; single successful allocation guard 905; choice-cap test first 932; accumulated target gain 886;
// default-first detail result 884 (fast, gain below threshold); all restored.
// Round 180 current gain active/inactive/outside state/both gains/active-outside/inactive-outside/all/byte
// outside 890/889/887/893/891/890/894/887 (fast); all restored. Frame 0x4e0 agrees; entry zero,
// query-array/count and primary homes remain.
// Native floating decibel fields/conversions 998 (frame 0x4dc); all seven ordinary-
// inline conversion-helper combinations 998 each. Original integer-bit fields,
// helpers, query boundary and complete body restored.
// Datum consumed-bit/selection bits/both 886/886/886; audible/muted bit assignments alone and with
// consumed/selection/both 911/911/911/911; all with allocator bits 911. Original word view and statements restored.
// Round 369: short-query graph choice pointer early/late count 962/922; all query-array names and gains/portal/cluster names individually 886 each; early/late pointers with all names 962/922. All restored.
// Query arrays, matching records and inactive-pass workspaces ended at their real phase
// boundaries, all seven subsets and producer-count ending after snapshot: 886 each.
// Round 224: shared inline iterator first/second/both 968/1007/1103; shared calling iterator
// first/second/both 905/915/899; real iterator-step first/second 953/919. Original scans restored.
// Round 385: Existing allocator sentinel/zero/final-flag initialization, all seven subsets 886 each;
// all with exhaustive allocation result 890. Original helper and body restored; entry zero,
// target/primary/query-array homes and choice carriers remain.
// DL167: Existing-record lookup from completed long/dword/short/word search ordinal
// 892/892/893/893; each with a repeated target-tag snapshot 893/893/906/906. All
// original scans, result publication, fields and helpers restored (fast/full control 886).
// Round 249: native choice-muted/target-audible/target-muted byte domains, seven
// subsets 915/890/886/898/886/890/890; all signed bytes 890. Original bool fields,
// record layouts, complete body and every gain expression restored.
// Round 225: target-step snapshot 889; target-tag snapshot 886; both 894 at retail length;
// live pool 886; step/pool 889; tag/pool 886; all 894; all with direct computed gain 894.
// Original target observations, pool snapshot and computed gain local restored.
// Round 233: Common override attenuation, readonly override metadata and native
// used-bit expression in seven subsets, then complete used-word expression: 982/886/982/886/982/886/982/982.
// Common-result forms require a match; all original producers and body restored.
// Round 407: completed choice-duplicate ordinal long/dword/short/word, each with
// original/repeated-tag snapshot on the short-query graph 948/948/948/948/947/947/934/934. All restored.
// Round 415: existing hoisted-bound first/second pool scans and shared salted-index
// producer, seven subsets 886/886/886/924/924/924/924; all with forced datum getter 924.
// Original scanners, identifier expressions, getter and complete body restored.
// Round 424: positive uniqueness bool/byte/short/long decisions 886 each;
// each with default-first detail completion 884 (two-point gain rejected).
// Original duplicate result, detail expression and complete body restored.
// Round 434: complete native choice/converted-target publication and applied-target
// value, seven subsets 937/947/925/945/938/953/926; all with CRT publication 926.
// Original records, field computations, query counts, gain trees and body restored.
// Round 238: reused active flag/active gain/inactive gain field lvalues, seven
// subsets 886 each; all with flag binding at its first update 886. Original
// field accesses, helpers, scans and complete body restored.
// Round 249: Complete sound/portal/default table snapshots, masks 1..7,
// 970/937/973/948/982/924/987; all with query metadata before its producer 988.
// Original observations and complete body restored; exact-length 924 has the wrong frame.
// Round 47 (lane 10, fast): the four query arrays sit in other slots (retail gains +0xec, indices +0x1f0, portals
// +0x2f0, clusters +0x3f0; ours portals +0xf0, indices +0x1f0, clusters +0x2f0, gains +0x3f0) although retail reads
// them in our order (indices, clusters, gains, portals). The arrays renamed three ways 886 each; declared one per
// line in four orders 886 each; declared at function scope 886; the count declared before them 886 (all the same
// code: neither names, declaration order nor scope moves the slots).
// Round 470: unsigned raw decibel words in choice/target/datum records, all
// seven subsets 886 each; all with unsigned helper transport 886. Original
// records, helpers and body restored; entry zero and target/query/count homes remain.
// Round 494: short persistent target count with native long query/choice and
// bounded short existing-count subsets: 925/930/954/975/915/921/943/947. Two native-count forms
// recover 3327 bytes but regress; all original counter domains, helpers and body restored.
// Round 54 (m3 lane 1, fast): retail reads the query count straight from the out-parameter as a dword and keeps
// the choice count in ESI as a dword (the entry zero in ESI becomes the count; `cmp esi, 2`): the count read
// directly with a long choice count 927 (3297 bytes; aligned differing lines 700 -> 585), with the short choice
// count 919; on the long counts `s_loop_path_choice *choice = &choices[choice_count++]` with retail's store
// order (tag, source, decibels, cluster) 960 (our choice address becomes an induction variable; retail
// recomputes it from the count); the three 1.0f defaults as statements in retail's store order (inside, portal,
// outside; the chained assignment stores them reversed) 886, with the long counts 927. Array names (two full
// prefix orders) and declaration order leave the four query-array homes unchanged (retail: gains +0xec, indices
// +0x1f0, portals +0x2f0, clusters +0x3f0; ours portals, indices, clusters, gains).
// Round 446: native persistent/query/search scalar lexical homes, seven subsets
// and all with Boolean local roles 886 each. Original scalar names, body and helpers restored.
// Round 494: short persistent target count with native long query/choice and
// bounded short existing-count subsets: 925/930/954/975/915/921/943/947. Two native-count forms
// recover 3327 bytes but regress; all original counter domains, helpers and body restored.
// Round 153 (lane 4, fast): retail keeps the existing-record count in memory at 0xec right below the existing
// array (0xf0), one 0x104-byte object in the slot the query gains use earlier, and the target count at 0x88
// right below the targets (0x8c). Diagnostic (a grouping struct, not keepable): the existing list as
// {count, elements[64]} 875, every query array then in retail's slot and the count at 0xec; both lists 915
// (frame 0x4e4); targets only 918. Existing count declared before the array 886; used mask declared first
// 886; existing array and count declared at the top 886; append split into store and increment 886; target
// count declared before the targets 886. The same list as a named {count, indices[64]} type used directly
// (no references) 875 too; no existing type in src/ or include/ holds this list, so a new one would only
// move homes: lead only.
// AC477: Next-free choice/target/existing collection builders, subsets 1..7, then word
// completed choice count: 955/945/962/926/977/953/981/981. Original arrays, counts, scans,
// helpers and body restored; entry zero, target/query/count homes and choice carriers remain.
// DH round 290: sequential record-count, sound-index-list and outer-ordinal identities,
// seven nonempty subsets, then all with one inner-search ordinal: 887/886/887/886/887/886/887/887.
// Original separate workspaces, phase initializers, loop domains and complete body restored.
// AC485: intrinsic raw-decibel/linear bit transfers and exhaustive logarithmic producer,
// subsets 1..7, then common pin result: 884/916/916/866/864/903/903/936; exhaustive log result 866 kept.
// Bit captures/pin restored; entry zero and target/query/count homes remain.
// AC488: first-query positive index/tag/duplicate admission subsets 1/2/4/3/5/6/7,
// then capacity break in the bounded query: 866/866/866/924/866/866/924/924. Original graph and body restored;
// entry zero, target/primary/query-array homes and choice carriers remain.
// AC493: Dispatch-owned primary/target-count defaults and provider-filled query output,
// subsets 1/2/4/3/5/6/7 then conditional primary result: 963/937/915/924/923/951/915/915.
// All original defaults, counts, helpers and body restored; entry zero and query/count homes remain.
// Round 379: Actual audible admission/choice-muted default/exhaustive detail result, subsets
// 1/2/4/3/5/6/7, then complete audible index arms: 913/869/866/916/913/869/916/905. NOT kept: no
// exact match for added test-owned outputs. Original body and logarithmic producer retained; entry
// zero/query/count homes remain.
// N332: Actual integer/floating decibel views at choice transfer/attenuation/datum
// publication, subsets 1..7 then readonly completed target: 866/866/866/875/875/875/875/875.
// Native datum constants reach 3327 bytes
// but regress. All record types, helper stores and complete body restored.
// AC496: Native immutable choice/repair, fade-table and override receivers,
// subsets 1/2/4/3/5/6/7 then immutable BSP receiver: 866 each. All original
// types, helpers and body restored; entry zero and query/count homes remain.
// P285: Existing shared used-mask/runtime-word/fixed-word flag helpers, subsets 1..7,
// then complete helpers with CRT bit-vector initialization: 917/876/927/926/931/928/928/928.
// All original helpers, direct flag operations, counts and complete body restored.
// AC502: Shared pin macro at range/blend/active fade/active gain/inactive fade/inactive gain,
// then all body/all logarithmic clamps: 866/866/865/865/862/866/853/853. NOT kept:
// compound-only gain misses the native active-bound reload/lifetime. Original body/helpers restored.
// F351: Native 64-bit used-vector word/byte/wide storage 867/874/886;
// dword/word/byte/wide start after collection 880/866/871/886; word CRT zero 871.
// NOT kept: no gain with retail storage/frame evidence. Original mask, lifetimes and complete body restored.
// Lane 17 r37 (fast): the four query-array names prefixed to force an alphabetical order, and the target count renamed,
// leave every slot unchanged (diagnostic; names do not place these homes); query count read directly with a long choice
// count 942 (3297 bytes: the choice address becomes an induction pointer in ESI, retail recomputes it from the count in
// ESI); on that, `&choices[choice_count++]` 960, the pointer with the count incremented after the stores 952, the duplicate
// search as a loop with `break` 1001; the override target filled by index after `target_count++` 886 (3327 bytes).
// Retail keeps the target count in memory at +0x88 (re-read in the attenuation loop) and forms each new target and choice
// address from the incremented count. Body restored.
// M3 lane 4 r161 (fast): query count read directly with a long choice count and `&choices[choice_count++]`
// as a choice pointer 960 (3308 B; the pointer becomes an induction variable); with the count incremented
// first and the pointer from `choice_count - 1` 953; one function-scope fade-definition pointer for both
// loops 959 (retail reads the global again); the override's suppression gain hoisted out of its loop 962
// (retail calls it per target); the duplicate scan tested `!duplicate` first 917 (3327 B).
// P295: Late second-limiter bound with original/gain/fade/both/query/inactive/all macros,
// then the bound before listener publication: 866/866/865/865/866/866/870/870. NOT kept:
// one-point gain only; complete macro forms grow to 3333/3327. Original body/helpers restored.
// AC529: Existing count-before-array storage, with native choice/query count and target-list subsets:
// 856/937/912/935/938/920/938/933. NOT kept: unmatched local grouping; original records, counters, helpers and body restored.
// P326: Named smoothstep contributions/active gain difference/paired inactive fade
// differences, subsets 1..7, then all plus the choice blend difference: 866 each.
// Original grouping and observation sites preserved. NOT kept: no gain; original body restored.
// Round 63 (m3 lane 14, fast): the pin helper in place on its value (`if (lower > value) value = lower; else if (value > upper)
// value = upper;`) 949 (3353 B, aligned 503 -> 827), written value < lower first 949, the upper test first 948 (3357 B), through a
// result local 949, as a ternary with the upper test first 936 (3353 B). This function's clamps are retail's ternary form.
// F384: Actual override admission bool/byte/short/long at its phase boundary
// 866/866/866/866; entry-owned 959/959/949/980. NOT kept: one-use results
// do not match; early lifetimes grow to 3345-3361/3327. Original body restored;
// entry zero, target/query/count homes and choice carriers remain.
// F389: Actual floating linear-converter input at all three raw-field consumers,
// ordinary/forced existing conversion-helper masks 0..7, 875 each (3337/3327 bytes).
// NOT kept: all regress; original raw scalar contract, helpers and complete body restored.
// B435: Failure-first later pool collection/active-target/inactive-record admissions,
// seven subsets, then all with missing-handle search continuation: 866 each.
// Original complete body restored; native 0x4e0 frame, entry zero, target/primary/query
// homes and choice carriers remain. Existing logarithmic result producer retained.
// B439: Full-width query/choice counts, captured/direct bounds and four early
// choice-zero phases: 942/956/956/956/942/956/956/956 (3297/3327 bytes).
// Native scaled exponent part 877 (3339); existing shared conversion 1056 (3120).
// NOT kept: no native frame/home recovery at retail extent; full body/helpers restored.
// P330: Final existing detail-tag obsolete/matching results in bool/byte/short/long,
// eight forms 866 at 3329/3327 bytes. NOT kept: one-use comparison ownership does
// not match; original detail tail, helpers and complete body restored.
// P332: Initial cluster-admission bool/byte/short/long producers at the
// branch and before entry workspaces: eight 866 at 3329 bytes. NOT kept:
// no equality or gain; original body restored, entry zero and count/query homes remain.
// M386: Complete native-order four-buffer query record, full-width query/choice
// and count-before-existing-list subsets 0..7: 873/926/961/949/866/922/945/946.
// NOT kept: unmatched local grouping/domain graph; original arrays, counters and helpers restored.
// DH370: Original raw converter contracts with ordinary expansion, decibel/linear/
// logarithmic subsets 1/2/4/3/5/6/7, then all with forced pin: eight at 866.
// NOT kept: no exact expansion form; original declarations, helpers and full body
// restored. Entry zero, target/primary/query homes and exponent staging remain.
// Round 130 (m3 lane 7, fast): retail's own shape: long query and choice counts (`mov eax, [count]`, `cmp esi, 2`), the choice as a
// pointer from the post-incremented count (`inc esi; lea esi, [esi+esi*4]`), flags and tag in registers across the stores, bsp
// left as a stack argument, sounds hoisted ahead of the second loop. First loop written that way 960 (3308 B, aligned 703 -> 583),
// with the second phase 969 (3276 B, aligned 779). Singly: existing 0x13cb40 getter for the flag read 866 (same code), flags
// local 866, tag local 866, both 866, hoisted sounds 924 (3327 B), choice pointer 962 (3284 B), long query count 919 (aligned
// 584), long choice count 956 (3281 B), both 942 (3297 B, masked 288), with the pointer 960. With hoisted sounds: long query 881
// (3327 B), long choice 976, both 963, with flags and tag 949/881.
// M3 lane 16 r91 (fast; aligned unmatched in brackets, control 866 [703]): the choice cap as `if (choice_count == 2) break;`
// at the loop top 866 (same code); the first loop's three `continue`s as nested ifs 924 (3327 B, retail's entry: ESI zero
// register, first difference moves to the target-count home +0x17); the sound fields read through `bsp->sounds[index]` at
// each use 1005 (3381 B); nested ifs with long choice count and the query bound read from `count` 942 (3297 B) [577]; that
// with `&choices[choice_count++]` stored in retail's order (tag, source, decibels, cluster) 960 (3308 B) [801].
// Round 66 (m3 lane 14, fast): retail reloads the address-taken count at every use (`mov eax, [esp+0x10]` at each loop test and
// for `> 1`, no copy): count used directly with no query copy 919 (same as the long copy); with a long choice count 942 (3297 B);
// with the choice taken as `&choices[choice_count++]` 960 (3308 B; the cursor is strength-reduced into a hoisted pointer), with a
// short choice count 970 (3284 B); targets/count/primary declared primary, targets, count and count, primary, targets 866/866
// (same code). Retail's target count homes just above the choices (frame +0x78) and primary at +0x18; ours +0x14 and +0x24.
// AC552: Existing allocator private linkage/failure-first admission/ordinary inline, subsets
// 1/2/4/3/5/6/7: 866/864/866/864/866/864/864; allocated-or-NONE initializer 870.
// NOT kept: two-point best only; original allocator and whole body restored. Entry zero and native homes remain.
// DL270: Existing datum getter readonly-pool/pool-reference/datum-reference
// contracts, seven subsets then forced complete graph: eight 866s. Natural
// first-pool while scan 909 (3265 bytes). NOT kept: ties or shorter nonnative
// extent; original getter, all callers, both scans and complete body restored.
// M398: Complete choice/existing-index output defaults, aggregate/CRT pairs
// at phase/entry lifetimes: 923/987/921/958/971/979/962/979.
// NOT kept: all regress and grow; original arrays, helpers and complete body restored.
// M402: Native dword query/choice counts and duplicate-failure-first search,
// direct count/repeated flags/repeated tag subsets 0..7: 966/966/966/966/966/966/965/965.
// NOT kept: earlier entry mismatch and 3301/3327 extent; original counters/search/body restored.
// Lane 3 r230 (fast, base 866): the four query arrays renamed with a common prefix, and renamed so their names sort in
// retail's address order (gains, indices, portals, clusters), 866 both, byte-identical: names do not order these slots.
// The choices as a {short count, items[2]} list 1072 (3448 bytes); `inside` tested right after the query call 933 (the
// matched caller 0x18bb80 then differs on the reduced image); the second pool scan as a `for` like the first 933 (3375
// bytes). Re-measured listed groupings: targets as a {count, items[3]} list 940 (frame 0x4e4); the existing sounds as a
// {count, items[64]} list 856 (3329 bytes; round 153's 875 form, a new type that only moves homes, so not kept), with
// long query and choice counts on it 935 (3297 bytes).
// Round 165 (m3 lane 6, fast): on the listed nested-if first loop (924 at 3327 bytes: retail's ESI zero register):
// `s_loop_path_choice *choice = &choices[choice_count++]` with every store through it 966 (3268 bytes); the query count
// used directly as the bound 928; the duplicate search as a `for` with `duplicate = true; break;` 953 (3287 bytes); the
// 1.0f defaults as three statements 924 (same code); diagnostic only, the existing list grouped with its count in one
// object 918 (masked 528). Names and declaration order of the four query arrays re-measured 866 (same code: listed).
// On this body: the choice distance's ternary as if/else 865 (3333 bytes; on the nested-if loop 919); with it, the
// detail tag as `long detail = NONE; if (primary != NONE) detail = ...;` 863 (3332 bytes; three points, under the
// keep bar, restored: a lead). On that 863 form: the second scan's ternaries as if/else 941 (3349 bytes); `muted` as one
// value expression 880; the gain choice through a named near gain 863 (same code); `audible` cleared then set by an
// `if` 904; the fraction's outer ternary as if/else 863 (same code); the override gain computed once above its loop 980
// (3396 bytes); the final listener test nested 863 (same code); the fade time named with an `if` in the fade scan 864
// (3334 bytes, aligned 1101 -> 897: the frame shifts by one slot), in the target loop 889 (the listed shared step),
// both 891.
// M3 lane 9 r105 (fast; "masked" = aligned count with registers and stack offsets ignored, control 866 masked 503):
// re-measured the query count short / long / read directly x the choice count short / long, 866-956 as listed
// (masked 495-503). New: `bool inside = clusters[0] == cluster;` 866 (same code); the fade table read from the
// global at each use in the third loop only 924 (3327 bytes, masked 549: a mix, diagnostic), in both loops 929
// (3305 B, 528); `inside` computed right after the query 933 (512); the four choice stores in retail's order (tag,
// source, decibels, cluster) with the indexed choice 866 (masked 502); the portal distance as an if/else 865 (3333 B,
// masked 493); on that: the second loop's match test through a named `other` sound pointer under nested ifs 947
// (3297 B, masked 536); the store order with the if/else distance 865 (492); `muted = !g_509420` 866 (same code);
// the 1.0f chain reversed so it stores inside, portal, outside 866 (same code); that chain with the store order and
// the if/else distance 865 (492); on the body below: the reversed chain with the store order 866 (502); the second
// loop's test as nested ifs 866 (same code); `muted` stored before the three products in its arm 865 (masked 501);
// `if (choice_count && inside)` for the primary 866 (505); the source range read at each use 908 (504); `target->audible
// = !i && ...` 866 (same code); the flag-2 portal override before the flag-4 outside one 866 (502); the duplicate
// test as `sound->tag == choices[j].tag` 866 (504); the tag tested through `bsp->sounds[index]` before the sound
// pointer 940 (3327 B, masked 580); `muted = false` stored ahead of the flag-8 test instead of an else 869 (509).
// Retail's gains array shares +0xec with the later existing list and its count (stack packing), so the
// four query-array homes follow lifetimes and use weights, not names.
// Lane 4 r186 (fast with 0x18bb80/0x18d730; aligned/masked lines in brackets, control 866 [703/537]): the portal read once into a two-use
// local 866 (three lines move); the fade scan's silent flag set through `sound` 876 (3311 B); the listener's detail sound through one
// `current` pointer 872 (3333 B); the target loop's `existing[j]` in a three-use local 870 at retail's length (3327 B) [710/404: the
// closest shape so far]; that with the first loop's stores through `&choices[choice_count++]` 970 (3272 B) [706/396]; the listener slot
// read at each use 874 (3335 B). Same code: the target loop's `delta` folded into the pin call.
// Round 155 (m3 lane 8, fast; masked = register-masked aligned count, 305 at 866): retail's two pool scans are record-pool
// iterator walks (the found path computes the datum, then `(salt << 16) | index`, then saves the index; the not-found path
// is threaded straight to the exit and each body is placed remotely). Re-measured on this base through the existing
// data_iterator_next_inlined (round 224's idea): the fade scan 877 (3309 B, masked 296: retail's threaded exit into the
// tail), the first scan 893 (3281 B, masked 293), both 910 (3264 B, masked 287). `loop_path_start` without
// `__forceinline`, plain or `inline`, 866 each (same code: LTCG still inlines it and still folds `flags = 0; flags |=
// 0x100`, where retail stores the word and then ors byte +5). Retail's g_44a0b4 sits in .rdata (a const global) and is
// read from memory 14 times, into xmm4 again after pointer stores; ours (a plain `real` in unknown_2197f0.cpp) stays in
// xmm5 for the whole function. Diagnostic: read through its address in this file 938 (3405 B, masked 318), reverted.
// Lead: the iterator walk (both scans, masked 287) is 63 bytes short, about retail's nine extra 8-byte xmm4 reloads of
// g_44a0b4 (5 reads here against 14). They need g_44a0b4 const, and its declaration in src/sound_portal_paths.cpp sits
// in the held sort_4byte change's files.
// m3 lane 15 r72 (fast with 0x18bb80): re-measured the query count read directly with a long choice count 942 (3297 bytes):
// the choice address is strength-reduced into a pointer stepped by 0x28 ahead of the loop (`lea esi, [esp + 0x44]`) with
// the counts in memory, where retail keeps the choice count in ESI, the query index in EDI, and forms each choice address
// from the incremented count. The stacked second score line is merged. No new form was run: each remaining axis is listed or
// ruled out. Counter widths and domains (query, choice, target, existing, ordinals: short/long/byte/word/unsigned) 866-1025;
// the query count copied or read directly 919/942; the choice address (indexed, post-increment pointer, count-first) is
// strength-reduced on any long count (953-969); loop shapes (continue or nested ifs, cap test placement, duplicate-search
// forms) 866-1001; store orders and the 1.0f defaults (same code); array names, order and scope (same code: homes follow
// lifetimes); helper routes for the pin/log/linear conversions and getters; grouping a count with its array would only move
// homes (an aggregate made up to steer), so it is not a candidate.
// MiniMax B (11-13): no new form, no lower score (866): retail keeps the entry zero in esi and the constant g_44a0b4 in xmm4 across the two scans, ours keeps the zero in ebp and the constant in xmm5; g_44a0b4 has to be a const global and its declaration is in src/sound_portal_paths.cpp, outside this file.
// MiniMax A (11-13): no new form, no lower score (866): the first difference is still the stack ingress and the capacity switch, which retail expands as a table and this link keeps as a call; the two pool scans and the register homes that follow them depend on that choice.
// M3 lane 16 r114 (fast with the file, 0x2197b0's file, 0x18d730 and 0x18dc90; control 866, aligned 1116 lines): retail's frame
// keeps each count directly ahead of its array (choice count +0x34, choices +0x38; target count +0x88, targets +0x8c; existing
// count +0xec, existing +0xf0), loads, increments and stores the count at each add, and forms the new element's address from the
// incremented count: three counted lists (count, then elements), not separate locals. Retail also reads 0x44a0b4 fourteen times
// (ten movss, four fld) and reloads it after stores through the pool's pointers: the read count of a global whose address is taken,
// which the pin helper gives naturally when its bounds are `real const &`. Measured, not kept (the positional score rises while the
// bodies are different lengths): the pin with const-reference bounds 922 (3401 bytes, aligned 1007), with a const-reference value
// only 866 (same code); a counted-list template for choices and targets with `&list.elements[list.count++]` 933 (3301 bytes); with
// `list.count++; &list.elements[list.count - 1]` (retail's add: inc, store, lea from the new count) and the target count stored
// ahead of `primary` 937 (3272 bytes, aligned 1076: retail's prologue and first-loop shape); that with the reference pin 907 (3344
// bytes, aligned 950); with the existing list counted too 942 (3376 bytes, aligned 993: retail's array order on the stack, every
// home 8 bytes high because two more conversion temporaries are live); then the 1.0f stores as three statements, `definitions`
// read inside the target loop, `distance` and `portal` in two-use locals, the target stores tag, decibels, gain, audible, cluster,
// priority, source 955 (3392 bytes, aligned 970; the target loop then agrees line for line but for homes); the query count variable
// reused as that loop's bound (retail stores the choice count to +0x10 and reads it back each pass) same code; an `add()` member
// 948 (kept out of line even when forced). Diagnostics: 0x44a0b4 as an `extern const real` under a scratch name 866 (same code, 5
// reads), a file-local constant 866, a scratch global with its address stored 938 (3405 bytes, 14 reads). build/r114/lead-18ae80.patch
// holds the 955 body; next: the two extra temporaries (frame 0x4e8 against 0x4e0), then the first loop's registers.
// Round 103 (m3 lane 10, fast with 0x18bb80 matched): the first loop with the count read directly, a long choice count, nested
// ifs and `choice_count++; choice = &choices[choice_count - 1];` storing tag, source, decibels, cluster through it 952 (3284 bytes:
// the choice address is still strength-reduced into a pointer stepped by 0x28 with the count in memory, where retail keeps the
// count in ESI and forms each address from it); the used bits cleared by memset 866 (same code); the range test as `fabs(range)`
// 907 (the negated form is retail's); the choice-to-target loop storing through `targets[target_count]` with the increment last
// 924 (3327 bytes); the primary source set ahead of the choice-to-target loop 940. All restored.
// T106: Strict open near-zero intervals at range/paired fade times/completion gain,
// seven families then continuing-output-first completion: 880/894/962/904/886/885/955/955.
// NOT kept: native absolute-value shape and byte equality unrecovered; every form
// lengthens the body. Original predicates, helpers and complete body restored.
// M3 lane 16 r118 (fast with 0x18bb80 and the 0x188f90/0x18a5a0 family, control 866): the override target stored tag, decibels,
// then the 1.0f gain 900 (3297 B); the decibel floor as the literal -64.0f in the three helpers 866 (identical code); the matched-sound
// overrides under `if (sound->flags & 4 || sound->flags & 2)` with one other-sound pointer 906 (retail's block at 0x18b18d in shape,
// `and eax, 4; jne; test cl, 2; je`, but a test repeated inside its guard: lead only); loop_path_start's allocation through the existing
// looping_sound_new_attached(tag, NONE, NONE, 0) 909 (3357 B: inlined, and both start sites become retail's exact `mov word [ecx+4], dx;
// or byte [ecx+5], 1` sequence, where the hand copy folds the two flag writes); with the start's second half through one datum pointer
// (0x18a5a0's own shape) 886 fast and plain (3337 B). Lead: loop_path_start is 0x18a5a0 over 0x188f90 (0x18a5a0 sits under
// auto_inline(off)); loop_path_logarithmic/linear are 0x2197f0/0x2195f0 (/Ob1, called out of line).
// P491: Float exponential/logarithmic/absolute-value API families, seven subsets then
// complete standard overloads: 866/866/866/866/866/866/866/866. NOT kept: no exact native math/entry/home repair;
// original APIs, logarithmic result producer, helpers and complete body restored.
// P493: Shared fade-step conditional/branch/divisor/result producers, ordinary
// then forced inline: 890/916/893/916/890/916/893/916. NOT kept: all regress; native
// duration reloads, entry zero and target/query/count homes remain. The new
// producer at both fade sites and all complete executable edits are restored.
// m3 lane 4 r199 (fast with 0x18bb80, 0x18d730; masked = register-masked aligned count, control 866, masked 549). Same three
// call targets as retail. The entry zero (ESI in retail) is the first pass's choice count, which retail keeps in ESI and
// stores back at each add (`inc esi; mov [F+0x24], esi; lea esi, [esi + esi*4]; lea esi, [esp + esi*8 + 0x10]`): lane 16
// r114's counted lists (listed 933-955). The 14 g_44a0b4 reloads need an address-taken global (listed 922/938; const alone
// keeps 5 reads), and a const g_44a0b4 would need its `extern` in src/sound_portal_paths.cpp (a held file) changed too,
// as MSVC mangles const into the name. New (the PIN macro, whose re-evaluated argument matched 0x1e9ce0 this round): the
// existing PIN_126660 at the six pin sites 853 (3327 B, masked 559: a length-term drop; at the target loop retail loads
// the step once into XMM3 where the macro re-reads it, so not kept), at the fraction and blend sites only 866 (other
// code), at the four step sites only 856 (masked 567); inside loop_path_logarithmic as well (same code), all eight 853
// (p1's code); the target loop's sound through loop_path_get at each use 909 (3361 B); the choice-to-target loop through
// `choices[i]` at each use 886 (3346 B); the pin helper written `value < lower` first (same code); lane 16 r91's nested-if
// first loop with the macro at every site 928 (3305 B, retail's ESI entry zero).
// Round 247 (m3 lane 3, fast with 0x18bb80): the fade scan as a `for` from index 0 like the first scan 933; the first scan as
// the fade scan's `while ((i = next(pool, i + 1)) != NONE)` 909; the listener's detail slot through a `long *slot` 866
// (same code); the existing list's store and increment as two statements 866; `fraction * fraction` named and used twice
// in the blend 866. Re-measured: the fade scan's silent flag through `sound` 876, `choice_count && inside` 866 (listed).
// M3 lane 1 r109 (fast with 0x18bb80 and 0x18d730, confirmed plain; control 866). Kept, 866 -> 858 (3328 B), three forms
// with retail evidence: the portal distance as an if/else with the store in each arm (retail stores xmm0 in both arms,
// 0x18b037/0x18b044); the detail tag defaulted to NONE and loaded under `if (primary != NONE)` (retail's `or ebp, -1`
// ahead of the primary test, 0x18b8b9); the target loop's existing entry in a named three-use local (retail loads
// existing[j] once into ESI, 0x18b550). Measured: the first two without the third 860; the detail form alone 864; the
// decibel helper as a single-exit result on the kept form 881 (3303 B; retail moves each constant into a register, then
// stores once). Left: the entry zero (ours EBP, retail ESI = the choice count), the query/choice counts (retail dword,
// count in ESI), the choice address (retail forms it from the count after the increment), the target loop's audible
// flag (retail two byte RMWs with the `or` arm first, ours one merged word RMW), and the pool scans' block layout.
// On the kept 858 form (fast): the choice count as a long 965 (3268 B); the audible update with the `or` arm first
// (`if (!target->audible)`) 858 (still one merged word RMW); the query count used directly at its three uses 913; the
// fade time named once at both step sites 884 (3330 B); the decibel helper as a single-exit result 881 (above).
// M3 lane 15 r92 (fast, control 846): the clusters array renamed (diagnostic: names do not move the array homes) 846
// (same code); the query count read directly with a long choice count 965 (3264 B: the prologue's ESI zero and the
// indices/clusters/portals homes become retail's +0x1f0/+0x3f0/+0x2f0, the count moves to +0x14 and the gains to
// +0xf0); that with each choice filled through `&choices[choice_count++]` 972 (3287 B); the same pointer with the short
// counts 967 (3275 B); the target count declared above the targets array 846 (same code).
// P557: Bounded accepted-choice cap <2/<=1 with short/long query and choice domains:
// 846/919/964/965/846/919/964/965. NOT kept: no equality or native entry/count/query-home repair;
// original counters, equality cap, helpers and complete body restored.
// P559: Declared sound/choice level vectors, paired storage and existing whole-copy/scale/default producers:
// 846/846/846/938/916/850/925/868. NOT kept: unmatched record/producer shape; native entry zero/query/count
// homes unresolved; original records, helpers and complete body restored.
// P561: Original negative duplicate-search flag in char/signed-char/byte/short/word/int/long/dword:
// 846/846/846/915/915/846/846/846 at 3327/3327 bytes. NOT kept: no native entry zero/count/query
// residence or exact bytes; original bool flag, helpers and complete executable body restored.
// P582: Original-site scalar memcpy at completed query count/paired query indices/existing
// candidate, seven subsets, then complete scalar memmove: 846/846/846/846/846/846/846/1144. NOT kept: no exact native entry-zero,
// count/query/primary-home recovery; original scalar producers, helpers and complete body restored.
// P585: Immutable existing range/fraction/blend/current/delta/active gain/inactive step,
// then the complete scalar graph: eight 846 at 3327/3327. NOT kept: no entry-zero,
// count/primary/query-home change; original scalar declarations and entire body restored.
// P588: Fixed bindings of original BSP/choice-sound/repair-sound/fade-table/
// choice/target/override/pool receivers: eight 846 at 3327/3327 bytes. NOT kept:
// no native ESI entry-zero or count/query/primary-home recovery; original body restored.
// P590: Original incoming BSP/listener/point/cluster/override/elapsed fixed bindings,
// complete input binding graph and six parameter role names: eight 846 at 3327/3327.
// NOT kept: no exact ESI-zero/count/query/primary-home recovery; original body restored.
// P592: Completed count before conversion/override/existing append, subsets 1/2/4/3/5/6/7,
// then full-width query/choice on the complete append graph: 926/871/860/929/914/880/917/947. NOT kept:
// no exact native entry-zero/count/query-home recovery; original body and helpers restored.
// M3 lane 3 r255 (fast, control 846; aligned/register-masked lines 640/527): the listener tail with an early return
// when the slot's sound already has the detail tag 846 (same code); the second loop's matched sound through a pointer
// formed after the distance call 929 (3305 B); both fade times through a by-reference inline fade-time helper 846 (same
// code); the definition table read inside the choice-to-target loop 927 (3309 B); on this base, the allocation through
// the existing looping_sound_new_attached(tag, NONE, NONE, 0) 896 (3274 B). Diagnostic, reverted at once: 0x14b240
// storing into its owner (its call then clobbers the bsp) 928, so retail's re-read of the sound table after that call
// is not a callee summary. Nothing in retail takes 0x44a0b4's address (no immediate, no data pointer); the matched
// 0x2195f0/0x2197f0 read it for a -64.0f literal, so its 14 reads are reloads of a literal, not an aliasing effect.
// M3 lane 1 r114 (fast with 0x18bb80): retail's matched-sound overrides read the matched sound's address once after the
// distance call (`mov ebp, [ebx+0xd8]` reloaded, one `imul`), because the choice count holds ESI and no callee-saved
// register is left for the sounds base; ours keeps the base in EBP across 0x14b240. One `other` pointer to the matched
// sound taken after the distance call and used by both overrides 929 (3305 B); a per-target pointer to the fade
// definition used for both fade-time reads 885; long counts with `&choices[choice_count++]` and that `other` pointer
// 981 (3255 B; long counts alone re-measured 965 at 3264 B); the inside/outside level named before the gain sum 846
// (same code); that with the portal named too 905 (3337 B). g_44a0b4 should be a const global in .rdata (retail reads it
// from memory 14 times), but its other declaration is in a held file.
// M3 lane 9 r133 (fast with 0x18bb80, which stays matched; control 846): redundant guards that repeat a loop's own test,
// meant to move callee-saved homes without code: `if (0 < query_count)` around the first loop 857, `if (0 < choice_count)`
// around the choice-to-target loop 909 (3328 B), `if (0 < target_count)` around the target loop 850, `if (0 < existing_count)`
// around the existing search 850; the first loop's new choice filled through `s_loop_path_choice &choice =
// choices[choice_count]` with the increment last 925 (3288 B: the reference becomes a strength-reduced pointer, as the listed
// pointer forms). Body unchanged.
// The 0x4e0 frame agrees. Entry zero and the query/choice/target stack homes still differ.
// count as for-loop ordinal 914; count as while-loop bound 913; per-target ordinal publication 930; completed
// choice count 951;
// target cursor 961; choice cursor 920; branch-produced ordinal 956; branch-produced completed count 939.
// NOT kept: all eight target-count forms regress against 846. The two retail-length variants retain the entry
// zero-register difference.
// Entry zero stays in EBP in the usual form, with the choice, target and query homes displaced.
// Complete source/default, default-first, initialized-default and common-predicate gain staging,
// published before scaling 939/939/936/932 and after scaling 984/984/984/933.
// NOT kept: all regress. The predicate with publication after scaling keeps 3327 bytes but changes the first load.
// F408: Shared query-gain and existing-index buffer 846; full-width query 919, choice 967, both 968.
// With the count also shared: 848/919/970/957 in the same order.
// NOT kept: full-width choices recover the entry ESI zero but shorten the body and raise the score.
// The target-count, primary and query-array homes remain.
// B460: Completed matching-sound search with reloaded index/carried index/while ordinal/pointer range
// 918/931/918/921, or with one first-choice tag for each scan 918/931/918/921.
// Sound table held through the scan and matched row reacquired after the distance call,
// with a reloaded or carried index 952/936. Entry zero and target/query/count homes remain.
// Original body restored.
// F417: Shared gain after tag 900; two-use computed gain 851; target gain readback 900;
// tag and decibels before shared gain 900; target entry before range 866; local gain with target-first
// publication 852; named endpoint before shared gain 900; allocation before choice gain 900.
// NOT kept: the entry zero and query array homes remain and the scores regress. Original body restored.
// AC571: Full producer count in the first scan or in repair 915/856. Capacity checked on acceptance,
// short/full-width count, 950/965. Count advanced before record stores and capacity checked afterward 964/984.
// Primary set during first inside conversion or first target append 940/956. NOT kept: all regress.
// The full-width acceptance check recovers ESI at entry but shortens to 3232 bytes and keeps the count-home differences.
// Entry zero chains for target/choice, target/query, all three, or target/existing counts
// 859/859/858/868. Choice and ordinal after the query or with its output before the call
// 847/846. Existing count and bitmap chained before the scan or with target count at
// entry 847/939. EBP remains the entry zero and the count and array homes differ.
// Round 623: accepted-range cursor throughout, ordinal duplicate scan, ordinal conversion and
// advance-before-fill 958/989/947/967 with the short query count, 956/958/948/966 with the full
// query count. NOT kept: the ordinal duplicate scans put zero in ESI but keep other count and query
// homes and lengthen the body.
// Round 625: first query cursor over clusters/gains/portals with short count 988/987/945
// (index cursor recheck 988); indices/clusters/gains/portals with long count 939/939/938/940.
// Attenuation sampled before the indexed walk with short/long count 847/919.
// NOT kept: portal cursors recover ESI zero at +0xf but grow the body and retain displaced
// count and array homes. Other cursor variants also move the frame away from 0x4e0.
// First source retained from acceptance, record completion, collection end or inside selection:
// 943/937/920/952. The same forms with full query count: 945/954/879/945. NOT kept: even the
// 3327-byte form raises the score, and the entry zero and stack homes still differ.
// Round 628: dword choice count through construction/repair, then short for later use 947/952.
// Short construction and long count at repair/conversion 912/893. Full query bound in construction
// with a short completed count 961, or in repair with a short conversion count 890.
// Typed portal indexing 846, with the first two choice-count splits 947/952.
// The dword construction forms recover the ESI zero but shorten the body and raise the score.
// shared sound lookup in first query and primary repair 846; shared sound lookup in query and neighbor
// repair 846; shared sound lookup through all BSP reads 846; shared sound reference through all BSP reads
// 846; ordinary inline sound lookup through all BSP reads 846; shared sound lookup with full query count
// 919; shared sound lookup with full choice count 964; shared sound reference with full query and choice
// counts 965. NOT kept: the shared sound lookups tie at the original width. With a full-width choice count,
// the entry zero and three query-array homes agree with retail, but the target-count and primary homes still
// differ and the extent falls to 3264 bytes. The opening executable source is restored.
// M3 lane 13 r110 (fast with 0x18bb80, which matched in each; control 846, aligned 1004): the literal -64.0f in place
// of the global in both decibel helpers 846 (same code); with the linear helper pinning the long bit pattern through
// an if/else result (0x2195f0's shape) 867 (3309 B, aligned 665); every helper in the shape of 0x2195f0/0x2197f0 873
// (3309 B); only the logarithmic helper in 0x2197f0's shape 848; the fraction's test as `fabs(0.0f - range)` 846 and
// its ternary as an if/else 846 (both the same code). Lead: retail treats 0x14b240 as a call that may write memory
// (0x18d730's note; retail reloads the sounds base after it here); with that callee form this body is 911, so a
// rework of this function belongs with build/r110/held-0x18dc90.patch.
// Definition bitfield gates: custom levels/scale/both 888/919/914,
// original-source repair/neighbor level/both 913/846/913. All definition bits
// 938; one initial flag snapshot with live repair bits 910. Entry zero,
// query/count homes and the accepted-choice register remain.
// Full-width choice count before target storage, before the cluster gate, at cluster-arm entry,
// or after the query output clear: 979/979/964/963. With the full query result: 979/979/965/965.
// NOT kept: ESI becomes the entry zero, but target count and primary remain displaced and the extent drops to 3264 bytes.
// M3 lane 5 r200 (fast with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846, frame-blind aligned 282 of 941/928
// lines with registers and stack offsets masked): long query and choice counts, `&choices[choice_count++]` in retail's store
// order with the 1.0f defaults as statements, and the first pool scan in the fade scan's while form with the salted index
// named before its test 1020 (3231 B, fb 277); with loop_path_start allocating through looping_sound_new_attached(tag, NONE,
// NONE, 0) and 0x18a5a0's second half 1000 (3238 B, fb 251: the four query arrays take retail's order, frame 0x4dc); plus
// the choice/target/existing lists as {count, items} records 971 (3250 B, fb 238: the choice cursor is no longer
// strength-reduced, but the zero is EDI and frame 0x4e8); without the existing record 984 (0x4e4), without the target
// record 978; the indexed choice stores on that base 1013. Lead: the override's `+=` through the shared decibel value type
// (include/unknown_21e230.h) gives retail's `movss xmm0, [eax]; mov [slot], edx; addss xmm0, [slot]` (984, fb 236, cast
// diagnostic): retail's integer decibel constants and slot-copied right operands are that type's signature, so the
// decibel fields here may be that type.
// M3 lane 12 r145 (fast with 0x18bb80 and 0x18ab70, both MATCH): retail's override loop re-reads the target count from its
// home each pass and the choice count is stored to its home after each increment with `&choices[count]` recomputed from it.
// The override add through the shared decibel value type 846 (same code), with the gain as such a local built from its bits
// 846 (same code); long query/choice counts with the query count read directly and each choice through
// `&choices[choice_count++]` 972 (3287 B: the pointer becomes an induction variable), that with the stores in retail's order
// (tag, source, decibels, cluster) and the three 1.0f defaults as statements 972; on main's body the four stores in retail's
// order 846 (code changes, score ties).
// M3 lane 7 r187 (fast with 0x18bb80 and 0x18ab70, both MATCH; control 846, difflib-aligned 1004). Reading: retail forms the
// choice as `&choices[count]` from the incremented count (`inc esi; mov [esp+0x34], esi; lea esi, [esi+esi*4]; lea esi,
// [esp+esi*8+0x10]`), stores tag, source, decibels, cluster through it, and reloads the count into ESI after the distance
// call; the count is never an induction pointer. Tried: long query and choice counts with `choice = &choices[choice_count++]`
// up front, stores in retail's order, the 1.0f defaults as three statements 972 (3287 B; the pointer is strength-reduced
// into [esp+0x18]); the same with the pointer formed from the count and `choice_count++` after the distance 966 (3264 B,
// ESI is then the entry zero as retail), that with the loops bounded by `count` directly 966 (same code); that with a
// short choice count 938 (3280 B, aligned 986); with a short query count 965 (3264 B).
// M3 lane 10 r126 (fast with 0x18bb80, MATCH throughout; control 846, aligned 1004): g_44a0b4 as `real const` at its
// definition and both extern lines 846 (same code) and it loses matched 0x2197b0 (the read folds to an immediate, 15)
// and raises 0x18d730/0x18dc90 287/315 -> 400/452; re-measured lane 15 r92's long counts 965, with
// `&choices[choice_count++]` 972, the pointer alone 967 (all as listed); new: the short count incremented first and
// each choice filled through `&choices[choice_count - 1]` 965 (3271 B, aligned 1047).
// Accepted ordinal captured at increment, after the header, or from the incremented count;
// post-increment choice reference; full-width choice count with captured ordinal; full-width counts
// with header increment; target count as conversion ordinal; target count published after conversion: 932/932/950/967/954/941/914/951.
// NOT kept: The entry zero, accepted count register and the separate count and buffer homes remain displaced.
// Inside from an accepted choice 927, or from a nonempty query 920;
// first-choice reference through repair 913; matching neighbor through both repair stores 948;
// shared neighbor gain 965; one post-distance repair-flags read 846;
// primary published during conversion 953; shared neighbor record and gain 961.
// NOT kept: The ESI count and the target, primary and query-array homes remain different.
// M3 lane 12 r152 (fast with 0x18bb80/0x18ab70; control 846): the detail tag as a ternary initializer 845 (one point, not
// kept); `bool inside` computed right after the query count 927; the override's logarithmic gain computed once ahead of
// its loop 959 (3380 B); the pool global read at the function top 966 (3355 B); `primary` declared ahead of the target
// count 846 (same code).
// M3 lane 8 r201 (fast with 0x18bb80, 0x188f90, 0x18a5a0, 0x2195f0, 0x2197b0, 0x2197f0, all MATCH each time; control 846,
// difflib-aligned 1004, register-masked 916, register- and frame-masked 473 = "fb" below). The kept body is a positional
// optimum at retail's length; every form with retail evidence changes the length, so the score rises while fb falls.
// New readings of retail's datum-flag code: the audible update is two byte operations (`or byte [eax+4], 0x80` under
// `!audible`, else `and byte [eax+4], 0x7f`) where ours merges one word load, select and store; the first scan clears
// 0x200 with a word AND against 0xfdff hoisted into EBP where ours narrows to `and byte [eax+5], 0xfd`; each start site
// stores a zero word and then ors byte +5 with 1. Tried on main's body: both masks cast to the field's width 846 (same
// code); the datum flags as a bit-field view of the word with the 0x200 clear and the audible update as bit writes 846
// (same code). Compile-only probes of the 0x200 clear, all `and byte [eax+5], 0xfd`: `(word)~0x200`, `& 0xfdff`,
// `(word)0xfdff`, `0xfdffu`, through a short view, `(word)(flags & ~(1 << 9))`, `~(word)0x200`, a mask local declared
// outside the loop, a short field. Probes of the audible update: an inline setter taking the datum and a bool, either
// sense, a ternary, two ifs, `== false` (all the merged word form); byte-wise access (a merged byte form); through
// `word *flags = &sound->flags;` as matched 0x18a720 writes its flag (`if (!target->audible) *flags |= 0x80; else *flags
// &= ~0x80;`) gives retail's two byte operations, 3 instructions shorter. The start's `flags = 0;` followed by an or of
// 1 into the word's second byte gives retail's `mov word [ecx+4], reg; or byte [ecx+5], 1` (as does the existing
// looping_sound_new_attached, lane 16 r118).
// Composite, built up one form at a time (score / bytes / fb): long counts with each new element addressed from the
// incremented count 969 / 3259 / 463; plus the first pool scan through the existing data_iterator_next_inlined 969 /
// 3235 / 397; plus the fade scan through it 995 / 3224 / 302; counted lists alone (lane 16 r114's template) 919 / 3287
// / 419; lists and both iterator scans 1013 / 3192 / 277; plus the pin helper's bounds as `real const &` (the -64.0
// global is then read 14 times as in retail) 935 / 3268 / 270; plus the audible update through the flags pointer 949 /
// 3254 / 265; plus the six clamps through the pin helper 942 / 3253 / 264; plus the start through
// looping_sound_new_attached(tag, NONE, NONE, 0) with 0x18a5a0's second half (no pin helper) 930 / 3275 / 208; plus the
// matched-sound overrides under one `flags & 4 || flags & 2` test with one other-sound pointer 932 / 3270 / 238; all of
// these 913 / 3290 / 196, without the helper clamps 908 / 3294 / 191; plus lane 16 r114's target loop (the count copied
// to the query count, definitions read inside, distance and portal named, the stores tag, decibels, gain, audible,
// cluster, priority, source) 908 / 3290 / 185. Lead: build/r201/lead-0x18ae80.patch (the 185 form; 37 bytes and 16
// instructions short of retail, frame 0x4e8 against 0x4e0, 130 aligned hunks left: the first loop's sound pointer and
// flag loads, the fraction clamp's order, the step loaded once per target, the 0xfdff word AND). Not kept: every step
// raises the score.
// Nest valid index, valid tag, unique choice, or tag and uniqueness 846/846/846/846. Full-width accepted
// count with these guards 964/964/964/964. NOT kept: the short forms tie. The full-width forms recover the
// ESI zero but shorten the body and raise the score. The target-count and query-buffer homes still differ.
// M3 lane 11 r133 (fast with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846, difflib-aligned 1004, frame-blind 473;
// body unchanged). On lane 8 r201's composite lead (counted lists, both scans through data_iterator_next_inlined, the pin
// with `real const &` bounds, the start through looping_sound_new_attached; re-measured 908 at 3290 B, aligned 895, frame-blind
// 185): the decibel helper as a single-exit result 924 (3265 B, aligned 382, frame-blind 168); that with the exponent written
// `(bits * 0.05f) * 2.3025851f` (retail's two fmul; without the parentheses the two constants fold into one) 899 (3291 B,
// frame-blind 157); that with the linear helper in matched 0x2195f0's own shape (a pin taking the long bits and returning a
// result local, then a named `scaled` product) 879 (3291 B, aligned 305, frame-blind 155): the frame is then retail's 0x4e0
// with every local on retail's home, because the pinned bits share one slot with the helper's argument. That is the lead
// saved as build/r133/lead-0x18ae80.patch. On it: a named tag local in the first loop 883, a named flags local 879 (one line
// worse aligned), both 879; the sound through an inline lookup helper 879 (same code); the duplicate flag set under an
// `if` 924; the existing list appended with `elements[count++]` (retail's `mov eax, edx; inc edx`) 880 (aligned 304); the
// allocation back through record_pool_allocate(pool) 909 (3262 B); the datum getter reading the pool global 885. On main's
// body: the single-exit decibel helper with the unfolded exponent 853 (3327 B), the unfolded exponent alone 856 (3338 B).
// Diagnostic, restored: the floor global defined in an existing file built without link-time code generation 846 (same code,
// 5 reads: that does not make stores kill it). Left on the lead (36 bytes short): the first loop gives the callee-saved
// registers to the query index and the tag where retail gives them to the index and the sound pointer (retail forms the
// pointer with `lea ebp, [ecx + eax]` and keeps the tag in ECX); retail holds the pool in EDI from the first scan to the end
// and copies it to EDX for each allocation, so EBP takes the target pointer and EBX a hoisted NONE for the whole target
// loop (`cmp esi, ebx`, `mov word ptr [ecx + 6], bx`), where ours keeps the pool in EDX across the allocation (retail's
// other callers of 0x16b840 do read EDX after it, so that is this function's allocation, not the callee's summary), and so
// has no register for NONE and hoists 0x100 instead; retail hoists 0xfdff into EBP for the first scan's word `and` and loads
// the type byte and the sign-extended source before testing them; retail reloads the sounds base after each 0x14b240 call
// (lane 13 r110's reading); retail's used-bit zeros come from one zeroed register with the existing count's zero as an
// immediate between them.
// MiniMax E (11-20): no new form, no lower score (846): retail's head keeps the entry zero in EBP and gives the target count the home at +0x24 and the primary the home at +0x34, while this build zeroes ESI and puts the count at +0x88 and the primary at +0x28, so the two locals' homes are exchanged; the decibel constant is a writable global in another file, so its fourteen loads carry a different address than retail's read-only constant.
// MiniMax B (11-20): no new form, no lower score (846): the entry zero is still EBP where retail uses ESI, the query
// count is still read as a word where retail reads a dword, and the target count and primary still have other homes;
// the permuter's best form is 842, under the 8-point bar. The decibel constant g_44a0b4 is a writable global in
// src/unknown_2197f0.cpp, so its 14 loads carry a different address than retail's .rdata constant.
// M3 lane 2 r122 (fast with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846; body unchanged). Lane 11 r133's lead
// (build/r133/lead-0x18ae80.patch in the m3-lane11 worktree) still applies: 879 at 3291 B, difflib-aligned 305 against the
// body's 1004, register- and frame-masked 157 against 476. On it, for the first loop's roles (retail forms the sound with `lea
// ebp, [ecx + eax]` and reads the tag through it into ECX; the lead loads the tag into EDI with the indexed address and leaves
// the sound in EAX): a named tag 883; the tag declared ahead of the sound 883; a named flags word read ahead of the count's
// increment 879 (masked 160); the duplicate scan through a walking element pointer 883; through a file-local inline search
// taking the list and the tag 879 (same code); the tag test ahead of the sound pointer 938; the choice's tag stored last 878;
// the duplicate scan re-deriving the element from the index 888 (3306 B, aligned 293: the tag then takes EBP); the sound
// declared at the loop top 879 (same code); the sound read through a const reference to a named element 885; the sounds base
// in a named local 879 (same code). Diagnostic (a behaviour change, reverted): one read of the sound after the 0x14b240 call
// 816 (3280 B) with the tag still in EDI, so a longer life alone does not give the sound EBP. None moves the tag out of EDI.
// Signed query ordinal with advancing gains/portals/clusters 929/918/929;
// gains and portals/gains and clusters/portals and clusters 853/931/853;
// all auxiliaries 904 or all four streams 910. Every form recovers the ESI zero,
// but the target and primary stores still differ and all scores rise.
// m3 lane 6 r221 (H2M fast with 0x18bb80/0x188f90/0x18a5a0, all MATCH; control 846): the target's step named once for
// both clamps 849; the used bit through bit_vector_set 912; the override target's decibels stored before its gain 880
// (3305 B: retail stores decibels, the 1.0f gain, audible and priority in one tail after the three decibel paths, ours
// duplicates them into each path), that with the single-exit decibel encoder 902 (3279 B), that with the targets and
// their count as one local aggregate (count first, as retail's +0x88 count ahead of the +0x8c elements suggests) 933
// (3305 B).
// M3 lane 5 r222 (H2M_FAST with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; without the three the reduced image builds
// lane 11 r133's lead at 3216 B / 953 instead of 3291 B / 879, so screen with them). Retail evidence for that lead's counted
// lists: the choices' count sits at frame+0x24 right below the elements, is incremented ahead of the stores and saved
// (`inc esi; mov [esp + 0x34], esi`), and the element is addressed as `count - 1` after it. On the lead (879, aligned
// 305), the fraction: retail tests `0.0001 > |range|` with the long path falling through, zeroes a scratch XMM in each
// path and leaves the result in the quotient's XMM0; the lead hoists the zero into XMM2 and keeps the result there.
// Fraction as an if/else 879 (same code); the long path through the file's const-reference pin 885 (3286 B), also as an
// if/else 885, with `0.0f > distance` 885; the long path first under `>=` 861 (3302 B, aligned 343: retail's block order
// but an `fxch` and the zero still hoisted); `0.0001f <= fabs(-range)` as an if/else or a ternary 862 (3303 B, the same
// `fxch`). Main's body unchanged.
// Direct prior-tag test with short query and short/long choice count 1013/1036,
// long copied query 1030/1039, or provider count 1030/1039. Exactly one prior
// choice with short counts 1013 or provider count and long choices 1044.
// NOT kept: the forms replace the retail duplicate loop, shorten the body
// and leave the entry zero and target/query homes different.
// M3 lane 11 r146 (h2m fast with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846): the three 1.0f choice defaults
// as three statements in member order (retail stores inside, portal, outside upward; the chained assignment stores them
// downward) 846; that with the detail tag as a ternary initializer 845; plus the fade scan's datum index formed inside its
// `if` 848 (3332 B); the defaults and ternary with the four choice stores in retail's order (tag, source, decibels,
// cluster) 845; that with the audible update through a `word *` to the flags (0x18a720's spelling) 862 (3302 B).
// M3 lane 14 r138 (H2M_FAST with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846). Reading: retail's entry zero
// in ESI is the choice count's own register (`cmp esi, 2` in the query loop, `inc esi; mov [esp + 0x34], esi` before
// each choice is addressed), with the query count read as a dword; ours keeps both counts as shorts in memory and gives
// the zero to EBP (the query index). Tried: both counts long re-measured 965 (3264 B); the long choice count with the
// out count read directly (no query-count local) 965 (3264 B, same code); the choices alone as a counted list (count,
// then the two choices; the count incremented first and the choice addressed through it) 975 (3268 B, first difference
// +0x2); the query loop ending on `choice_count < 2` 846 (same code); the target count incremented after the target's
// stores 923 (3305 B).
// Long accepted count with short/word ordinals at selection or repair, short query bound
// 937/937/939/946, full query bound 967/967/952/952.
// NOT kept: all recover the ESI zero but shorten the body and leave the target and buffer homes displaced.
// Choice cap at scan-body entry with short/short, short/long, long/short and long/long query/choice counts
// 846/964/919/965. Cap after choice publication in the same width order 950/965/965/995. Widening the accepted
// count restores the ESI zero but shortens the body and leaves the array homes displaced.
// M3 lane 2 r135 (H2M_FAST with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846): the muted flag as `!g_509420`
// 846 (same code); the choice distance as one conditional expression 852; the query loop's tests as `choice_count != 2 &&
// i < query_count` 934 (3305 B); the override's suppression gain computed once ahead of its loop 959 (3380 B: retail
// evaluates it per target); the fade scan's flag test as `!(sound->flags & 0x200)` 845 (under the bar, not kept); on that,
// the fade scan as a head-tested for loop 899 (3369 B), the fade's flag set through the scanned datum 854 (3308 B: retail
// looks the datum up again), the duplicate test as `if (equal) duplicate = true;` 908, the query loop's continues as nested
// ifs 924 (3304 B), `clusters[0] == cluster` 845 (same code). Reading: retail forms the choice address from the incremented
// count in ESI (`lea esi, [esi + esi*4]; lea esi, [esp + esi*8 + 0x10]`), spills the count to +0x34 and reloads it after
// the store block, so its count is never strength-reduced. Body unchanged.
// M3 lane 3 r294 (h2m fast with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846): long counts with the query count
// read directly, the choice count incremented right after the duplicate test and every choice store addressed
// `choices[choice_count - 1]` 898 (3283 B: the entry zero is then ESI as retail and three query arrays take retail's
// homes, gains 4 bytes off, but the choice address is strength-reduced into a pointer stepped by 0x28 where retail
// recomputes it from the incremented count); that with one named `choice` pointer 960 (3267 B); with retail's store
// order (tag, source, decibels, cluster) and the three 1.0f defaults as statements 898 (same code); with a short
// choice count 930 (3304 B). The silence floor g_44a0b4 declared const where it is defined and in both files that read
// it 846 (same code here), but matched 0x2197b0 falls to 15 and 0x18d730/0x18dc90 rise, so not kept.
// M3 lane 6 r230 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, all MATCH; control 846; difflib-aligned / register- and
// offset-masked 998 / 470): the existing-sound scan as a NONE-start while over data_next_absolute_index_inlined 893
// (3268 B, 977 / 453); through the existing data_iterator_next_inlined (iterator from NONE, the list storing the
// iterator's datum index) 860 (3296 B, 1022 / 415): the scan is then retail's exactly (`or esi, -1; mov ebp, 0xfdff;
// inc esi; js`, one bit-search expansion with the index advanced in place, the 0x200 clear as a word AND from the
// hoisted mask), retail evidence for the iterator, but the pool stays in EDX (retail EDI) and the score rises; that
// with long query and choice counts 993 (3225 B, 1082 / 394); with the targets and the existing list as count-first
// records (diagnostic: retail's homes put each count right ahead of its array) 905 (the frame differs); with `used` and
// the existing count declared ahead of the list 860 (same code). Body unchanged.
// M3 lane 11 r153 (H2M_FAST with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846, aligned 1004): lane 11 r133's
// lead re-measured 879 at 3291 B (aligned 305, registers and offsets masked 152). On main's body: the decibel pin helper as
// one conditional expression 905 (3337 B); `used` declared ahead of the existing count 846 (same code); the fade scan's
// near-zero test with its arms swapped under `>=` 838 (an arm swap, match-only; retail places both arms after the listener
// tail's `ret` and jumps back to the scan head, the record-pool iterator layout); the target level named ahead of the
// current level in the target loop 857 (3332 B); the first scan's datum index formed ahead of its type and source tests 846
// (same code). Body unchanged.
// M3 lane 14 r146 (H2M_FAST with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 846, aligned 1004, masked 473): the
// target loop's search ending on `index == NONE` in its condition (no break) 857 (3338 B); the existing list appended as a
// store then `existing_count++` 846 (same code); the gain sum written portal first 846 (same code); the override loop
// through a named target pointer 850; the listener slot through a `long *` used for its three accesses 846 (same code).
// M3 lane 16 r179 (H2M_FAST with 0x18bb80, MATCH; control 846): the repair loop's first-choice flags read through the
// sounds table at both tests (no sound pointer) 873; the repair loop's matched sound as a named element pointer with a
// `continue` on NONE 948 (3289 B); the query loop's tag read once into a named local 846 (same code); the choice
// distance defaulted to zero in a local and stored once 924 (3304 B); the target's fade-time definition through a named
// element pointer 885. Body unchanged.
// M3 review of lane 2 r142: the 820 form below moves the definitions initialiser into the fade body, a placement kept
// only with a match, so the fade scan stays main's; kept: the first scan through the iterator and the new start (837).
// M3 lane 2 r142 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730 and
// 0x18dc90 in the image, all but the last two MATCH each time: without the file that defines g_44a0b4 in the image the
// screen builds this function differently). Kept, 846 -> 820 (3327 B, frame 0x4dc): both pool scans through the existing
// data_iterator_next_inlined (retail's layout: one bit search per scan, the scan bodies out of line, the fade body after
// the listener tail's `ret`, the datum index formed ahead of the type test), the fade scan's definitions read in its body
// (retail hoists only the g_4e0348 load and reads the +0xd8 field after the scan's tests), and loop_path_start allocating
// through the existing looping_sound_new_attached (inlined: retail's `mov word [ecx+4], dx; or byte [ecx+5], 1` start
// sequence at both sites). Each was listed above as a rise on its own (860, 909); measured again on main's body: the
// first scan alone 837 with the new start (863 with the helpers below), the fade scan alone 839 (848 with the new start).
// The fade scan's definitions spelled other ways on the kept form: read at each use with no local 808 (3310 B, not kept:
// the build loop still reads them through its own local, a mix), through a local ahead of the scan as main had it 861,
// one iterator for both scans 821. On the 808 spelling: the blend's square named 807; the fade's two pins through the
// existing approach_126660 820; the used bit through the existing bit_vector_set 898; the choice scale read once into a
// local 897; the build loop's definitions read at each use 885 (3298 B); the target loop's pins through approach_126660
// 850 to 855.
// Lead, not kept (build/r142/lead-18ae80.patch, 830 at retail's 3327 B and 0x4e0 frame; difflib-aligned 292 unmatched
// against 640 for main's body and 648 for the kept one, 107 with registers and offsets masked against 282 and 214): the
// form that reproduces retail's frame and statement shape. Its parts, each read off retail: (1) the choices, the targets
// and the existing list as count-first records (count, then the items; retail's homes F+0x24/F+0x28, F+0x78/F+0x7c and
// F+0xdc/F+0xe0, the existing record laid over the gains array), the count incremented first and the item addressed
// `items[count - 1]` for choices and targets (`inc esi; mov [count], esi; lea esi, [esi + esi*4]; lea esi, [esp + esi*8
// + 0x10]`: a count in memory is not strength-reduced), `items[count++]` for the existing list; (2) the query count read
// from its home at every use (no short copy) and set to the choice count ahead of the build loop (`mov [esp + 0x10], esi`,
// re-read at that loop's latch); (3) the matched sound's two overrides under `flags & 4 || flags & 2` with one pointer to
// the other sound (listed above, 906 alone); (4) loop_path_linear and loop_path_decibels in the shape of the matched
// 0x2195f0 and 0x2197f0 (a long-to-long pin with one result, so the pinned bits stay in a register and share the
// argument's home); (5) the silence floor's address taken (a const reference in the pin helper: retail reloads g_44a0b4
// after every call and store through a datum pointer, 14 loads; the reference gives them, 3240 -> 3312 B; 0x2197b0,
// 0x18d730 and 0x18dc90 unchanged; no code in retail takes the address, so the real taker is not found); (6) the target
// loop's and the fade's pins through approach_126660 and the used bit through bit_vector_set (retail's `0.0f - step` and
// the `lea` to the used word); (7) the range test as `fabs(-range) >= 0.0001f` with the division arm first; (8) the
// targets' count set ahead of `primary`. Steps on the way (fast, lead forms cumulative): records for choices and targets
// 927 (3277 B, frame 0x4e8), plus the existing record 902, plus the first scan's iterator 998 (3207 B), plus (3) 1000,
// plus the new start 953, or the helpers of (4) 985, both 960 (frame 0x4e0), plus (7), (8), the fade scan's iterator and
// the audible and muted flags as conditional expressions 931 (3240 B), plus (5) 853 (3312 B), plus (6) 842 (3327 B), the
// flags and the choice scale read into locals 830. On it: the flags through the existing word_flags_set 858 (3307 B);
// the fraction computed in place from a distance local 847 (3339 B); a tag local in the query loop 842 (same code).
// Left on the lead: the query loop's roles (retail: sound EBP, tag ECX, index i EDI; ours sound EAX, tag EDI, i EBP; a
// use of the sound after the distance call does not give them), the pool in EDX where retail has EDI and keeps NONE in
// EBX through the target loop, the `movsx` source test of the first scan, the fade-time address formed for its second read.
// M3 lane 2 r144 (H2M_FAST with the same eleven functions in the image; control 837). Retail's read-only data holds 0.0
// at 0x44a0b0, with no reference at all, and the -64.0 at 0x44a0b4 that 34 instructions in seven source files load: one
// extern object of two reals, not a literal and not a lone scalar. Written that way (a two-real table at 0x44a0b0 in
// place of g_44a0b4, its second element read at the five uses) this function reloads the floor after every call and
// every store through a datum pointer with no address taken anywhere: 907 at 3396 B on main's body (the 14 reads; 0x2197b0,
// 0x2195f0, 0x2197f0, 0x219650 still MATCH, 0x18d730 287 and 0x18dc90 295 unchanged), the same code as the pin helper
// taking its bounds by const reference 907 (3396 B). The floor defined `const` in another source (scalar or table) 837
// with 0x2197b0 lost (15) and 0x18d730/0x18dc90 at 400/398: the link folds the value across files, so retail's object
// is not const-qualified in any form this compiler sees. Lane 2 r142's lead rebuilt on current main (the first scan and
// the new start are already here): 830 with its const reference (aligned 292, masked 107), 832 with the table in its
// place (aligned 294, masked 108), so the lead no longer needs an address-taking form; build/r144/lead-18ae80-table.patch
// holds it. On that table lead: the duplicate scan as an early-exit loop over a named tag 930 (3291 B); the sounds
// array named ahead of the sound pointer 830 (aligned 292); the choice's source stored ahead of its tag 831; the
// duplicate scan stepping a named choice pointer 830 (aligned 291, masked 105). The query loop's roles (retail: i EDI,
// sound EBP formed by `lea` ahead of the tag read, tag ECX, scan counter and flags EAX; ours i EBP, tag EDI, sound EAX
// formed after the tag read, counter and flags ECX) are unchanged in all four. Diagnostic sweep of the local count (1
// to 8 unused initialised longs at the top): main's body 837 each, the table lead 830 each (aligned 292), the same code
// for every count, so none of these roles or homes is a symbol-count tie.
// Round 114: Frame 0x4dc versus 0x4e0, with the entry zero and query homes still displaced. Reusing the query count
// for conversion 837, incrementing the short choice count before its stores 915, and a duplicate break at the scan
// head 837. Primary tag held for repair 838, promoted source 837 with or without a named type byte, named fade
// records in both loops 888, and explicit range branch 837.
// The query/count homes and entry zero still differ. Const dword query 911, capacity break 837, dword query
// with tag snapshot 911, duplicate pointer walk 928, direct query bound and completed choice snapshot 931,
// dword query and duplicate ordinal 968, dword query and choice reference 927, dword construction and capacity
// break 936.
// M3 lane 11 r164 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650,
// 0x18d730 and 0x18dc90; control 837). Reading of the frame: it is over 0x80 bytes, so its cells are sorted by
// reference density (densest lowest), and a separate 4-byte count cell always sorts below every array. Retail has each
// count right below its own array (the choices' count at frame+0x24 under the choices, the targets' at +0x78 under the
// targets, the existing list's at +0xdc in front of its 64 entries), and its frame is 4 bytes larger than ours because
// the existing list with its count is 0x104 bytes in the cell it shares with the gains array (ours 0x100). So retail's
// lists were count-first records (lane 2 r142's lead), not a spelling of these locals. Tried on main's body: the out
// count read at each use with no short query copy 911; the choice written through `s_loop_path_choice *choice =
// &choices[choice_count++];` 952 (3273 B); the four choice stores in retail's store order (tag, source, decibels,
// cluster) 837 and the three 1.0f defaults as three statements 837 (both the same code); the primary set inside the
// build loop as `if (i == 0 && inside) primary = choice->source;` 949 (3305 B).
// First choice reference 900; repair scan table 916; table through first
// choice lookup and tag scan 844; that table with a first-choice reference
// 903; guarded neighbor level read 925, also with a separate scan table 925;
// table and full-width repair bound 849; first tag compared first 844.
// NOT kept: the 0x4dc frame and EBP entry zero persist.
// Duplicate membership as bool/byte/long OR 954/954/948. Matching-choice tally 948. Full-width
// query and choice counts with bool OR or tally 1033/980. Retained candidate tag with bool OR
// or tally 954/948. NOT kept: the duplicate reductions shorten the body and raise the score.
// Existing approach helper for target decibels 857, target gain 859, fading decibels 840, fading gain 840,
// both target updates 857, both fade updates 839, both stored gains 864, or all four updates 857.
// NOT kept: the 0x4dc frame and displaced query homes persist, and every form raises the score.
// Active-index count-first record, increment then index or capture append slot: 877/900.
// With full-width query and choice counts: 937/934. Overlaid on the query gain buffer:
// 877/900 with short counts and 937/934 with full-width counts.
// NOT kept: the records recover the 0x4e0 frame, but the entry zero and target home still differ.
// M3 lane GA r1 (fast with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730 and 0x18dc90;
// control 837, aligned 1015, masked 417; 0x18bb80 MATCH throughout; all restored): on main's 837 base, reading g_4ed28c directly
// (no pool local) 843; + CF decibel helpers and fade_time pointer 874 (aligned 693); real scale = g_4670fc in flags & 8 904;
// + long source + def pointer in second scan 912; single sound pointer in loop_path_start 867 (3299 B). On the count-first
// records lead (0x4e0 frame, ESI zero): base 914 (3253 B, aligned 432, masked 177); direct g_4ed28c 914; nested query ifs 914;
// fade_time pointer + def pointer + first-scan source local 926 (aligned 427, masked 172); used[2] before existing 926;
// bitfield union on flags 920 (aligned 408, pool moves to EDI); real scale = g_4670fc in flags & 8 918 (aligned 419, masked 166:
// matches retail's movaps xmm0, xmm7 scaling schedule); flags local + long source in second scan 918 (aligned 395, masked 147:
// second scan matches movsx + cmp -1); flags local before duplicate scan 910 (aligned 386, masked 147: query loop index i and
// duplicate scan pointer now take retail's EDI and spill at [esp+0x14]); build def pointer + word mask clear 919 (masked 142);
// adding a g_4686c4 writer (0x11c1b0) to --fast stops BL hoisting and puts NONE in EBX alongside pool in EDI (matches loop_path_start's
// bx stores); diagnostic with g_44a0b4 floor reloads via const-ref pin on flags-before-dup + 2nd-scan source: 818 at retail's 3327 B
// (aligned 273, masked 141; saved in build/ga1/18ae80_t20_cf_reloads_flagsdup_2ndsrc.log), and + single sound pointer in loop_path_start
// 856 (3290 B, aligned 260, masked 135: matches both loop_path_start flag/gain stores). Left on that lead: g_44a0b4's 14 reloads
// (extern two-real object in another file), query sound EBP / tag ECX swap, and first-scan movsx + word mask 0xfdff.
// Override attenuation as field or linear factor before the indexed walk 881/838,
// under the positive extent 875/887, with a live-count cursor 892/893, or with a
// fixed populated range 890/850. NOT kept: all raise the score and retain the
// 0x4dc frame; the existing-count, target-count and query-buffer homes still differ.
// The 0x4dc frame, EBP entry zero and target and query homes persist. Attenuation and flag snapshots
// keep retail length but raise the score. The conversion count and target cursor forms shorten the body.
// pre-walk attenuation 839; pre-walk attenuation with long query count 911; post-selection flags
// snapshot 838; shared flags and pre-walk attenuation 838; converted count published once 953; target
// end pointer 949; primary from both cluster outcomes 932; completed target append and primary result
// 930.
// M3 lane 2 r149 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730,
// 0x18dc90; control 837, aligned 646, registers and frame masked 259). Existing-helper composites on main's body (the
// helper header included): the target loop's two pins through approach_126660 with the used bit through bit_vector_set
// 909 (masked 256); plus the audible and muted updates through word_flags_set 914 (masked 257); plus the fade's two pins
// through approach_126660 914; the fade's pins with both flag setters 867 (3301 B); the used bit with the audible setter
// alone 926 (3304 B); that with the fade's pins 925 (3305 B); the audible setter alone 863 (3304 B, masked 253). The
// setters give retail's two byte operations but shorten the body (retail's word read for the audible flag stays).
// Active-list append cursor with a computed count 889/912, indexed end
// 845/912, cursor search 858/926, or counted append and cursor search
// 817/926 (short/full-width query). NOT kept: indexed forms reach 0x4e0 but
// regress. The 817 form loses gain-buffer reuse (frame 0x5dc) and shortens.
// Separate started/matched/both handles 839/860/851; continue on failed start/missing
// handle 837/837; separate match/start arms 861, with failed-start continue 838;
// separate started handle with continue 821. NOT kept: the 821 form removes retail's
// post-allocation handle test and leaves the 0x4dc frame. Its parts alone tie or regress.
// The 0x4dc frame and query-array homes still differ. Counted member append for choices, targets and
// existing indices individually 944/976/936, pairs 933/930/995, all 921, and all with a dword query count
// 930. NOT kept: the forms with an existing-index member append lose gain-buffer reuse and enlarge the
// frame to 0x5e0–0x5e8.
// Shared gain buffer reused as a count-prefixed active list, store/increment first, for short/short
// query and choice 876/877, short/long 936/946, full/short 899/901, full/long 937/937. NOT kept:
// the 0x4e0 frame returns, but the count and query homes differ and all scores rise.
// Query-only array scope, shared query ordinal, direct provider count, or both:
// 837/840/911/911. Early choice count or enclosing choice storage in that scope:
// 837/837. Early long choice count alone or with direct count/shared ordinal:
// 938/948. NOT kept: the 0x4dc frame persists and long choice counts shorten the body.
// Lane AO r3 (fast with 0x18bb80 and ten callees, control 837 at 3327 B): the targets array declared after the two
// counts 837, the primary declared ahead of the target count 837, the choices declared ahead of the query arrays 837,
// the query count declared ahead of the arrays 837 (same code each: declaration order moves no home); the duplicate scan
// as a plain loop with `break` 966 (3272 B); the fraction as an if/else 837 (same code); each target filled as
// `targets[target_count].field` with the count stepped last 940 (3289 B); the muted flag as `!g_509420` 837. Reading:
// retail walks the query with the long count read from its home, keeps the choice count in ESI with a copy at frame
// +0x24, and spills the loop index at frame +0x4 where ours puts the short query count. Body unchanged.
// Exact-end bounds for query, duplicate, repair, conversion, both target walks, active lookup,
// both query walks, or all choice and target walks: 837/905/837/837/837/837/837/905.
// The 0x4dc frame and count homes persist. Retail uses a relational duplicate bound.
// M3 lane 13 r158 (h2m fast with 0x18bb80, 0x188f90 and 0x18a5a0, all MATCH; control 837 at 3327 B; frame 0x4dc against
// retail's 0x4e0 on today's main): the fade time named once for its test and divisor 845; the sound-definition list read
// ahead of `inside` 924 (3289 B), at the block top 921; both counts long re-measured 1018 (3214 B: an opcode-aligned
// read puts retail's extra code in the second scan's inside/portal selections, the PIN clamps and the primary's detail
// lookup, not only the choice addressing); the scanned sound's tag named once for its test, the duplicate scan and the
// store 838; the range test as `fabs(range)` (no negation) 865.
// Active list with a terminal NONE slot, final or rolling marker for index/index, index/cursor,
// cursor/index and cursor/cursor append/search: 851/863/845/876/855/855/848/862. NOT kept: cursor append and indexed
// lookup restore the 0x4e0 frame but shorten the body. The other forms enlarge the frame, and
// all depart from retail's counted walk. The entry zero and count/query homes still differ.
// M3 lane 14 r157 (fast screens with 0x18bb80 and nine other callees, the eight matched ones MATCH; control 837). Frame
// reading from the back end's packer: our target count shares a 4-byte cell with two temporaries (11 references) and
// sorts low (+0x14), where retail's +0x78 cell, right below the targets, holds the target count alone (seven references
// at +0x88 in the listing), which only a count-first record (lane 2 r142's lead) places there. Forms on main's body: the
// detail tag as one conditional expression 837 (same code); the inside test written `clusters[0] == cluster` 837 (same
// code); the audible flag through an if/else 895 (3305 B); the portal distance as one conditional expression 838; the
// blend's square named once for both terms 838. Body unchanged.
// M3 lane 7 r231 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730 and
// 0x18dc90; control 837, 0x18bb80 MATCH each run): the three choice levels as `flags & 1 ? field : 1.0f` assignments 922
// (3289 B); the decibel pin as an if / else if / else chain 837 (same code); `0.0f - target->step` as both target pins'
// lower bound 837 (same code); the decibel pin as a single-exit result on today's base 869 (3297 B); a `char` choice count
// 903. Body unchanged.
// M3 lane 5 r250 (fast with 0x18bb80 and nine callees; control 837, frame 0x4dc): reading of the allocator's costs: every
// use of the short choice count is a widening load worth nothing to a register, so it never gets one (retail keeps a
// full-word count in ESI, stores it at each increment and reloads it after calls, as a memory member does). Tried: full-
// width query and choice counts with the out count read directly 951; count-first lists (count, then elements) for the
// choices, targets and existing indices with `list.count++` then `&list.elements[list.count - 1]` 977 at retail's 3327
// B (ESI entry zero, retail's first-loop count and index homes, instruction distance 998 against 1151, frame 0x4e8);
// that with retail's store order (tag, source, decibels, cluster) and the three 1.0f defaults as statements 977
// (distance 989); plus a scale local in the flags & 8 arm 969 (976); the linear conversion reusing its value parameter
// for the pinned bits 837 on main's body (same code) and 969 on the lists. The lists' frame is 8 bytes over retail's:
// in the target loop retail's conversions share two slots (value and bits in one slot per conversion), ours keep three
// separate address-taken temporaries alive across the loop.
// GA25 (56 fast trials with 0x18bb80/0x188f90/0x18a5a0/0x16b840/0x2195f0/0x2197f0/0x2197b0/0x219650/0x18d730/0x18dc90,
// all 8 matched peers MATCH throughout; control 837 at 3327/3327 B, +0x2, al=1015, mk=416; body unchanged):
// On main's 837 base: !target->audible first 837 (same code), + override decibels before gain 893 (3292 B, mk=404),
// + 0x2195f0/0x2197f0 helpers 873 (al=691), + distance/!(fabs(-range)<0.0001f)/portal 905, + combined flags 4|2 repair 908
// (mk=388), data_find_index fade scan 844, inline g_4e0348 fade_time both loops 936 (3280 B), retail build target order 897,
// word_flags_set on audible+muted 860 (3308 B), + early muted + slot pre-inc 840 (3327 B).
// On count-first POD lists lead (frame 0x4e0, +0x27; diagnostic const-ref pin for g_44a0b4 reloads, NOT kept): !audible 818
// (3327 B, al=272, mk=140); + distance/portal/target build order 811 (3336 B, mk=130); + tag read before sound ptr 760
// (3336 B, al=252, mk=119); + 2-caller loop_path_fade_time 765 (3327 B, al=235, mk=107); + single-ptr loop_path_start 788
// (3304 B, al=229, mk=107; no approach_126660 789; clean without const-ref 861, 3232 B, mk=118); + word_flags_set on
// audible/muted + early choice->muted + slot=existing.count++ 799 (3290 B, al=211, mk=91; bitfield+val-approach 756 at 3327 B,
// al=290, mk=106); + shared post-if clamp `real fraction = choice->distance; if (!(fabs(-range)<0.0001f)) fraction /= range;
// else fraction = fraction < 0.0f ? 0.0f : 1.0f; fraction = PIN_126660(fraction, 0.0f, 1.0f);` -> 785 (3290/3327 B, al=180,
// mk=79: drops xorps xmm3 hoisting, restores 1.0f=xmm5 / 3.0f=xmm4 / 2.0f=xmm3 across the full body, matches lines 2-145,
// 240-320, 660-700 and 720-777 verbatim; loop_path_pin same 785; both PIN_126660 772 at 3303 B, al=185, mk=83; direct used
// OR / pool local / existing-first / nested f1 / while override / 0x11c1b0 all 785, al=180, mk=79; c_static_stack methods
// or ctor disable existing/gains stack overlay -> 1044-1229 at 3426-3465 B). Remaining 37 B on the 785 lead: targets.count
// hoisted into EBX across override/first scan (blocking mov ebp, 0xfdff, or ebx, -1 and existing.count reload), first-scan
// movsx source, and addss operand order in approach.
// M3 lane 3 r318 (fast screens with 0x18bb80 and nine callees, the eight matched ones MATCH; control 837; body
// unchanged). Retail's override loop reloads the target count after each decibel store through the target pointer,
// and the target loop reloads the existing count for every target, which reads as each count kept in one object
// with its elements. Measured on main's body: the existing indices as a count-first record alone 876 (frame 0x4e0 and
// 3327 B as retail's, and the four query arrays then take retail's homes exactly: gains +0xec, indices +0x1f0,
// portals +0x2f0, clusters +0x3f0; difflib-aligned 983 against 1015, masked 594 against 631); the targets alone 933
// (3301 B); the choices alone 1016 (3412 B); existing and targets 928 (frame 0x4e4); existing and choices 1024; all
// three 995 (frame 0x4e8, 3400 B); the existing record with both counts long and the query count read directly 937
// (3285 B). The floor's fourteen reloads still need its declaration changed in a file another lane holds this round.
// M3 lane 11 r177 (H2M_FAST with 0x18bb80 and nine callees, the eight matched ones MATCH; control 837, difflib-aligned
// 1015): the query count dropped and `count` read at each use 911 (aligned 1019); a long choice count alone 938 (3269 B,
// aligned 1011); both 951 (as listed); one `choice` pointer to `choices[choice_count]` for the first loop's stores 912
// (3292 B, aligned 994); that pointer formed as `&choices[choice_count++]` 952 (3273 B, aligned 1150). Retail's data
// holds no pointer to the floor global (its 34 references in retail are all code), so its reloads are not from an
// address table. Body unchanged.
// M3 lane 7 r239 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730
// and 0x18dc90, the eight matched ones MATCH each run; control 837). GA25's count-first lead regenerated on today's main
// 785 (3290 B, aligned 180): its const-reference pin replaced by the two-real floor table 785 (same code); the lead with
// every match-only form taken out (the long-taking decibel twin, the doubled count clear, the muted store moved, the
// `||` guard, the query count reused as the choice bound, the target store order, the one-use source and slot) 865
// (3272 B); that keeping the long-taking decibel helper (the shape of 0x2195f0's file) 839 (3272 B); that with the query
// count reused as the choice bound 803 (3288 B); that with a scalar long choice count and a plain choice array 907 (3351
// B). Single removals on the 785 lead: the twin 822, the doubled clear 785, the muted order 788, the guard 798, the count
// reuse 819, either target store order 785, the one-use source and slot 787. Reading: retail copies the choice count into
// the dead query-count cell (+0x10) at the head of the choice-to-target loop and reads the bound there; with the count in
// a record the stores through the choice pointer keep that load in the loop. Body unchanged.
// M3 lane 15 r159 (reduced-image screens with 0x18bb80 and nine callees, the eight matched ones MATCH; control 837,
// aligned 1151): the inside flag computed right after the query, ahead of the choice loop 915 (aligned 1108); the
// muted flag as `!g_509420` 837 (same code); the target's audible flag cleared and then set under the test 915
// (aligned 1153); the repair scan's sound pointer taken at the match inside the loop 838 (aligned 1095); the primary
// source decided ahead of the target loop 906 (aligned 1172). Body unchanged.
// M3 lane 3 r327 (fast screen with 0x18bb80 and ten callees, the nine matched ones MATCH each run; control 837 at 3327 B,
// frame 0x4dc against retail's 0x4e0; A = difflib-aligned unmatched lines with addresses masked / stack offsets masked
// too, 1015/594 for the control). The existing-list scan's NONE guard as its own `continue` 837 (same code); the existing
// index stored and the count incremented in two statements 837 (same code); the choice bound as `choice_count < 2` 837
// (A 1016/595); the fade scan's datum index written at its one use 845 (A 1024/609); the fade scan's in-use test as a
// plain mask `!(sound->flags & 0x200)` 857 (3309 B, A 1000/591); the override's suppression gain computed once ahead of
// its loop 959 (3384 B: retail computes it inside the loop). Body unchanged.
// M3 lane 12 r207 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0 and
// 0x219650, all MATCH each run; control 837, difflib-aligned 646, 443 with stack offsets masked, 262 with registers
// masked too). Reading: retail's 34 code references to 0x44a0b4 include 0x2195f0's own `< -64.0f` compare, so the
// floor is the shared -64.0f constant (the literal form was measured before, 866, same code). Forms: a long choice
// count incremented first with every store through `&choices[choice_count - 1]` 977 (3260 B, aligned 690); the
// repair scan's two flag tests under one `& 6` gate with the other sound named 925 (3304 B, aligned 640), the gate as
// `flags & 4 || flags & 2` 908 (3304 B); the planar fraction as a value divided in place with one shared pin 913
// (3327 B); the flags-8 scale named once for the three products 904 (3327 B, aligned 645). Body unchanged.
// DL281: The entry frame remains 0x4dc against 0x4e0. Indexed gain fields 837, counted copy 836,
// counted defaults 911, counted scale 825 (NOT kept: length 3304 against 3327), library copy 923,
// indexed selection 920, separate counted passes 1230, one combined pass 937.
// Deferring the first-choice repair until the matching query row is found scored 925 by
// ordinal, 841 with the source retained, 925 with a while search and 920 with an index
// pointer. Updating distance on discovery and levels after the scan also scored 841.
// Using the full query count for the repair ordinal scored 917, or 898 for both walks.
// Both full-width walks with the matched source retained scored 911. All diverge at +0x2.
// M3 lane GA r48 (55+ fast trials + 4 plain checks with 0x18bb80, 0x16b840, 0x188f90, 0x18a5a0, 0x2195f0, 0x2197f0,
// 0x219650, 0x2197b0, 0x18d730, 0x18dc90, 0x185be0, 0x1c4590, 0x24cf66; control 837, 3327 B, +0x2, LCS masked 247;
// body unchanged): on main 837 base: 2-caller sound_inside_gain 908, nested type==0 scans 837, comma-if log 836, used
// memset 841. On count-first POD lists (choices/targets/existing, exact 0x4e0 frame +0x27, single choices.count=0
// after 0x18d730: retail's earlier mov [esp+0x34],esi before call 0x18d730 is count=0 at [esp+0x10] under 9 pushed
// args, not a second clear): 2-caller sound_inside_gain matches repair movaps/movss verbatim, 2-caller loop_path_source
// matches movsx source check in both scans verbatim, 2-caller loop_path_fade_time + approach_126660 + both scans via
// data_iterator_next_inlined + in-place loop_path_linear without bit_vector.h scored 757 (3264 B, LCS masked 82, 0x18dc90
// 295->280, held as a patch; diagnostic const-ref pin 751, 3305 B, mk 67; bitfield target flags 735/591 merge bit7/4
// wrongly), but adding any new inline helper or new inline-helper use in this TU flips unrelated image-dependent 0x24cf66
// to score 2 (+0x3bd). Dropping all new inline helpers and using loop_path_pin + the named u_loop_path_decibels union +
// 2-use choice_count kept 0x24cf66 and all 10 other matched peers MATCH at 806 (3264 B, LCS masked 83; plain check 809),
// but restoring HEAD's exact choice/target/muted statement orders returns to 837 (3219 B, +0x27; without the repair
// flags 4|2 guard 889; real gains[64] breaks stack overlay with existing to 0x5e4, 858).
// M3 lane GB r46 (26 untried fast trials across 2 batches with 0x18bb80, 0x16b840, 0x188f90, 0x18a5a0, 0x2195f0,
// 0x2197f0, 0x219650, 0x2197b0, 0x18d730, 0x18dc90 and 0x13cb40; all 9 matched peers MATCH throughout; control 837
// at 3327/3327 B, +0x2, al 673, mk 554; body unchanged): on main's 837 base: existing `function_13cb40()` for the
// `g_510c50` audible test 837 (exact same code; if/else 895; `flag240 || !function_13cb40()` 843), `-64.0f` literal
// in decibel helpers 837 (same code; + `function_13cb40()` 837), override `target` pointer 844, 3-use detail `slot`
// pointer 838, 2-use `fade_time` in both loops 843, 4-use target `step` local 846, all three 881, `!(fabs(-range) <
// 0.0001f)` 913; named `u_loop_path_decibels` union 850 (3336 B; + `fabs(range)` 903; + `!(fabs(-range)<0.0001f)` 911;
// + `loop_path_pin` 869); `existing`-only POD list + union 886 (+0xf, 3340 B); all-3 count-first POD lists (HEAD
// orders) 986 (+ `function_13cb40()` 986, + `-64.0f` 986, + fade iterator 980 at al 527/mk 386, + 2-use `fade_time`
// and `slot` 969, + target `step` 988; with `u_loop_path_decibels` 968, + `!(fabs(-range)<0.0001f)` 958, +
// `function_13cb40()` 964, + `loop_path_pin` 956).
// M3 lane 15 r170 (fast screen with 0x18bb80 and nine callees, the eight matched ones MATCH each run; control 837):
// the target loop's fraction as an if/else 837; the choice level defaults as three statements in retail's store order
// 837; the default chain reversed 837; the muted flag first in the flags-8 arm 836; the choice stores in retail's
// order (tag, source, decibels, cluster) 837. Reading: retail's frame has a 4-byte cell between the gains (+0xec) and
// the indices (+0x1f0), the count of a count-first existing list sharing the gains' slot. Body unchanged.
// M3 lane 12 r215 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x219650, 0x2197b0 and
// 0x24cf66, all MATCH each run; control 837; GA r48's held 757 form re-applied 757 at 3264 B). Idea: retail's entry zero
// (ESI) is the choice count, so the choice count was made the first 32-bit value zeroed in the cluster block. A long
// choice count declared first in the block 938 (3269 B: ESI is then the zero as in retail, but the choice address
// becomes a stepped pointer); that with a long query copy 951; the choices and a short choice count declared ahead of
// the query arrays 837 (same code); with a long choice count 938. The existing list as a count-first record alone 876
// (lane 3 r318's figure), the floor as a two-real table alone 907 (3396 B, lane 2 r144's), both together 963 (3408 B).
// Body unchanged.
// M3 lane 16 r218 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650 and
// 0x24cf66, all MATCH each run; control 837, difflib-aligned 1012): the choice loop's target step through a fade time
// read once and replaced by 2.0 under the tolerance test 845 (aligned 1047); the target's audible flag as a conditional
// expression on the first-choice test 837 (same code); the detail tag as one conditional expression 837 (aligned 1013);
// the existing scan storing the index ahead of clearing the in-use flag 837 (same code); the override target's decibels
// stored ahead of its gain 893 (3292 B). Body unchanged.
// M3 lane 7 r259 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650,
// 0x18d730 and 0x24cf66, the nine matched ones MATCH each run; control 837, difflib-aligned 1015): the fade scan's step
// through a two-use fade-time local 838; the choice blend's level named (`inside ? choice->inside : choice->outside`)
// 837 (same code); the override loop through a pointer to each target 844; the repair block's matched level named once
// for both overrides 978 (3276 B); the choice-to-target step through a two-use fade-time local 845. Body unchanged.
// M3 lane 11 r200 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650,
// 0x18d730 and 0x24cf66, the matched ones MATCH each run; control 837, difflib-aligned 1015). Reading: retail keeps
// the choice count in ESI from the entry zero and stores it to its home after each increment, then addresses the
// new choice from the incremented count (`lea esi, [esp + esi*8 + 0x10]`, the element before), and reuses the query
// count's cell for the choice count after the walk; the existing list is count-first (count +0xec, indices +0xf0).
// Forms: the iterator and its datum pointer declared ahead of the existing list 837; the used mask declared first
// 837; the pool local declared after the scan's locals 837 (the same code each); the fade scan as a `for` whose
// first step starts at 0 874 (3357 B); the listener's detail index read ahead of the detail tag 837 (same code).
// Body unchanged.
// M3 lane GB r59 (18 untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0,
// 0x2197f0, 0x219650, 0x2197b0, 0x18d730, 0x18dc90 and 0x24cf66; control 837 at 3327/3327 B, +0x2, al=1015, mk=418;
// body unchanged): on main, a count-first `s_loop_path_targets` with a non-ctor `push()` method alone 933 (3301 B,
// frame 0x4e0, flips 0x24cf66); `real decibels` in `s_loop_path_target`/`s_loop_path_datum` 858 (3306 B, 0x24cf66
// MATCH); `0x2197f0` log-only body 852 (3327 B); nested detail `if` 837; pre-increment loops 837; hoisted `suppression
// = 1.0f - definition->suppression` 838; in-place `loop_path_linear` 837; fade scan via `data_iterator_next_inlined`
// 861 (3327 B, mk 418 -> 337, 0x24cf66 MATCH). On helper-free HEAD-order count-first POD lists (frame 0x4e8, 0x24cf66
// MATCH): base 986 (mk=373), + `targets.push()` 986 (flips 0x24cf66; + `choices.push()` 986, + `loop_path_pin` 967,
// + tag-first 974, all flip 0x24cf66); helper-free with in-place `loop_path_linear` + fade `data_iterator_next_inlined`
// 976 (mk=278), + `loop_path_pin` 969 (mk=269), + tag-first 976 (mk=263), + `s_loop_path_targets *tp = &targets` 976
// (all keep 0x24cf66 MATCH). Body unchanged.
// M3 lane 6 r283 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x219650, 0x2197b0,
// 0x18d730 and 0x24cf66; control 837): the target count declared short 915 (3301 B); the fade scan's datum index formed
// inside the type test 848 (3330 B); the record pool read from its global at each use 841; the target loop's lower
// clamp bounds written `0.0f - step` 837; the inside test written `clusters[0] == cluster` 837. Re-measured: the
// override target's decibels ahead of its gain 893 (3292 B: its three-store tail is then no longer copied into each
// decibel outcome, retail's single store block). Allocator reading: no single forced register decision of 16 tried
// gives below 837. Body unchanged.
// M3 lane 11 r207 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650,
// 0x18d730 and 0x18dc90, the eight matched ones MATCH unless said; control 837, difflib-aligned 1015, masked 420; body
// unchanged). Reading of retail's read-only data: 0.0 and -64.0 sit at 0x44a0b0/0x44a0b4 beside a ln 2 / ln 10 pair,
// and the same four values repeat at 0x44f704-0x44f710, where main already types the pair as constants of the shared
// decibel value type (g_44f70c, g_44f710). So the floor is that header's -64 constant in another file's copy, not a
// scalar. Typed that way (the definition, both externs, each use reading its member) this function gets retail's
// fourteen reloads with no table and no address taken, and 0x2197b0, 0x2195f0, 0x2197f0 and 0x219650 still MATCH: 907
// at 3396 B on main's body with member reads (the same code as lane 2 r144's two-real table), 907 with the compare
// written through the type's `>` operator. It needs the extern in src/sound_portal_paths.cpp, which another lane holds
// this round. Retail's fourteen floor reads and three ln 10 reads carry one address each although the code sits in
// several files, so the two conversions are the functions at 0x2195f0 and 0x2197f0 expanded here at link time, not
// file-local copies. Calling them from here: neither is expanded (their file is built /Ob1) 1071 for the linear one
// (3103 B), 1434 for the logarithmic one, 1664 for both. Diagnostic, `inline` on their definitions (0x219650 then
// expands them too, 95, and 0x18d730/0x18dc90 expand 0x2197f0, 442/430): linear 854 (aligned 615), logarithmic 801
// (0x219650 MATCH), both 863. File-local helpers in those two functions' own statement shape on main's body: the
// logarithmic one with its comma condition 836 with the literal and 836 with the global; as nested ifs with the floor
// default first 890 (3306 B), with the floor in both else arms 845 (literal 845).
// Lead, not kept (held as a patch; it needs src/sound_portal_paths.cpp): GA r48's count-first composite re-measured 757
// (3264 B, aligned 877, masked 122); with the floor as lane 2 r144's table 675 (3336 B, aligned 375, masked 111); with
// the floor as the decibel constant and the compare through `>` 677; with the two real conversions expanded in it and
// reading that constant 654 at retail's 3327 B (aligned 265, masked 114; the first 134 instructions are retail's); the
// same code from file-local helpers in the real functions' shape 654. On that 654 form: the choice and target decibels
// typed as the decibel value type with the override through its `+=` 654 (same code); the existing list's slot named
// ahead of the increment 628 (3330 B); the target loop's gain as `current + pin` 649; loop_path_start through one
// datum pointer 759 (3302 B, aligned 185, masked 85). Left on the 654 form: the inside flag's byte home (+0x1b for
// +0x1f) with the helpers' temporaries one cell off; the repair scan keeps the sounds base in EBX across the distance
// call where retail holds it in ECX and re-reads the bsp and its sounds after the call; the fraction in XMM2 for XMM0;
// the override loop keeps the target count in EBP where retail re-reads it after each decibel store and adds the
// stored level first; the pool in EDX for EDI with no NONE in EBX and no hoisted 0xfdff; the audible update merged
// into one word write; the start's zero and NONE registers.
// The float forms of the two math calls (0x143600's roots gained from `sqrtf` this round) change nothing useful here:
// the linear helper's `expf(...)` for `(real)exp(...)` 841, `log10f(pinned) * 20.0f` 840, both 841, the float
// logarithm inside the cast 843, `(real)log10(pinned) * 20.0f` 843; on the 654 form 653, 654 and 653.
// M3 lane 8 r274 (reduced-image screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0,
// 0x219650, 0x18d730, 0x18dc90, 0x11c1b0, 0x24cf66, 0x185be0 and 0x1c4590; the matched ones MATCH each run unless
// said). The control now measures 913 at 3305 B (the 837 above was taken before main moved; this body had not
// changed, and the earlier portal-paths source swapped in for one screen still gives 913). Lane 11 r207's held lead
// no longer needs src/sound_portal_paths.cpp, which stopped reading the silence floor, so it is applied here: the
// floor typed as the decibel value constant (definition and 0x2197b0's read in src/unknown_2197f0.cpp, the extern
// here), the three conversion helpers in the statement shape of the real 0x2195f0 and 0x2197f0, the choices, the
// targets and the existing list as count-first records (retail keeps each count 4 bytes below its own elements and
// forms the new slot from the incremented count), the pool read from its global, both scans through the iterator,
// the two approaches through approach_126660, and the fade time, the inside gain and the datum's source as helpers
// used at two places each. Measured on today's tree: the whole lead with the second pin helper of 0x2195f0's file
// (`loop_path_decibels_pin(long)`) 511 (3328 B, retail's 0x4e0 frame; its plain check loses only 0x41640); the lead
// with the one existing pin helper at both conversions 515 (3355 B, frame 0x4e8; plain check: nothing lost), KEPT;
// with only the long-bits pin helper at both 670 (3378 B); the lead without the three records 864 (3310 B); the typed
// floor alone on the old body 953 (3377 B); the typed floor with the conversion helpers' new shape on the old body
// 983 (3391 B). Held: the second pin helper (511, retail's frame): it is a second copy of one helper in this file,
// although the real file has both. Left on the kept form: every home 8 higher; the override loop keeps the target
// count in EBP where retail re-reads it after each store; the pool in EDX for EDI with no NONE in EBX and no
// hoisted 0xfdff; the fraction in XMM2 for XMM0.
// Ablations of the kept form, one at a time (each piece is retail's own code, none is the same code): the choice,
// target and override stores back in the old order 551 (3355 B); the repair scan's two flag tests without the
// shared outer test and the second sound's pointer 739 (3356 B); the target loop bounded by the choice count's
// member in place of the reused query count 784 (3340 B).
// The shared clipper taking and returning the decibel value type 461. Its 0x4e0 frame agrees
// through +0x200, where the inside byte is at +0x1b rather than +0x1f. NOT kept: type.
// Typed input with an encoded return 511, floating clip result 647, typed targets and live
// sounds 579, one cell for the two decoded levels 561. Positive-input logarithm 855,
// floor-first 699, open unit interval 734, default unity 821. Converting the final clipped
// float once 642, consuming the clipped encoding in the input or in a decibel value 559/559.
// M3 lane GA r64 (88 fast trials across 8 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840,
// 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90, 0x185be0, 0x24cf66, 0x1c4590; control 515 at 3355/3327 B,
// +0x2, frame 0x4e8, al 519, mk 112; all matched peers MATCH): KEPT 515 -> 424 (confirmed plain, 0 lost, 0x24cf66 gained):
// consistent `s_decibels` across `s_loop_path_choice`/`s_loop_path_target`/`s_loop_path_datum` and `loop_path_decibels`/
// `loop_path_linear`/`loop_path_logarithmic` (single-exit `loop_path_decibels`, removing all raw float/long bit casts,
// keeping `long gains[64]` for 0x18d730) plus existing `include/bit_vector.h` `bit_vector_set(used, j, true)` and
// `word_flags_set` on audible and muted (frame 0x4e0, +0x200, 3317 code / 3327 padded B, al 445, mk 102). On this 424
// form: `memset(used)` 479, pre-inc `existing.count++` 425 (mk 98), both 486, `level` before `portal` 480 (mk 87),
// `word_flags_set` on active bit 9 484 (+ single-ptr start + pre-inc 541, mk 76), muted direct 486, `.value +=` 486
// (flips 0x24cf66). Also tried: without `bit_vector_set` 487 (3312 B, al 432, mk 92; + `memset(used)` 478; + pre-inc
// `existing.count++` 488; + single-ptr `loop_path_start` 530/541, 3-ret 624/628); full `s_decibels` + single-ptr
// `loop_path_start` + pre-inc `existing.count++` without `bit_vector.h` 521 (3349 B, al 326, mk 53: puts pool in EDI,
// hoists `mov ebp, 0xfdff`, targets in EBP, `g_4e0348` in EBX, but hoists `mov ebx, 0x100` for NONE; + `memset(used)`
// 518 at mk 50; + `slot = existing.count` 549 at mk 49; + `!audible` 521 at mk 52); `s_decibels` on `gains[64]` too
// 745-899 (non-POD shifts +0x27); byte `flag_bits` on audible/muted 465/462 (3305 B, wrong reg-RMW sequence, not kept);
// helper-only `s_decibels` 461 (+ byte overlay 432, diagnostic); on HEAD base: `s_decibels` helpers+fields 3-ret 579,
// single-ret 536, single-ptr `loop_path_start` 554, pre-inc `existing.count++` 527, `sound->flags &= ~0x200` / `!= 0` /
// direct `g_4ed28c` / `word` or `byte` flag_bits all 515-545, drop `portal` local 645.
// M3 lane GB r64 (39 compiled fast trials across 3 batches + plain full-LTCG confirmation over all 16 matched peers
// and flippers 0x185be0, 0x1c4590, 0x24cf66, 16/16 MATCH, 0 lost; control 424 at 3327/3327 B, +0x200, fr=0x4e0,
// al=238, mk=137): KEPT 424 -> 324 (-100 pts, 3327/3327 B, +0x200, fr=0x4e0, al=139, mk=104): single-pointer
// loop_path_start (matching retail 0x18b5df..0x18b5e7, 0x18b95c..0x18b967, and sibling 0x18a5a0) + initializing new
// target decibels from existing const g_44a0b4 instead of raw s_decibels(0xc2800000ul) (drops 0xc2800000 EBP hoist and
// restores retail pool=EDI, 0xfdff=EBP, targets.elements=EBP, g_4e0348=EBX). Ablations and other trials: g_44a0b4 init
// alone 416 (3328 B, al=224, mk=129); single-ptr start alone 540 (3304 B, al=219, mk=117; + pre-inc 541, + memset 540,
// + level local 534/535, + detail single-ptr 540/541, + existing before used 541, + no bit_vector_set 530, + manual
// audible 520 at al=117/mk=88, + operator+ 541); on 324: level local 321 (not kept: one-use local, -3), no
// bit_vector_set 328, pre-inc 531 (3334 B, al=118, mk=85; + no bit_vector_set 531 at mk=84; + level 524 at mk=81;
// + memset 522 at al=111/mk=81; + detail single-ptr 524), g_44a0b4 inside loop_path_decibels 592; s_decibels(-64.0f)
// variants 597-641 (fr=0x4e4); decibels.value = -64.0f variants 483-624 (single-ptr + .value=-64.0f 546 at 3334 B,
// al=142, mk=97; + pre-inc + level 554 at al=124, mk=82); rename inside 424; operator+ alone 486.
// M3 lane GB r66 (40 compiled fast trials across 3 batches + plain full-LTCG confirmation over all 16 matched peers
// and flippers 0x185be0, 0x1c4590, 0x24cf66, 16/16 MATCH, 0 lost; control 324 at 3327/3327 B, +0x200, fr=0x4e0,
// al=139, mk=104): KEPT 324 -> 302 (-22 pts, exact 3327/3327 B, +0x2a6, fr=0x4e0, al=103, mk=68): clean nested-if
// loop_path_logarithmic with a distinct multi-use `real raw = (real)(20.0f * log10(value))` local (matching retail's
// separate fld/fst homes at sites 1, 3, and 4 and removing the embedded comma assignment; fixes inside at +0x1f and all
// +0x10/+0x14/+0x18 slots; comma-assign raw ties 302, reusing decibels 363 at mk=68, default-first nested if 578).
// Also found lead: existing.count = 0 ahead of memset(used, 0, sizeof(used)) matches all 25 insns of the first iterator
// setup, bit_vector_set load-modify-store, and target sound->gain addss (475 at al=98, mk=65; + pre-inc 376 at 928/928
// insns, al=78, mk=47; + saved slot 469 at 3334 B, al=69, mk=40; not kept while 0x100 from matched 0x188f90 holds EBX).
// Other trials on 324 / 302: drop portal local 395/371, gain if/else 321, level without portal 371, existing before used
// init 324 (used[0..1]=0 302), used memset alone 527, blend sq/paren/const-first 328/325/302, fraction if-assign 694,
// range first 445, inv range if 445, outer inside 324, used RMW 328/324 (flips 0x24cf66), datum flag_bits 526 (flips
// 0x24cf66), 3-ret loop_path_decibels 626, plain inline loop_path_start 647, s_decibels(0xc2800000ul) init 517/532,
// inline PIN macro 302 (flips 0x24cf66) / frac-only 302, no candidate local 469, value-first approach diag 302/469.
// M3 lane 13 r196 (fast with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0,
// 0x219650, 0x18d730, 0x18dc90, 0x185be0, 0x24cf66, 0x1c4590 all MATCH; control 302; body unchanged). The target loop's
// EBX goes to the inlined allocator's 0x100 bit (one use, ranked last) only because NONE is never a loop-wide value in
// this build (retail keeps NONE in EBX there: `mov ecx, ebx`, the two word stores from BX), so the bit set becomes a
// word OR from BX instead of `or byte [ecx+5], 1`. Retail also stores the new target's floor as a dword immediate. The
// floor as `= g_44a0b4.value` 360 (fr 0x4e4); as `.value = g_44a0b4.value` 508 (stored from XMM4); as
// `= loop_path_logarithmic(0.0f)` 585 (3349 B); as `= loop_path_decibels(g_44a0b4)` 533 (3350 B); loop_path_start
// returning NONE early for a NONE tag 565 (3280 B).
// M3 lane 8 r278 (fast with the same companions plus 0x10e8e0 and 0x1d9370, all MATCH; control 302). Colouring read: in
// the blend block the fraction's square (a CSE temporary, 192) and the blend (136) colour ahead of the fraction (128),
// so the fraction takes XMM2; retail colours the fraction first (XMM0, square XMM2). The blend is the existing matched
// smoothstep 0x10e8e0's body: calling it 302 (same code, inlined); the pinned fraction in a new local `t` 617 (+0x27:
// fraction then XMM0, but the pin's blocks are laid out the other way); the pinned fraction passed straight to that
// call 617 (same code as `t`); the fraction as one conditional expression 738 with that call, 691 alone (aligned 99
// against the control's 103). Body unchanged.
// M3 lane 2 r196 (fast screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x2195f0, 0x2197f0, 0x185be0, 0x1c4590, all MATCH;
// control 302). Colouring read: NONE is one candidate from the first scan's iterator start to the detail tail (ranked
// -299 there, only the inlined allocator's two word stores count), so it never wins EBX in the target loop; a
// forced-ranking search that lifts it alone leaves 302 (or 534 once it outranks everything), so retail's NONE range
// (target loop up to the fade scan's iterator start, copied there with `mov ebp, ebx`) is a different web, not a
// higher rank. The 2.3025851 multiplies are not a constant difference: retail reads that literal from a per-file
// constant at 0x44a0bc, as matched 0x2195f0 does with our literal; the flagged lines are local byte shifts. Forms: the
// fade scan's two approaches swapped 389 (+0x2e); `sound->flags |= 0x200` ahead of the decibel store 557 (3278 B); the
// listener and cluster stores ahead of the decibel approach 586 (3255 B); the 0x200 bit set right after the lookup 586
// (3265 B); the target's step named once for both approaches 533 (3305 B). Body unchanged.
// M3 lane GC r11 (33 fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840,
// 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90, 0x14b240, 0x185be0, 0x1c4590 all MATCH, 0x24cf66 at 2;
// control 302 at 3327/3327 B, fr=0x4e0, +0x2a6, al=78, mk=47; body unchanged): separate fade_iterator + existing.count=0
// ahead of memset(used) + pre-inc existing.count++ reaches al=55, mk=30 (373 at 3334 B; with saved slot 469 at al=52,
// mk=29; + 4-use gain/portal + word_flags_set bit 9 364 at al=53, mk=28; with post-inc 472 at al=71, mk=43; +
// s_decibels(0xc2800000ul) 529 at 3304 B; separate fade_iterator alone or scoped iterators 305), confirming NONE still
// forms one multi-loop web and 0x100 from 0x188f90 still takes EBX. On 302: 1-use level before portal 296 (matches
// L250-L280 verbatim; under keep bar), 4-use gain + portal 299 (without portal 374), portal-first gain 371, ternary-sub
// gain 374, 0x12aff0-shaped fraction helper/stmt 617/738, 0.0f > fraction 305, blend sq/horner 305/670, interleaved
// used[0]/existing.count/used[1] 302, &&-chained start 302, index==NONE search cond 534 (on b09 509), pool local 433
// (on b09 535), pool-free loop_path_start 302 (on b09 376), word_flags_set bit 9 307; diagnostic local approach
// variants: target-arg 305, value-return 282 (+ sep iter 282), local-v 277 (+0x259, al=94 worse than control 78, moves
// 1.0f to XMM6; 0x126660 disasm confirms shared approach_126660 already emits both folded addss and movss+addss by
// operand rank), if/else 424.
// M3 lane 12 r234 (H2M_FAST with the same companions, all MATCH; control 302, aligned 78, register-masked 45). Reading:
// retail stores the new target's floor as the immediate 0xc2800000 while its compares read the per-file float constant
// at 0x44a0b4, the shape of a -64 literal; that literal (`decibels.value = -64.0f`) is hoisted into XMM5 here and
// stored from it, 541 (3334 B, masked 59), and with the existing count cleared ahead of the used words 541. Retail can
// store it as an immediate only because NONE holds EBX from the target loop's preheader to the fade scan's iterator
// start (the existing scan's NONE tests stay immediates in both builds). Forms: the existing scan's source in a `long
// source` local as the fade scan has it 302 (same code); the existing scan in its own block with its own iterator (the
// fade scan declaring the other) 305, with the literal 544. Body unchanged.
// M3 lane GA r79 (14 compiled untried fast trials with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840,
// 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90, 0x14b240 all MATCH; control 302 at 3327/3327 B, fr=0x4e0,
// +0x2a6, 936/928 insns; body unchanged): calling existing matched function_18a5e0 at both stop sites 305 (3327 B),
// function_18a720 for target->muted 484 (both 481; on b09 existing.count=0 + memset(used) + pre-inc + fade_iterator 461,
// drops mov ebx, 0x100 hoist by altering loop regs); word flag_bits bitfields on s_loop_path_datum (bit0..bit9) 504
// (bit0/bit9 only 302; bit7/bit4 only 504: puts `or ebx, 0xffffffff` inside target-start arm by clobbering bl in loop
// rather than before the loop, and emits masked-RMW instead of retail's word_flags_set branches; on b09 450, bit0/7/4
// 450, + continue + 18a5e0 447, + s_decibels(0xc2800000ul) 384); `if (index == NONE) continue;` 302 (same code; on b09
// + s_decibels(0xc2800000ul) 529 at 3304 B, hoists 0xc2800000 in EBP); direct PIN_126660 replacing approach_126660 805
// (3460 B, fr=0x4e4).
// M3 lane 5 r298 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0,
// 0x219650, 0x18d730, 0x18dc90 and 0x14b240, all MATCH; control 302, aligned 78, register-masked 47). Colouring read
// (the blend block, loop weight 2, six values referenced there): the square takes 192 there alone, the blend 120 + 16
// and the fraction 72 there + 8 in each of its seven pin blocks = 128, so the square and the blend colour first. Forms,
// on the level named ahead of the portal (re-measured 296, under the bar): the existing list appended as
// `existing.count++; existing.elements[existing.count - 1] = ...` 503 (3334 B, aligned 78, masked 44: the count is
// stored first and the used bit is retail's load, or, store, but the index is the new count less one); that append as
// `long slot = existing.count++; existing.elements[slot] = ...` 500 (3334 B, aligned 75, masked 43: the append and
// the used bit exactly retail's; the extra bytes are the fade scan's loop-head pad, `lea esp, [esp]`, since the NONE
// compares as immediates run longer than retail's EBX compares; the override loop's add then takes the other operand
// order); the element stored, then `existing.count++` 296 (same code); the used bit as `used[j >> 5] |= 1 << (j & 31)`
// 299; the existing count cleared after the iterator setup 296 (same code); the used words cleared by `used[0] =
// used[1] = 0` 299. Body unchanged.
// M3 lane GA r81 (54 compiled untried fast trials across 5 batches + 3 plain full-LTCG checks with 0x18bb80, 0x188f90,
// 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90 and 0x14b240 all
// MATCH throughout; control 302 at 3327/3327 B, fr=0x4e0, +0x2a6, al=106, mk=88; body unchanged): breakthrough lead held
// as a patch: switching both pool scans from data_iterator_next_inlined to the existing data_datum_iterator_next_inlined
// (include/data_iterator.h) splits the NONE live range so retail's `or ebx, -1` sits at 0x18b527 and flows to `mov ebp,
// ebx` at 0x18b87d, dropping the 0x100 EBX hoist; paired with `existing.count = 0; memset(used, 0, sizeof(used));`, two-use
// `long slot = existing.count; existing.count = slot + 1; existing.elements[slot] = ...;`, `word_flags_set(&sound->flags,
// 9, true)`, and multi-use `gain` before `portal`, it scores 218 fast and plain (exact 3327/3327 B, fr=0x4e0, al=57,
// mk=34, 15/15 real peers + 0x0c2d00/0x1c4590 MATCH), held because switching iterator helpers flips unrelated layout
// flipper 0x185be0 to score 2 (+0x21c). Ablations of that 218 form: reused iterator 221 (plain 221, flips 0x185be0),
// first scan only 221, without gain-before-portal 227, without word_flags_set bit 9 224, minimal reused/separate 230/227
// (230 plain flips 0x185be0), without memset 465, post-inc/pre-inc append 450/368, floor `-64.0f`/ctor/`s_decibels(0xc2800000ul)`
// 506/475/526; direct `data_find_index` for/while 604/537 (also put NONE in EBX). On the 302 base: two-stmt blend 302,
// portal-fraction body 691, `f * (f * f)` 305, multi-use `gain` before `portal` 299 (matches L250-L439 verbatim; + `word_flags_set`
// bit 9 298; + 3-use `detail_slot` 296), blend-only PIN macro 302, inline blend 335, no-portal ternary 371, drop outer
// `tag != NONE` in `loop_path_start` 546 (puts `or ebx, -1` in start arm), `j == existing.count` 517, `target_gain`/`fade_delta`
// 302 each, no `target` ptr 305, cluster-first 301, `word_flags_set` bit 9 false 305.
// M3 lane GB r81 (22 fast trials + 1 plain check across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720,
// 0x16b840, 0x2195f0, 0x2197f0, 0x2197b0, 0x219650, 0x18d730, 0x18dc90 and 0x14b240 all MATCH; control 302 at 3327/3327 B,
// +0x2a6; body unchanged): on main's 302 base: `iterator.datum_index = NONE` at both scans 302 (+ clean bundle 466, + separate
// fade iterator 463: does not split the NONE web), fade-only `data_datum_iterator_next_inlined` 466 (proves first scan splits
// NONE), `loop_path_pin(fraction / range, ...)` inside the `if` 417 (uninit `fraction` 741), `fraction * (fraction * fraction)`
// / `3.0f * (f*f) - 2.0f * f * (f*f)` / named `f2` 305 each, fade `>= 0.0001f` arm swap 302. On the 218 `data_datum_iterator_next_inlined`
// lead (re-verified plain: 218 at 3327/3327 B, al=55, mk=28, still flips layout flipper 0x185be0 to score 2 at +0x21c on
// current HEAD, so kept restored as a held lead): `byte listener; word cluster;` 218, `target_gain` local 218, `step` local
// 218, fade `>= 0.0001f` swap 215 (worse al=65), `*(dword *)&decibels = 0xc2800000ul` 526 (still hoists 0xc2800000), `word *flags`
// 405, separate `loc` getter 440; diagnostic `approach_toward(value, target, max)` 470 (3338 B, shifts 1.0f to xmm6, but
// matches both the `mov [eax+0x15/16]`-before-`subss [eax+8]` schedule and the entire 64-insn fade tail `movss xmm1, [ecx+8];
// fabs; addss xmm1, xmm0; ... movss [ecx+8], xmm1; jbe` verbatim), `approach_local` 408, `approach_val` 219, `toward_local` 464.
// M3 lane 11 r216 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x18a5e0, 0x18a720, 0x16b840, 0x2195f0, 0x2197f0,
// 0x2197b0, 0x219650, 0x18d730, 0x18dc90 and 0x14b240, all MATCH; control 302, aligned 103, register-masked 70).
// What splits NONE's range in lane GA r81's lead is the pool search's shape alone: a diagnostic copy of the
// three-field iterator step over the guarded do-while search (data_find_index) for the first scan 527 (3305 B,
// aligned 78, masked 45: `or ebx, -1` ahead of the target loop, the same code as the four-field helper there), and a
// four-field bool step over the for search 302 (the control's code). In the colouring the for search leaves NONE's
// last piece covering the first scan with no counted reference (weighted cost below zero, never coloured, so the
// inlined allocator's 0x100 takes EBX); the do-while search leaves a piece from the target loop's preheader to the
// fade scan's start with the two word stores counted, and that piece takes EBX. The lead rebuilt on this main (both
// scans through data_datum_iterator_next_inlined with one iterator, `existing.count = 0;` ahead of `memset(used, 0,
// sizeof(used))`, the append through a two-use `slot`, the gain named ahead of the portal) 221 in the screen and in
// the plain check (3327 B, aligned 57, masked 30); with `word_flags_set(&sound->flags, 9, true)` too 221. In the
// plain check 0x185be0 now keeps its match with either, but layout flipper 0x24cf66 drops to 2 (a load-order tie at
// +0x3bd), so the lead stays held as a patch. Ablations of it: the used words cleared ahead of the count 463 (the
// count is then stored from the zero register; only count-first gives retail's immediate between the two word
// stores), `= { 0, 0 }` with the count after 462, the post-increment append 453 (3304 B), no gain local 230, a
// two-use gain after the portal 227. On it: the floor as `s_decibels(0xc2800000ul)` 526 (3305 B: the constant is
// hoisted into EBP, the targets move to EDI and the pool to EDX), as `s_decibels(-64.0f)` 478 (3333 B), as `.value =
// -64.0f` 506 (-64 hoisted into XMM5, 1.0f moves to XMM6); the blend with a named cube, a named square and cube
// (either factor order) or constant-first products 224 each (one code: the cube is always formed in the square's
// register); the decibels read through the lookup ahead of the `sound` pointer 221 (same code); the listener and
// cluster in locals 221 (same code); the new level in a local 224. Left on the lead: the fraction in XMM2 for XMM0,
// the inlined allocator's `mov byte [ecx+2], 3` after its zero at both starts, the floor stored from the global for
// retail's immediate, both approaches adding the value into the delta's register, the 0x200 bit set ahead of the
// decibel store, and the listener and cluster stores scheduled after the gain compare. Body unchanged.
// M3 lane GA r87 (12 compiled untried fast trials + plain full-LTCG confirmation over 0x18ae80, 0x18bb80, 12 sound/pool
// peers and all 6 layout flippers 0x0c2d00, 0x185be0, 0x1c4590, 0x24cf66, 0x214ac0 and 0x214b80, all 19 peers/flippers
// MATCH; control 302 at 3327/3327 B, fr=0x4e0, +0x2a6): lead 302 -> 218 (-84 plain-confirmed, exact 3327/3327 B,
// fr=0x4e0, +0x2a6, al=43, mk=20; all matched flippers stay MATCH and 0x24cf66 also matches): both pool scans via
// existing `data_datum_iterator_next_inlined` (include/data_iterator.h) with separate `fade_iterator`, `existing.count =
// 0; memset(used, 0, sizeof(used));`, two-use `slot` append, `word_flags_set(&sound->flags, 9, true)`, and multi-use
// `gain` ahead of `portal`. Other untried trials on the 218 base: reused single iterator 221 (`al=45, mk=22`), `if/else
// if` fraction clamp 218 (same code; both fraction and blend 221), flipped `fabs(-range) < 0.0001f` branch 369 (`+0x27`),
// `PIN_126660` for fraction and blend 221, existing `function_10e8e0` smoothstep 218 (same code), `word_flags_set` bit 9
// false in existing scan 218 (same code), `*value = *value + PIN_126660(...)` 218 (same code), `real clamped =
// PIN_126660(...); *value = *value + clamped;` 382 (`3333 B, al=41, mk=17`), value-returning `approach` 219 (`+
// s_decibels(0xc2800000ul)` floor 526, still hoists `0xc2800000` into EBP).
// Machine 3 review (GA r87): the 218 is a lead, not kept: the two-use `slot` append (count stored ahead of the
// element), `gain` read ahead of `portal` and `used` zeroed after `existing.count` are match-only orders, and with
// only the other parts (the iterator helper for both scans, the separate fade iterator, word_flags_set) the count
// is 527 (3305 B; HEAD 302 in the same screen). Body unchanged.
// M3 lane 16 r245 (reduced-image screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH
// each run; control 302): the gain expression reading `choice->portal` at each use (no portal local) 371 (+0x27); the
// gain loop testing `choices.count` directly (no `count = choices.count`) 790 (3302 B); one function-scope `index`
// shared by the target loop and the detail tail 305; re-measured the one-use level named ahead of the portal 296 (under
// the bar); the existing list and its count cleared ahead of the used words on this body 302; the used bit set ahead of
// the found index 302 (same code). Body unchanged.
// M3 lane 13 r209 (reduced-image screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH
// each run; control 302). Reading: retail forms the cube in the fraction's register (the square in XMM2 is copied for
// the x3 term only after the cube), so its cube term is evaluated first and the fraction dies into it; ours forms the
// square's x3 term first and the cube in place on the square, which is why the square (192) and the blend (136) rank
// above the fraction (128). Forms, each the same blend code (the +3 is the override loop's add operand order): the cube
// written `fraction * (fraction * fraction)` 305; a named square declared ahead of the fraction with the blend
// `square * 3.0f - square * fraction * 2.0f` 305, declared at the loop body's top 305, with the cube `fraction * square`
// 305; the square named at the blend with the cube `fraction * square` 305. Body unchanged.
// M3 lane GC r27 (16 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0
// and 0x14b240 all MATCH; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0, al=94, mk=59; body unchanged). On HEAD 302:
// direct `used[j >> 5] |= 1 << (j & 31)`, explicit OR-assign, and signed `long used[2]` 305 each (same `or [eax], edx`);
// `sq = fraction * fraction; fraction *= sq; sq * 3.0f - fraction * 2.0f` 305 and `-(f^3 * 2.0f) + f^2 * 3.0f` 305 (same
// blend code); `portal_path_fraction`-style uninitialised `fraction` + separate `blend` pin 691 (+0x27);
// `word_flags_set(&sound->flags, 9, true)` alone 307; `approach_angle`-shaped inline wrapper (`real delta = target -
// *value; approach_126660(value, delta, maximum);`) 305 (`mk=56`, snaps listener/cluster stores ahead of `subss [eax+8]`);
// `s_decibels(-64.0f)` in `loop_path_decibels` with `s_decibels(0xc2800000ul)` at new-target init 601 (+0x2e). On the
// match-only 218 iterator lead: `used` direct + `fraction *= sq` 218 (`al=48, mk=21`); `approach_angle`-shaped wrapper
// 215 (exact `3327/3327 B`, `al=49, mk=18`, matching listener/cluster schedule without shifting `1.0f` to `xmm6`; two
// remaining masked diffs at both inlined `0x188f90` starts come from `_ReadWriteBarrier()` in matched `0x188f90`);
// + `clamped` local `*value = *value + clamped` 384 (`3337 B, mk=19`); + `s_decibels(-64.0f)` new-target init 462
// (`fr=0x4e4`); all `s_decibels(-64.0f)` 633 (`fr=0x4e4`); `loop_path_decibels` `-64.0f` + init `0xc2800000ul` 594 (+
// `clamped` 593). Body unchanged.
// M3 lane GC r29 (19 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0
// and 0x14b240 all MATCH; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0, ins=936/928, al=106, mk=88; body unchanged). On
// HEAD 302: `loop_path_lerp` (`(portal, level, blend)` or `(blend, portal, level)`) 296 (`al=104, mk=78`, fixes early
// `choice->portal` load without a one-use local; under keep bar / one-caller helper, NOT kept); `s_static_stack<T, N>`
// `existing.push()` alone 467 (`3329 B, ins=928/928, mk=78`, splits `NONE` into `EBX` even with
// `data_iterator_next_inlined`; all 3 stacks appended through `push()` 972); `-(cube*2); += sq*3` 714 (`freg=xmm1`); new
// local `t = loop_path_pin(fraction, ...)` 617 (`pre-pin` in `XMM0`, `t` still `XMM2`); `loop_path_pin` macro and
// in-place `0.0f > fraction` `if` pin 302 each (same code); `fraction < 0.0f` `if` pin and `sq`/`cube` helpers 305 each;
// `smoothstep_inplace(&fraction)` 771; `range` before `fraction` 445; `s_decibels(0xc2800000ul)` at new-target init 517
// (`3304 B`, hoists `0xc2800000`). On the match-only 218 iterator lead (re-measured 218, `al=57, mk=34`): `loop_path_lerp`
// 221; reversed `+` in `approach` 218 (same code); `s_decibels(0xc2800000ul)` with early-return `loop_path_decibels` 579,
// pool-free `loop_path_start` 529, or `approach_angle` 529 (all hoist `0xc2800000`). Body unchanged.
// M3 lane GA r96 (22 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0
// and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): on HEAD 302,
// `blend -= cube_term`, `pool = g_4ed28c` local, pool-free `loop_path_start`, and plain `inline` decibel/linear/log
// helpers all tie 302; cube-first smoothstep (`cube_term = f*f*f*2.0f`, `sq` + `cube_term`, `f3` before `f*f`, and
// `loop_path_smoothstep` helper), separate scoped iterators, and `function_13cb40()` all 305 (fraction stays in XMM2,
// `0x100` stays in EBX); `endpoint` local without `portal` 371; `existing.count = 0; memset(used, ...)` 475 (+ two-use
// `slot` 472 at 3334 B); `loop_path_decibels(g_44a0b4)` init 533; `for (... && index == NONE)` 534; pointer target loop
// 535; inline Scan 1 `type == 0 && source != NONE` 538 (3305 B); `gain + decibels` override 590; plain `inline`
// `loop_path_start` 602 (3248 B, outlined); `for` Scan 1 637; Horner blend 670; direct `choices.count` loop 790. Body
// unchanged.
// M3 lane GB r96 (24 compiled untried fast trials across 3 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0 and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0, al=103, mk=68; body
// unchanged): reusing `fraction` for `blend` via `loop_path_pin` 305, `function_10e8e0` 305, cube-first `sq` 302 (on
// match-only 215 iterator lead, both tie 215); `if/else if` approach helper 453 (on 215 lead 461 at mk=24), direct
// `+= PIN_126660(...)` 501, diagnostic one-caller value-returning approach 282 (NOT kept: one-caller helper, regresses
// first_diff to +0x259 and al/mk to 127/72). Clean `data_datum_iterator_next_inlined` + `word_flags_set` bit 9 without
// match-only orders: `s_loop_path_existing::push()` returning `long *` 468 (3327 B, al=65, mk=35, puts NONE in EBX and
// matches `bit_vector_set` RMW; reused iterator 468, + `fraction` reuse 471, + `targets.push()` 447 at +0x27; void
// `push(long)` 527); `s_loop_path_existing()` ctor + `memset(used)` 459 (3304 B, al=70, mk=39, matches init/bit-scan
// pad); ctors on all 3 stacks 749 (+ `existing.push()` 852; on HEAD 851); `template<typename T, long N>` stack with
// `inline` `clear`/`push` outlines methods (`calls=12/5`, `fr=0x5e0`, 855 across all 6 pre/post-inc & memset forms).
// M3 lane 15 r208 (reduced-image screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, MATCH each
// run; control 302). Allocator reading of the blend block: the square ranks 192 (cost 16 in a block of six referenced
// values), the blend 136 and the fraction 128 (six blocks of two plus 72 in the blend block); retail's registers need
// fraction, then blend, then square, which no count of candidates in that block gives, and a forced-ranking search
// that drops the square to the bottom scores 315 (the blend first 315), so the fraction's register is not the ranking
// alone. Forms: the used words declared bare and cleared `used[0] = used[1] = 0;` 305; `= { 0 }` 302 (same code); the
// existing list declared ahead of the used words 302 (same code); the choice appended through
// `&choices.elements[choices.count++]` 796 (3334 B); the target appended the same way 626 (+0x27). Body unchanged.
// M3 lane GA r104 (22 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0 and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged):
// breakthrough on `0x18b60a` (`mov dword ptr [ecx+eax*8+0x10], 0xc2800000`): giving `loop_path_decibels` a separate
// `s_decibels result;` with `else result = decibels;` (matching `sound_portal_paths.cpp`) paired with
// `s_decibels(0xc2800000ul)` at new-target init emits the immediate `0xc2800000` store without hoisting `0xc2800000`
// into EBP (clean HEAD `507` at `3327 B, al=89, mk=73`; + `data_datum_iterator_next_inlined` without match-only orders
// `525` at `3305 B, al=71, mk=56`). On the held `218` iterator lead, this reaches **`al=35, mk=9`** (`321` positional
// from 1-insn shift at `0x18b772`, exact `3327/3327 B, fr=0x4e0, +0x2a6`, matching `0x18b60a`, Site 2 and the entire
// Site 4 + fade tail verbatim) with `real delta = target - *value; *value = *value + PIN_126660(delta, ...)` (plain
// `approach_126660` `325, al=45, mk=24`; `approach_angle` body `321, mk=16`; `clamped` local `+=`/`=` `322, al=36,
// mk=11`; no `delta` `388`; value-returning `approach` `389`, with `delta` `193`, with `clamped` **`147`** at exact
// `928/928` insns and `3327/3327 B, +0x259, al=80, mk=58`; pool local + `c280` `529`; no target ptr + `c280` `845`;
// early-return `loop_path_decibels` wrapped `640`; 1-arg pin + two-stmt blend keeping `g_44a0b4` `227` -- all NOT kept,
// resting on held match-only orders / one-caller helper and still blocked by `_ReadWriteBarrier()` in matched
// `0x188f90`). On HEAD `302`: `s_decibels result;` alone, compound `log10` `if`, 1-arg `loop_path_pin`, and two-stmt
// `blend` all tie `302` (same code); `choices.count < 2` + `choices.count > 0` `307`; `if/else` or ternary `level` +
// direct `choice->portal` `371`/`371`. Body unchanged at 302.
// M3 lane GC r42 (55 compiled untried fast trials across 5 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0 and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged):
// breakthrough on the blend block (`0x18b132..0x18b24c`), held as a patch: inlining `0x12aff0`'s exact body
// (`if (!(0.0001f > fabs(a - b))) t = (c - a) / (b - a); else t = (a > c) == flag ? 0.0f : 1.0f; if (t < 0.0f) ...`)
// via a `__forceinline` helper paired with two-use `real sq = fraction * fraction; sq * 3.0f - fraction * sq * 2.0f`
// (with `if/else if` or `loop_path_pin` blend, with or without `cube = fraction * sq`) puts `fraction` in `XMM0`, `0.0f`
// in `XMM1`, `sq` in `XMM2`, and emits retail's exact `mulss xmm0, xmm2; movaps xmm1, xmm2`, dropping `302 ->` **`288`**
// (`3327/3327 B, fr=0x4e0, +0x3d2`, first 258 insns / 978 B byte-exact; NOT kept: new one-caller helper in this file;
// writing the exact same statements inline with `distance`/`range`/`fraction`/`square` stays `302`/`305`, and helper
// without `sq` stays `302`/`305`; on `GA r104`'s held iterator+`s_decibels` lead it reaches **`mk=10`**, 915/928 insns
// byte-exact, leaving only 1 SIB order, 1 override add, 2 `0x188f90` barrier swaps, and 2 `approach` `addss` orders).
// Other trials on HEAD `302`: `blend` before `fraction`, `sq*3; frac*=sq`, `if/else if` `fraction` + `sq`/`cube` tie
// `302`/`305`; inline `blend` in `choice->gain` `335`; const-first nested cube / `frac = frac*sq*2` / cubic helper /
// `cube` before `blend` / `pin_inplace` `305` each; `range` before `distance` `448`; `no choice ptr` `618`; in-place
// `12aff0` `loop_path_pin` `620` (puts pre-pin `fraction` in `XMM0` then copies to `XMM2`); inline uninit `12aff0` `691`;
// Site 1 `current + PIN_126660` `817` (`3495 B`); `s_static_stack`/`s_static_flags` templates with `__forceinline`
// methods/ctors `891..917` (`fr=0x4e8/0x4ec`); clean `used` `memset` first + `data_datum_iterator_next_inlined` +
// `word_flags_set` bit 9 `522` (`520` with `s_decibels result` + `0xc2800000ul`, `mk=35`). Body unchanged at 302.
// M3 lane 15 r209 (reduced-image screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, MATCH each
// run; control 302). Symbol count (diagnostic): 1, 2 or 3 unused initialised locals at the top 302 (same code), 4, 5,
// 7, 9, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29 and 31 each 303, so no count moves the blend block or the register
// roles. Reading of the blend block: retail forms the square in a new register and the cube in the fraction's own
// (`movaps xmm2, xmm0; mulss xmm2, xmm0; mulss xmm0, xmm2`), ours the cube in the square's; the product's first operand
// is the higher ranked leaf, and the fraction outranks a named square only when it is an inlined helper's result.
// Retail's `fabs(-range)` is 0x12aff0's `fabs(a - b)` with a zero first argument, so the fraction is
// `function_12aff0(0.0f, range, distance, true)` expanded here. Forms, with 0x12aff0's seven callers and 0x21e230 in
// the screens (0x12aff0, 0x12a810, 0x12ac20, 0x12ad30, 0x192d70, 0x219f80, 0x21ece0, 0x220fd0, 0x21e230, MATCH unless
// named): that call with 0x12aff0's declaration as it is (inline, kept out of line) 831 (3258 B, a call); with the
// declaration line removed 814 (3270 B, still a call; 0x12ac20 55, 0x12a810 130, 0x21e230 6, 0x21ece0 99, and those
// four differ the same way with 0x18ae80's body untouched); with the declaration plain `inline` 305 (3327 B, expanded;
// 0x12ac20 113, 0x192d70 106, 0x21e230 117, 0x21ece0 289: it is expanded in them too); that with the square named and
// used twice (`square * 3.0f - fraction * square * 2.0f`) 291 (+0x3d2: the blend block is retail's; the same four
// callers lost). HELD lead 291: BLOCKED-BY 0x12aff0, whose out-of-line marker four matched callers need while retail
// expands it at this one site (the loop). Body unchanged.
// M3 lane GC r47 (25 untried compiled clean fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0 and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0, al=135, mk=59; body
// unchanged): `real level = inside ? choice->inside : choice->outside; real portal = choice->portal;` drops `302 -> 296`
// (`3327 B, al=133, mk=57`, -6 under keep bar and one-use `level`: fixes `choice->portal` load after `inside`/`outside`
// and `choice->tag` verbatim); `word_flags_set(&...->flags, 9, ...)` at both sites 304 (`al=133, mk=57`, target-only
// 307; combined with `level`/`portal` 298 at `al=131, mk=55`, fixing Site 2's bit-9 store order); `existing.count = 0;`
// ahead of `memset(used, 0, sizeof(used))` 475 (`al=131, mk=56`: matches retail's interleaved `xor edx, edx; mov
// [esp+0x2c], edx; mov [esp+0xec], 0; mov [esp+0x30], edx`; `memset` before `existing` 508, brace-0 after `existing`
// 302); `PIN_126660` with `sq`, override `decibels + gain` / `.value +=`, fade unary `-gain`/`-sound->gain`, build
// `sound` ptr for `range`, separate `existing.count++`, and target-loop `pool` local all tie 302; `PIN_126660` raw
// and inline ternary clamp + `sq` 305; direct `choice->portal` (subtracted, `portal +`, or `blend *`) 371 each;
// `if (inside)` split `portal` 592; override `gain + decibels` 590; new `pinned` local from `loop_path_pin` (with or
// without `sq`) 617; combo `level`/`portal` + bit-9 target + `existing`-first `memset` + `gain + decibels` 600
// (`mk=54`). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane 5 r309 (reduced-image screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, MATCH each
// run; control 302, aligned 103 counting nine trailing pad rows, register-masked 68; body unchanged). HELD lead 293
// (fast and plain, 3327 B, +0x2a6, aligned 69, masked 33; held as a patch): both pool scans through the existing
// data_datum_iterator_next_inlined with the one iterator reused, the existing list appended in the form of the two
// lists beside it (`existing.count++; existing.elements[existing.count - 1] = ...`), `word_flags_set(&sound->flags,
// 9, true)`, and the four approaches through the existing approach_angle, moved from 0x126660's file into the shared
// sound header (0x126660 still matches). No statement is reordered: with the count-first append the helper form
// keeps retail's length, NONE holds EBX over the target loop (no 0x100 hoist, register compares, retail's used-bit
// load / or / store), and only the positional score hides it. Its full check loses the layout flipper 0x24cf66 (and
// 0x41640), so main's body is back. Parts measured on the way (aligned / masked in brackets): the fade scan alone
// through the helper 302 (same code); both scans with a separate fade iterator and the count-first append 305 [76/44],
// that with word_flags_set bit 9 299 [71/39], that with the post-increment append 530 (3305 B); both scans with the
// iterator reused and the count-first append 302 [73/41], that with bit 9 302 [74/42]. On the separate-iterator 299
// form: the first scan's clear through `word_flags_set(..., 9, false)` 299 (same code); `memset(used, 0,
// sizeof(used))` in place 300; the existing count cleared ahead of that memset 377 [68/39] (retail's `xor edx, edx;
// mov [used], edx; mov [count], 0; mov [used + 4], edx` exactly); the existing list declared ahead of the brace-zeroed
// used words 299 (same code); the new target's floor as `s_decibels(0xc2800000ul)` 518 (3304 B), that with
// loop_path_decibels in the portal file's result-local shape 313 [66/36]; the append as `long slot =
// existing.count++; existing.elements[slot] = ...` 468 [63/33]; the four approaches through approach_angle 296
// [72/36], at the target loop's two sites only 296, at the fade scan's two only 302; approach_angle on main's body
// 305; approach_angle with the floor and the result-local shape 309 [56/27], without the floor 311, at the target
// sites only 316, with the first scan's clear through word_flags_set 313, with the count ahead of the memset 407
// [53/27]. On the reused-iterator form with bit 9: approach_angle with the floor and the result-local shape 294
// [58/30], that with the first scan's clear through word_flags_set 294 (same code), approach_angle at the target
// sites only 294 (same code), at the fade sites only 294 [64/36], no approach_angle 297 [67/39], approach_angle
// without bit 9 310 [61/32], approach_angle with the result-local shape alone 293, approach_angle alone 293 [69/33]
// = the held form. Composites with the match-only orders (separate fade iterator): slot append, count ahead of the
// memset, floor and result-local shape 331 [52/27], with the level named ahead of the portal 325 [50/25]; count-first
// append with those three 404 [58/33]; slot append with the floor only 315 [62/34]; slot append with the count ahead
// of the memset 227 [60/33]; the two-statement slot (`slot = count; count = slot + 1;`) with all three 328 [49/24];
// with approach_angle: count ahead of the memset 374 [63/30], slot and count ahead of the memset 218 [55/24], those
// with the floor 330 [49/25], with the level too 321 [40/16]. On that last composite 31 real rows differ and they are
// four causes: the blend block (0x12aff0's expansion, 21 rows), the `xor edx, edx` / `mov byte [ecx + 2], 3` order at
// both inlined 0x188f90 starts, the decibel approach's sum in the target loop (retail loads `current` from its home
// and adds the pinned delta to it, ours adds the home into the pinned delta) and the fade scan's first approach
// (retail adds the gain into the pinned delta and copies it back, ours adds in place); the first of those sums is one
// row short, so every row after it reads as different (321 positional for 31 real rows). Still BLOCKED-BY 0x12aff0.
// M3 lane GC r56 (24 untried compiled fast trials across 3 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0 and 0x14b240 (plus 0x1269f0, 0x126660 and 0x21b0e0 for approach_126660) MATCH unless noted; control 302
// at 3327/3327 B, +0x2a6, fr=0x4e0, al=103, mk=68). 302 -> 292 (-10; full check confirmed 292, 12632 matched, 0
// lost, 0x41640 and 0x1c4590 MATCH, 3327/3327 B, +0x2a6, fr=0x4e0, al=60, mk=35): both pool scans through the existing
// data_datum_iterator_next_inlined with the one iterator reused, count-first existing append, word_flags_set bit 9 in
// the target loop, memset(used, 0, sizeof(used)), loop_path_decibels in the portal file's result-local shape, and
// s_decibels(0xc2800000ul) at new-target init (matches NONE in EBX, bit_vector_set RMW, and immediate 0xc2800000 store
// without touching shared headers). Other untried trials: on HEAD 302, separate pre-pin t + sq 738 (+0x27), scoped
// if-pin t + sq 305, choice->portal subtracted inside ternary 371, portal local with blend * (...) or portal + (...) or
// 0.0f - range tie 302, count-first existing append on data_iterator_next_inlined 509 (+ bit 9 512), literal -64.0f in
// loop_path_decibels 581 (+ 0xc2800000ul init 586); on the reused-iterator form, memset alone 297 (al=67, mk=38; +
// result-local shape alone 297; + scan-1 word_flags_set bit 9 300; + existing.count before memset 374), both bit-9
// word_flags_set + result-local shape without memset 302. Shared approach_126660 (restored): *value = *value +
// PIN_126660(...) and reversed + tie 302 on HEAD (297 on memset form, all 3 other callers MATCH); clamped local ties
// 302 on HEAD (414 on memset) and breaks 0x126660 (80) and 0x21b0e0 (455); if/else if pin 405 (528 on memset) and
// breaks 0x1269f0 (61), 0x126660 (114) and 0x21b0e0 (8); direct PIN_126660 at all 4 sites on memset form 801. Still
// BLOCKED-BY 0x12aff0 and 0x188f90.
// HELD by machine 3: the 292 form above depends on three match-only forms (the split count-first append,
// memset in place of the zero initializer, and the result local in loop_path_decibels). The real forms alone (both
// scans through the existing data_datum_iterator_next_inlined, word_flags_set bit 9, and the immediate 0xc2800000
// store retail makes at new-target init) score 520 on a fast check, so the body stays at 302.
// M3 lane 8 r298 (reduced-image screen with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH
// each run; control 302 at 3327/3327 B, +0x2a6, al=103). Aimed at the approach sums retail keeps as value + pinned
// delta where ours adds the home into the pinned delta. Forms: the target's linear decibels named ahead of the
// approach (`real goal = loop_path_linear(target->decibels);`) 302; the decibel change named ahead of the approach 302;
// the fade scan's gain read ahead of its step 385 (al=223); the fade approach through a one-use pointer to sound->gain
// 302; the fade change (0.0f - sound->gain) named ahead of the approach 302. All 302 forms give the control's code.
// Body unchanged.
// M3 lane 7 r292 (fast screens; control 302 at 3327/3327 B; 78 rows differ once aligned with stack offsets masked,
// 45 with registers masked too): the existing element read at each use with no candidate local 469; the first scan
// clearing bit 9 through word_flags_set 305; the existing append as a store then a separate count increment 302 (same
// code); the target's tag named once for the search and the start 515 (3307 B). Reading of the target loop: the
// second inlined start (outside the loop) sets bit 8 with retail's `or byte [ecx + 5], 1`; only inside the loop does
// this build hoist 0x100 into EBX and set it with a word OR, and the NONE stores of that expansion then take a local
// ESI, where retail hoists NONE into EBX for the whole loop. Body unchanged.
// M3 lane 16 r257 (fast screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH each
// run; control 302 at 3327/3327 B, +0x2a6). Aimed at the target loop's tail, where retail loads the audible flag ahead
// of the bit-9 store and the listener and cluster ahead of the gain approach: the choice loop's target append as
// `&targets.elements[targets.count++]` 626 (first +0x27); the listener and cluster stores between the bit-7 and bit-4
// sets 302; the source store ahead of the gain approach 503; the audible test named once ahead of the bit-9 set 302;
// in the fade scan, the gain approach ahead of the decibel approach 389. Body unchanged.
// M3 lane 6 r312 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH each run;
// control 302 at 3327/3327 B, +0x2a6, aligned 103). Aimed at the fade scan's gain approach, where retail loads the
// gain, adds the pinned delta to it and stores it back while ours adds the gain into the delta: the gain copied into a
// local for the approach and stored back 296 (first difference +0x259, aligned 127: the load is hoisted ahead of the
// pin instead, a steering local, not kept); the approach's change as `-sound->gain` 302 and the decibel change as
// `-gain` 302 (same code each, re-measured on this body); in the target loop the listener and cluster stores ahead of
// the bit-9 set 312; re-measured on this body: the flag test as `!(sound->flags & 0x200)` 525 (3312 B) and the gain
// read ahead of its step 385. Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged.
// M3 lane 15 r218 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH each run;
// control 302 at 3327/3327 B, +0x2a6, aligned 103). Both starts through the existing 0x18a5a0 (`function_18a5a0(tag,
// NONE, gain)`, the body loop_path_start copies) 705 (3149 B: it stays a call, as its other callers have it, where
// retail expands it here); the fade scan's done flag set through `sound` instead of the pool lookup 555 (3290 B: retail
// looks the datum up again there, as main's body does); the blend's degenerate-range test spelled as 0x12aff0 spells
// it, `!(0.0001f > fabs(0.0f - range))`, 302 (same code); the target's gain in a two-use local for the start and the
// gain approach 535 (3305 B); the target's step in a two-use local for both approaches 513 (3302 B). Still BLOCKED-BY
// 0x12aff0 and 0x188f90. Body unchanged.
// M3 lane 6 r314 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH each run;
// control 302 at 3327/3327 B, +0x2a6). Reading: inside the target loop this build keeps 0x100 in EBX for the inlined
// start's bit-8 set (a word OR from the register) where retail keeps NONE in EBX for the whole loop and sets the bit
// with a byte OR, as both builds do at the detail start. Forms: the fade scan's gain approach written out in retail's
// sum order (`sound->gain = sound->gain + PIN_126660(...)`) 305; the target loop's gain approach written out the same
// way 455; the existing list declared and cleared ahead of the used words 302; the used bit set ahead of
// `index = candidate` 302; both iterators' index set ahead of their pool 302. Still BLOCKED-BY 0x12aff0 and 0x188f90.
// Body unchanged.
// M3 lane 13 r228 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x14b240 and 0x2197b0, all MATCH
// each run; control 650 at 3247 B, frame 0x4e4, +0x2). Cause of the rise from 302: the -64 dB floor became a plain
// record defined outside whole-program optimization, and this build now treats it as unchanging: it loads the floor
// into one XMM register once and keeps it (5 loads, one register more), where retail reloads it into XMM4 after each
// store through the pool (14 loads). The floor's earlier form (the decibel type with its constructor, defined with
// the 0x2197f0 functions) gives that reloading again: 302 at 3327 B with 0x2197b0 still MATCH (held as a patch; it
// undoes the read-only placement, the maintainer's call). Kept: the new target's initial level stored as the -64
// bit constant, as the pin above does and as retail stores it (`mov dword [...], 0xc2800000`, no floor load), 650 ->
// 639 (3218 B, frame 0x4e0, first +0x259). Forms: the four floor reads in the two decibel helpers as the -64.0f
// literal (0x18d730's spelling) 639 (same code: the literal is held as well); the record and its declaration
// non-const (diagnostic) 639; the pin's floor bound to a const reference first 615 (a steering local); the gain
// helper in 0x2197f0's one-else shape 674. On the earlier floor form the kept constant store costs 302 -> 517 (the
// reloads are then retail's, but the constant is hoisted into EBP): drop it with that patch.
// At +0x259 unity takes XMM6 for XMM5. The read-only floor still has five reads for fourteen and its bits take EBP.
// Shared unity 825. Decibel comparisons in the pin 653, on the raw log 582 (frame 0x4e4), with typed results 745,
// also in the pin 784. Silence as the initial log bound 707, clipping in the result 644, one final pin 839,
// loop_path_pin or PIN_126660 on the typed log 606/654. Scalar gain and log pins separately or together 639.
// On this floor the datum walks and paired word_flags_set bit 9 each or together give 639. The separate pin
// result restores the immediate store at 581, with both walks and flags 610. Direct selection 769, early returns
// 727. NOT kept: result local, type, combined changes or larger frame.
// M3 lane 13 r229 (H2M_FAST with 0x18bb80, 0x2195f0, 0x2197b0, 0x2197f0 and 0x219650, all MATCH each run; control
// 639). Cause: with the floor still in read-only data, this build reloads it after each store through the pool, as
// retail does, once its address is taken anywhere in the program. The floor bound to a const reference in both
// decibel helpers 521 (3304 B, +0x2a6, frame 0x4e0, the -64 bits again hoisted into EBP), in the clamp helper only 517,
// in the log helper only 521; each with the new target's level stored from the floor 361/360/361 (3327 B, first +0x2,
// frame 0x4e4: the stored level passes through a stack temporary where retail stores the immediate). The reference
// only in 0x2197b0 (still MATCH) gives 517 and 360 the same way. With that address taken, the level stored as
// `-64.0f` 595, as `s_decibels(-64.0f)` 592, into its value as `-64.0f` 541, as the floor's value 508. The references
// are steering locals (match-only), so none is kept; still needed: a natural form that takes the floor's address,
// plus a constant store that is not hoisted. Body unchanged.
// M3 lane 6 r317 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH each run;
// control 639 at 3218/3327 B, +0x259). Reading: all 34 of retail's references to the floor's word are memory operands
// (14 in this body), none an immediate address, and the word sits in read-only data like the 1.0f this body loads
// for unity, so whatever took the floor's address in retail was inlined away. At +0x259 this build holds the floor
// in XMM5 from the fraction loop on, and unity moves from retail's XMM5 to XMM6 and the fraction from XMM0 to XMM2.
// Forms: the log helper's gain clamp through the file's loop_path_pin 639 (same code); the decibel pin as one
// conditional expression 769 (3391 B, first +0x2); the inside gain as one conditional return 790; the decibel pin
// taking its level by const reference with a return per arm 728 (3247 B, first +0x2e); the linear helper without its
// pinned local 639 (same code). Body unchanged.
// M3 lane 8 r311 (reduced-image screen with 0x18bb80, 0x2197b0, 0x2195f0 and 0x2197f0, all MATCH each run; control 639 at
// 3218/3327 B, +0x259). Retail's 14 floor loads follow one pattern: the floor is held in XMM4 from +0x4be and loaded
// again right after every store through the sound pool, as for a global whose address has been taken; ours holds it in
// XMM5 from the top, which is also what moves unity to XMM6 and the fraction to XMM2 at +0x259. In retail's read-only
// data each of the three -64 copies (0x44a0b4, 0x44a23c and 0x44f710) sits in its own run of constants
// (ln 10, 0, -64, ln 2), like a header's named constants copied per file. Forms: the log helper's raw clamp written
// through the file's loop_path_pin, `loop_path_pin(raw, floor, 0.0f)`, 639 (same code); that with loop_path_pin's
// parameters `real const &` 518 (3304 B, first +0x2a6: the floor is then reloaded after each pool store as retail, the
// early rows agree up to the fraction's register, but the -64 bits are hoisted into EBP in the target loop where retail
// holds 0xfdff there); only the bounds by const reference 518 (same code); with the gain clamp through it as well 520
// (3305 B); the first with the new target's level stored from the floor 361 (3327 B, first +0x2, lane 13 r229's
// lead). Not kept: the reference parameters are a type picked by score and only take the floor's address (a lead for
// whoever finds the code that took it in retail). Body unchanged.
// M3 lane GB r122 (14 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH each run; control 639 at 3218/3327 B, +0x259, al=225,
// mk=100): KEPT 639 -> 302 (-337 pts, confirmed by full plain check: 12665 matched, 0 lost, 0 other functions changed,
// exact 3327/3327 B, +0x2a6, fr=0x4e0, al=103, mk=70): derived s_decibels from s_decibel_constant with a converting
// constructor `s_decibels(s_decibel_constant const &)` in include/unknown_21e230.h and initialized the new target's
// decibels from g_44a0b4. Keeps g_44a0b4 in read-only data in sound_level_constants.cpp (no dynamic initializer) while
// restoring all 14 retail reloads into XMM4, pool=EDI, 0xfdff=EBP, targets=EBP, and g_4e0348=EBX without any steering
// reference local or cast. Other untried trials: s_decibel_constant conversion to real on 0xc2800000ul 517 (3304 B,
// +0x2a6, al=185, mk=85), with floor init 357 (3327 B, +0x2, fr=0x4e4, al=102, mk=69), with result-local pin 507
// (3327 B, +0x2a6, al=95, mk=66, emits immediate 0xc2800000 store); s_decibels `<` operator on s_decibel_constant on
// 0xc2800000ul 518, with floor init 358 (fr=0x4e4), with 3-return pin 643, with result-local pin 511 (al=99, mk=69);
// derived s_decibels + `<` operator with floor init 303 / with 0xc2800000ul 518; s_decibel_constant `>` operator 518;
// on 639 base: inlined override gain call 639, direct detail slot index 642, 3-return pin 727. Still BLOCKED-BY
// 0x12aff0 and 0x188f90.
// M3 lane GB r124 (24 compiled untried clean fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0,
// al=103, mk=68; body unchanged): adding 0x188f90's flag bitfield union to s_loop_path_datum ties 302 for bits 0/1 only,
// scores 504 (3327 B, fr=0x4e0) for bits 9/7/4 or all bits (puts NONE in EBX and drops the 0x100 hoist, matching
// `or byte [ecx+5], 1`, while packing bits 9/7/4 into one shift/mask RMW), 522 for bit 9 only, and 525 with fade
// `(sound->flags & 0x200) == 0`; direct `used[j >> 5] |= 1 << (j & 31)` 305; `0.0f > fraction` + fade `!(bool)((flags >> 9) & 1)`
// 305; `s_decibels const &` on loop_path_decibels and loop_path_linear 303; `s_decibels decibels` assigned from g_44a0b4
// in loop_path_logarithmic with s_decibels(0xc2800000ul) new-target init 592 (3298 B; emits immediate 0xc2800000 store
// without hoisting into EBP while integer-copying decibels in the override loop; with g_44a0b4 init 531, + result-local
// pin 604, + `const &` helpers 592); `s_decibels(g_44a0b4) > decibels` (or `.value`) inside loop_path_decibels adds a
// stack temporary (`fr=0x4e4`, `+0x2`, 693..779 across `0ul` / `g_44a0b4` / log / result-local / datum-iterator forms);
// reused data_datum_iterator_next_inlined (data_iterator.h) with post-increment existing append (no match-only forms) 527
// (3305 B, al=78, mk=45, NONE in EBX; + word_flags_set bit 9 530; + flag_bits 9/7/4 510). Still BLOCKED-BY 0x12aff0 and
// 0x188f90. Body unchanged at 302.
// M3 lane 16 r268 (H2M_FAST with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0 and 0x14b240, all MATCH each run;
// control 302 at 3327/3327 B, +0x2a6, aligned 103, register-masked 68). The r309 lead without its approach helper
// (that helper is file-local to a file other lanes hold this round): the existing datum-iterator helper on both pool
// scans with the existing list appended count-first 302 (aligned 73, masked 41, same length, first difference
// unchanged); that with the bit-9 set through word_flags_set 302 (74/42); the count-first append alone 509 (3334 B);
// the bit-9 set alone 307; the iterator form with the target loop's decibel change named ahead of its approach 302
// (73/41, the same code: a named change does not give the helper's sum order). The two scans share one iterator, so
// either scan alone does not compile. Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged.
// F574. portal_path_fraction gets XMM0 before limiting but XMM2 after it. Original cubic or function_10e8e0
// 617, square 621, cube 616, blend limited in place 617, range local 763, distance or both 621. real_pin
// on both limits 305, with square 302. interpolate_real fixes the portal load at 296 (below threshold),
// with portal local 302, with real_pin 299 or 296 with square. Static fraction on choice or sound 617,
// in place 769, raw 771, whole blend 305. On distance and range 762/389/392/448.
// word_flags_set at start and stops 305, also both bit-9 writes 308. With interpolate_real 299/302,
// bit-9 set alone 301, both bit-9 writes 298. With interpolate_real, data_datum_iterator_next_inlined
// on first or both scans 521 (NONE in EBX, 3305 B), fade only 296. Both scans, bit 9 set, count-first
// append 293/296 for separate/shared iterators, memset first 294/291. Count before memset and saved
// post-increment index 221 either way, old index for both count and element 221/218. NOT kept: order.
// On 218, separate clamp result and immediate floor 527 (+0x259, floor hoisted). Typed floor in clamp
// result 528 (immediate store and XMM4 loads recovered, extra EDI load), on input 529, direct return 566.
// Start log at floor 577/614, test initial level 659/657, typed zero case 704-706, early return 656, one limit
// 766/765. portal_path_linear_gain 533, portal_path_decibels_pin or both 581 (immediate 589/596).
// loop_path_pin on decibels 700-701, with interpolate_real 694-695 (frame 0x4e4), log limits alone 296.
// Static fraction assigning the limited value before returning, with named square and loop_path_pin or
// PIN_126660 on the cubic 288/291 (+0x3d2), bound returns same, limiting in place 769. Add interpolate_real
// 282/285 (+0x658 on 282), direct return 617. In the loop or nested scope 299, original products or
// function_10e8e0 296. On 218 the static fraction and square give 204/207, on separate iterators with saved
// index 207/204, with the mask first 277/229. On 204 a static conversion and step 500, gain step 207,
// both 503 with or without named changes. In loop_path_pin with the square, without/with interpolate_real,
// lower exit or three returns 305/299, upper or lower assigned 390/384, two or three result cases 291/285,
// mutable result 769/774. Ternary result alone 620, with square 291, on 218 or 221 with square 207/205.
// NOT kept: one-use result, one-caller helpers and order. The 204 held as a patch needs the static fraction,
// split append and count before memset. 3327 B, first jump distance at +0x697, then both starts, immediate
// floor and gain updates. Body unchanged.
// M3 lane GB r128 (19 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH throughout; control 302 at 3327/3327 B, +0x2a6,
// fr=0x4e0, al=103, mk=79; body unchanged): on HEAD 302, an inline append method on s_loop_path_existing, explicit pointer
// OR-assign on `used[j >> 5]`, `loop_path_start` storing `gain` ahead of `flags |= 1`, and `word_flags_set` bit 0 in
// `loop_path_start` all tie 302 (same code); `word_flags_set` bit 1 at both stop sites 305; direct `range` (no `range`
// local) 718 (+0x27); direct detail slot (no `index` local) 416 (al=99, mk=75); `if/else if` fraction pin with
// `sq`/`(fraction * sq) * 2.0f` and direct `choice->portal` 371 (+0x27); inline 0x12aff0 + smoothstep helpers with
// `level` and direct `choice->portal` 371 (+0x27); direct `PIN_126660` at the two decibel approaches only 821 (3498 B,
// fr=0x4e4); `loop_path_decibels` assigning `g_44a0b4` directly 583 (3307 B), or `s_decibels(g_44a0b4)` with
// `s_decibels(0xc2800000ul)` at new-target init 645 (3305 B; keeps XMM4 floor reloads and emits immediate 0xc2800000);
// dropping the final `loop_path_decibels` clamp inside `loop_path_logarithmic` 823 (3171 B, fr=0x4dc, proving retail
// clamps twice); plain-real clamp inside `loop_path_linear` 609 (3312 B, fr=0x4e8); clean `data_datum_iterator_next_inlined`
// with post-increment `existing` append (no match-only orders) + `word_flags_set` bit 9 at both sites 527 (reused or
// separate iterator, 3305 B, al=76, mk=54, NONE in EBX), with outer datum pointers 527, with direct `used[j >> 5] |=`
// 530. Diagnostic on the match-only datum-iterator composite with `s_decibels(0xc2800000ul)` init: 527 (3247 B, +0x259,
// al=75, mk=33; + inline 0x12aff0 and `sq` 516, al=57, mk=20), showing that on HEAD's `s_decibel_constant` g_44a0b4,
// replacing the new-target `= g_44a0b4` assignment removes the sole `const &` use of g_44a0b4 and collapses its 14 XMM4
// reloads to 5 in XMM5. Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// For distance and cubic limits, original products / shared square / square with interpolate_real,
// clamp_2e9e0 and pin_unit each 771/769/774, clamp_11ea30 305/302/296. With the square, the
// distance limit alone gives 769 for either of the first two (early XMM3 zero, 3302 B), 774 with
// clamp_2e9e0 and interpolation. Only the cubic through clamp_2e9e0 gives 302.
// At both limits without/with interpolate_real, particle_clamp_175430 305/299 or 302/296 with the
// square. With pinned_real 620/620 or 291/285 with the square. The 291 gets the distance in XMM0
// and square in XMM2, the 285 also gets the portal load. First difference then +0x578 at the
// override add. NOT kept: combination. The 285 held as a patch needs both the clamp and square,
// neither gains alone. Interpolation alone saves six.
// channel_pin_gain at the decibel limit 979, on raw log 1073, final log 898, both 957.
// channel_linear_gain 1045, with the final log limit 973 or both 1027. All have 12 calls for 5.
// flag_set on the used word 302, also word_flags_set on both bit 9 writes 304. With both datum
// scans 527 either way (NONE in EBX, 3305 B). All still OR directly into memory.
// Limiting only the quotient through clamp_2e9e0, pin_unit and clamp_11ea30 with original products
// or shared square 450/453, 450/450 and 417/417. All get XMM0 but clear XMM3 before division.
// Accumulating the blend from the square 305, with interpolate_real 299. Body unchanged.
// M3 lane GD r70 (13 compiled untried fast trials + 2 repros with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0,
// 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH every run, 0 caveats; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0,
// al=103, mk=70; body unchanged): on HEAD 302, removing the override `gain` local (`+=` or `+`), a 3-use `long *slot`
// detail pointer, and `if (choices.count == 2) break;` all tie 302 (identical 3327 B code); constant-first cubic
// (`3.0f * (f*f) - 2.0f * (f*f*f)`) 305 (3327 B, al=106); flat `existing_count` / `existing_elements[64]` array 546
// (3327 B, fr=0x4dc, +0x2, al=98, mk=62); `loop_path_decibels` assigning `g_44a0b4` directly with `s_decibels(0xc2800000ul)`
// new-target init 644 (3305 B, preserves all 11 `xmm4` loads and emits immediate `0xc2800000` at init while replacing the 7
// clamp immediates); both `loop_path_decibels` and `loop_path_logarithmic` assigning `g_44a0b4` with immediate init 600
// (3297 B, 3 `xmm4` loads); `s_decibels decibels` in `loop_path_logarithmic` with immediate init (592 repro; + `g_44a0b4`
// init 531 repro) combined with `word_flags_set` bit 9 at both sites 594, with `real level` before `portal` 586, and with
// `data_datum_iterator_next_inlined` (shared or separate iterator, bit 9 on set / both) 646/646/640 (3287-3291 B, al=197,
// mk=98-101). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// F588. function_10e8e0 on the limited distance directly 617, with interpolate_real on the result 296
// or nested 321. With pinned_real before function_10e8e0 620 separate or nested. Limiting only the
// quotient with pinned_real 417 (same with square, separate distance or function_10e8e0), field reads 741.
// pinned_real on distance alone 620, with the shared square 291 (+0x3d2), also interpolate_real 285
// (+0x578). NOT kept: the clamp and square need each other. bit_vector_fill before the count 508/526
// with record/datum scans, after 475/459. memcpy at the post-increment append 506/471, also both
// bit-9 writes through word_flags_set 468. On 285 with the later fill, two data_datum_iterator_next_inlined
// scans and word_flags_set on the active bit, a saved slot, post-increment slot or index copy each give 207.
// Working levels for both gain updates 282 (one read where retail reads twice), named changes at all
// four approach_126660 calls 302. On 207 these give 381/204. A target-based helper calling approach_126660
// or limiting changes with pinned_real 198, returning the sum 384 with or without a separate change.
// NOT kept: order and one-caller helper. The 198 held as a patch needs the count before the fill and a
// split append. First difference at +0x697 (jump distance), then both starts, the 0x18b60a store and gain sums.
// Typed minimum in loop_path_logarithmic 558, with immediate floor 672, typed output 631, typed raw
// comparison 723. On 207 the minimum, separate clamp result and immediate 605. s_decibel_constant output
// 646/646 with global/immediate floor, also raw 692, plain input to loop_path_decibels 647, separate
// result 609. On 198 a separate clamp result and immediate floor 514. Body unchanged.
// M3 lane GC r71 (36 compiled untried fast trials across 3 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH every run; control 302 at 3327/3327 B, +0x2a6,
// fr=0x4e0, al=106, mk=88; body unchanged): on HEAD 302, toggling `__forceinline` vs `inline` on `loop_path_pin`, the
// three decibel helpers, or the four small accessors, dropping `pinned` in `loop_path_linear`, `loop_path_pin` in
// `loop_path_logarithmic`, a POD struct wrapping `used`, and converting the query, repair, choice-build, override, or
// target loop to `while` all tie 302 (identical 3327 B code); negated `!(fabs(gain) < 0.0001f)` fade swap 298 (-4,
// under keep bar, worse al=117/mk=99); `__forceinline loop_path_pin` + `sq`, hoisted override attenuation, `muted`
// after scales (+0x17c), 5-use repair first-choice pointer, and 3-return `loop_path_pin` without `sq` all 305;
// re-reading the detail slot on 302 419 (al=105); `used` cleared by a 2-step `for` loop 505 (3327 B, al=99, mk=84);
// fade bit-9 `== 0` test 522 (3312 B); existing search `&& index == NONE` without `break` 534 (3334 B); single target
// datum lookup across new-target floor and update 567 (3289 B); a POD post-increment method on `s_loop_path_existing`
// 506 (3334 B, fr=0x4e0, al=79, mk=63: emits retail's exact slot-save/inc/store append and load-or-store used bit,
// but taking `this` on `existing` with `data_datum_iterator_next_inlined` grows the frame to 0x4e8: 579/579 reused
// with/without bit 9, 413/476 separate, 572/577/470 with the `used` loop); a shared POD stack template across all
// three lists 861/942 (with `data_datum_iterator_next_inlined` 959/972, fr=0x4e8). Still BLOCKED-BY 0x12aff0 and
// 0x188f90. Body unchanged at 302.
// M3 lane GC r74 (16 compiled untried fast trials with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0, 0x2197b0,
// 0x2197f0, 0x219650 and 0x14b240 all MATCH every run; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0, al=103, mk=68;
// body unchanged): on HEAD 302, `portal` subtracted inside the ternary, `s_loop_path_target &` reference in build,
// direct `.value +=` in override, separate `used[0] = 0; used[1] = 0;`, two-return `if` in `loop_path_source`,
// 3-branch `if/else if/else` raw clamp in `loop_path_logarithmic`, `if (index == NONE) continue;` inside the start
// arm (dropping the second `if`), nested `if (source != NONE)` in the fade scan, and a 2-use `detail_sound` pointer
// in the detail tail all tie 302 (identical 3327 B code); `if/else if` value clamp in `loop_path_logarithmic` 314
// (`al=120, mk=83`); `if (i == 0)` for `target->audible` 464 (`+0x27`); `>=`/`<=` and upper-first `loop_path_pin`
// 648/649 (`+0x27`); `s_decibels(g_44a0b4).value` in `loop_path_logarithmic` with `s_decibels(0xc2800000ul)` init
// 722 (`3282 B, fr=0x4e4`; + result-local pin 660 at `3332 B, fr=0x4e4`); reversed `target->tag == ...` in the search
// loop 281 (`3327 B, al=90, mk=52`, clobbering `EBX` in the search loop drops the `0x100` hoist and emits retail's
// `used` load/or/store, NOT kept: flipped compare, emits `cmp ebx, [pool]` vs retail `cmp reg, [ebp]`). Still
// BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GA r138 (16 compiled untried single-file fast trials with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840, 0x2195f0,
// 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH every run, 0 caveats on 0x18ae80; control 302 at 3327/3327 B,
// +0x2a6, fr=0x4e0, al=104, mk=71; body unchanged): on HEAD 302, 1-argument `loop_path_get(index)` reading `g_4ed28c`
// inside, byte-offset `loop_path_get` (1-arg or 2-arg), nested `if (candidate != NONE)` in the existing search loop,
// `20.0f * (real)log10(value)` in `loop_path_logarithmic`, `word` bitfield union on `s_loop_path_datum` for bits 0/1
// with `TEST_FIELD_BIT` bit-9 read in the fade scan, pre-increment on all `for` loops, `s_loop_path_override const *`
// with a target pointer in the override loop, and `(fraction - 0.0f) / (range - 0.0f)` with `!(0.0001f > fabs(0.0f -
// range))` and `0.0f > fraction` all tie 302 (identical 3327 B code); explicit `used[j >> 5] = used[j >> 5] | ...` 305,
// `(double)scaled * 2.3025851f` in `loop_path_linear` 305, ternary `loop_path_fade_time` 359 (`+0x27`), bitfield union
// on bits 7/4 only 502, zero-fill macro on `used` 508 (`al=102, mk=70`), early-return `loop_path_start` 565
// (`3280 B`), and complemented `sound_inside_gain` 742 (`3302 B, +0x27`). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body
// unchanged at 302.
// F598. The distance still takes XMM2 at +0x2a6. portal_path_fraction and interpolate_real with
// function_10e8e0 or the local cubic 617 (XMM0 only through division), nested 770. function_2922b3
// on distance, both limits or both with square 771/771/769, on log input or both log limits 314/315.
// function_22aff2 on distance, both limits or log input 305/305/302. function_22aff5 unresolved.
// s_tag_reference links or a location view at +0x14 302. byte_flags_set on low flags 454, active
// set 510, both 525, also the clear 525. data_find_index with data_datum_iterator_set_current
// on first or both scans 527/530 (NONE in EBX, 3305 B), both with data_next_absolute_index_inlined
// 305. data_datum_index walking by handle 616/737 or by slot 596/659 for first/both scans.
// loop_path_get returning NULL for NONE at search, both tag tests, start, level update or all
// 533/538/534/547/558. s_decibel_constant at pool +0x10 632 (six floor reads), immediate constructor
// or encoded word 639 (five reads). Plain level in choices 305, targets 302, all three 629, also
// loop_path_linear input 632. Body unchanged.
// F608. Still XMM2 at +0x2a6. function_184443 on distance or both path limits 305, on log limits 302.
// render_clamp_156b60 on distance/cubic/both 305/302/305. sound_real_equal on range/fades/all 305/306/303,
// real_is_tiny on all 303. interpolate_linear from 0x219880 296, animation_scale_interpolate 299. Both
// recover the portal read at 0x18b263, below the keep threshold. pin_rate_220e00 on levels/gains/both
// 302/304/304. decibels_pin_bits on linear input 594, log output 505, raw log 868, both
// conversions 646 or all three 826. None gives the immediate at 0x18b60a.
// Slot and salt view of existing handles 511 (movzx for mask), missing handle as NONE tag 547. Typed
// sound table, looping_sound_get, flag5 through the state record, disk and owner fields or counted sound
// block 302 each. function_13d8b1 on first/fade/both scans 527/302/530 (first puts NONE in EBX, 3305 B),
// score_next_entry 513/305/513. Used bit via function_1dfaa0, location_entry_activate or function_0bfe20
// 533/305/302. function_0bfe40 on audible and muted 414, bit 9 writes 308, starts and stops 306, low
// bits 418, fixed writes 305, all writes 455. Only the last recovers the fade add at 0x18ba9f,
// one row late. Body unchanged.
// M3 lane GC r83 (15 compiled untried single-file fast trials with all 9 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 MATCH every run, 0 caveats on 0x18ae80; control 302 at
// 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): typed 0x24-byte `s_bsp3d_disk *portals` replacing raw `* 0x24`
// offsets, De Morgan `target->audible`, dropping `scaled` in `loop_path_linear`, and fade `!(bool)((sound->flags >> 9)
// & 1)` without `(dword)` cast all tie 302 (`3327 B, fr=0x4e0`); 3-use `long &detail_slot` reference 305 (`3327 B`);
// detail ternary + nested `if (index != NONE)` 449 (`3311 B`); explicit `if/else` for target bits 7 and 4 454 (`3334 B`);
// direct `type == 0 && source != NONE` without `loop_path_source` 538 (`3304 B`); guarded hoisted override `gain` 623
// (`3302 B, +0x2e`); `decibels.value = 0.0f` upper clamp in `loop_path_decibels` 638 (`3331 B`); `if (value > 0.0f)` in
// `loop_path_logarithmic` 640 (`3295 B`); factored smoothstep `f * f * (3.0f - f * 2.0f)` 670 (`3327 B, +0x27`);
// combined repair mask `sound->flags & 6` 756 (`3302 B`); duplicate `if/break` loop 940 (`3302 B, +0x16`); fade
// `fabs(0.0f - gain) < 0.0001f` 263 (`3327 B, +0x2a6`, NOT kept: inserts a spurious `fchs` retail does not have, only
// re-aligning the 1-insn `approach_126660` shift). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane 6 r322 (reduced-image screens with 0x18bb80, 0x188f90 and 0x18a5a0, MATCH each run unless noted; control 302
// at 3327 B, +0x2a6). Forms: the looping-sound flag bits declared as byte bitfields (bit 8 then a byte op, no 0x100
// constant) 300 (0x188f90 4, 0x18a430 53, 0x18a4d0 31, 0x18a530 61, 0x18a5a0 9, 0x18a600 29, 0x18a6c0 24, 0x18a750
// 20 and 0x18a7b0 299 lost: not kept); the portal read at both uses of the choice blend (no portal local) 371 (+0x27);
// the fade scan's silent flag set through the iterated sound 555 (3290 B); the new target's floor as `s_decibels(-64.0f)`
// 593 (3263 B, +0x2); the level approach in a block of its own 302 (same code: the target source and listener loads
// still follow the gain store, where retail loads them ahead of it). Body unchanged.
// M3 lane 2 r232 (fast screen with 0x18bb80, 0x188f90, 0x18a5a0 and 0x2197b0, MATCH each run; control 302 at 3327 B):
// retail bumps the existing list's count before it stores the element (ours stores the element and reads the count
// again) and sets the used bit as a load, `or` and store (ours an `or` into memory). Forms: the slot taken as
// `long slot = existing.count++;` ahead of the element store 506 (3334 B); the used bit written in place as
// `used[j >> 5] |= 1 << (j & 31)` 305; `existing.count = 0` ahead of the used words' initialiser 302 (same code); the
// count bumped first and the element stored at `count - 1` 509 (3334 B); the first and third together 506 (3334 B).
// Body unchanged.
// M3 lane GA r154 (20 compiled untried fast trials across 2 batches with 0x18bb80, 0x188f90, 0x18a5a0, 0x16b840,
// 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 all MATCH every run, 0 caveats on 0x18ae80; control 302 at
// 3327/3327 B, +0x2a6; body unchanged): `loop_path_pin(raw, g_44a0b4.value, 0.0f)`, single lower-first ternary for raw
// log clamping, fade `0.0001f > fabs(gain)`, pointer-taking `loop_path_fade_time(s_loop_path_sound const *)`, and
// `g_4e3b44[override_tag & 0xffff].bytes` all tie 302 (`3327 B`); shared `s_loop_path_datum *sound` across both scans
// with `&= 0xfdff` 305 (`3327 B`); `fabs(definition->fade_time) >= 0.0001f` 365 (`+0x27`); `fabs(-range) >= 0.0001f`
// 440 (`+0x27`); ternary `detail = primary != NONE ? ... : NONE` alone or with pointer `loop_path_fade_time` 449
// (`3311 B`); `decibels > g_44f70c` in `loop_path_decibels` 521 (`3335 B`); fade `(((word)sound->flags >> 9) & 1) == 0`
// 522 (`3312 B`); `data_datum_iterator_next_inlined` on the first scan only 527 (`3305 B`); override
// `&targets.elements[targets.count++]` with `.bytes` 543 (`3327 B`); new-target `decibels = g_44f710` 602 (`3246 B`,
// `+0x259`, drops `g_44a0b4` `const &` reloads); `loop_path_decibels` assigning `g_44f710`/`g_44f70c` 609 (`3327 B`);
// `!(fabs(range) < 0.0001f)` without unary minus 717 (`+0x27`); `loop_path_logarithmic` early
// `return loop_path_decibels(g_44a0b4)` alone / with `s_decibels(0xc2800000ul)` / with `g_44f710` at new-target init
// 778/776/782 (`3461-3464 B`). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GC r94 (14 compiled untried fast trials on clean HEAD with all 9 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 MATCH every run; control 302 at 3327/3327 B, +0x2a6,
// fr=0x4e0; body unchanged): inline `0x12aff0`-exact branch (`!(0.0001f > fabs(-range))` / `0.0f > fraction` /
// `if/else if` clamp) alone or paired with `sq` + `if/else if` blend clamp, fade-scan `bool active`, detail-tail single
// `loop_path_get` pointer, and `20.0f * log10f(value)` in `loop_path_logarithmic` all tie 302 (`3327 B`); `expf` in
// `loop_path_linear` 305 (`3327 B`); override `target_count` local 378 (`3327 B`); `bool audible` local 536 (`3327 B,
// +0x27`); single-ternary `sound_inside_gain` 679 (`3327 B`); existing `bit_vector_test` on repair bits 2/1 689
// (`3327 B, +0x27`); preset `choice->muted = false` ahead of `if (flags & 8)` 812 (`3327 B, +0x27`); `choice->distance`
// ternary 846 (`3327 B, +0x6f`); existing `bit_vector_test` on choice flags 0/3 854 (`3334 B, +0x27`); `has_levels`
// ternary for choice levels 881 (`3335 B, +0x27`). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GB r160 (12 compiled untried single-file fast trials with all 9 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650 and 0x14b240 MATCH every run, 0 caveats; control 302 at 3327/3327 B,
// +0x2a6, fr=0x4e0; body unchanged): naming `real level = inside ? choice->inside : choice->outside;` ahead of `portal`
// scores 296 (`3327 B, +0x2a6`, recovers retail's `portal` load at `0x18b263` verbatim; NOT kept: -6 under keep bar and
// one-use local); `log10(value) * 20.0f` in `loop_path_logarithmic` and 2-arg `loop_path_start` reading `g_4ed28c` inside
// both tie 302 (`3327 B`, identical code); dropping `portal` while keeping `level` 371 (`3327 B, +0x27`); unnegated
// `if (fabs(-range) < 0.0001f)` with swapped arms 445 (`3327 B, +0x27`); `byte_flags_set` on the high byte of
// `sound->flags` for bit 9 510 (`3327 B`); pointer-walking `targets.elements` 535 (`3350 B`); override reference target
// with `operator+` 543 (`3327 B`); `(1.0f - blend) * portal + blend * (...)` lerp 674 (`3327 B, +0x27`); restructured
// `if/else if` detail tail 675 (`3455 B`); passing `bsp` into `loop_path_fade_time` 776 (`3292 B, +0x27`); dropping
// `count = choices.count` 790 (`3302 B, +0x27`). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GB r163 (12 compiled untried single-file fast trials with all 11 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x18a5e0, 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650, 0x14b240 and 0x13cb40 MATCH every run, 0 caveats on
// 0x18ae80; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): reading `sound->flags` directly in the choice
// loop, combining existing `function_13cb40()` + `function_18a5e0` at both stops, and accessing the detail slot via a
// two-long per-listener struct view all tie 302 (`3327 B, +0x2a6`); `choices.count < 2` 303 (`+0x94`); chained `1.0f`
// choice defaults 304 (`+0x144`); `double` `20.0` in `loop_path_logarithmic` 304 (`+0x2a6`); `double scaled` in
// `loop_path_linear` 416 (`+0x2`); direct `type == 0 && source != NONE` in the fade scan only 520 (`3327 B, +0x2a6`);
// `s_decibels(0.0f)` upper clamp in `loop_path_decibels` 639 (`3331 B, +0x2e`); single-return ternary
// `loop_path_decibels` 846 (`3463 B, +0x2`); inverted `!(flags & 1)` choice arms 859 (`3334 B, +0x27`); inner
// `loop_path_decibels(s_decibels(raw)).value` in `loop_path_logarithmic` 871 (`3488 B, +0x2`). Still BLOCKED-BY
// 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GA r162 (16 untried compiled single-file fast trials with all 11 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x18a5e0, 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650, 0x14b240 and 0x13cb40 MATCH every run, 0 caveats on
// 0x18ae80; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): commuted float multiplies in
// `loop_path_linear`, unnegated `if (raw < g_44a0b4.value)` in `loop_path_logarithmic`, `!(0.0001f >
// fabs(definition->fade_time))` in `loop_path_fade_time`, `loop_path_fade_time(target->source)` in the build loop,
// `sound->type != 0 ? NONE : (long)sound->source` in `loop_path_source`, nested `if (index != NONE)` in the repair
// loop, and nested `if (index != NONE)` in the detail tail all tie 302 (`3327 B, +0x2a6`); `<`-ordered `loop_path_pin`
// 305 (`3327 B`); early-return `loop_path_fade_time` 305 (`3327 B`); dropping `scale` to read `g_4670fc` at each use
// 312 (`3327 B, +0x156`); combined constant `(0.05f * 2.3025851f)` in `loop_path_linear` 527 (`3297 B`); default-read
// `fade_time` local in `loop_path_fade_time` 537 (`3327 B, +0x27`); default-initialized `decibels = g_44a0b4.value` in
// `loop_path_logarithmic` 578 (`3327 B`); single-result `sound_inside_gain` 742 (`3302 B, +0x27`); single-return
// `if/else if` `loop_path_pin` 771 (`3302 B, +0x27`); ternary `primary` assignment 956 (`3354 B, +0x7`). Still
// BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane 15 r233 (fast with 0x18bb80, 0x188f90 and 0x18a5a0 MATCH; control 302): `portal` read at the top of the
// choice loop body 385 (+0x27); the blended gain named once for both stores 305; the step from
// `loop_path_fade_time(target->source)` 302 and the gain as `portal + (level - portal) * blend` 302 (the same code
// each); the gain written in each arm of `inside` 592 (+0x27). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged
// at 302.
// M3 lane 5 r333 (fast with 0x18bb80, 0x188f90 and 0x18a5a0 MATCH; control 302). With addresses masked 288 rows differ,
// in runs: the blend block's fraction register, the portal load ahead of the `inside` branch, the used/existing
// clears, the target loop (NONE against 0x100 in EBX), and both fade-scan approaches (retail loads the home and adds
// the pinned delta into it; ours adds the home into the delta's register), the tail a one-row shift. Forms: the
// primary as one conditional assignment (`primary = inside && choices.count ? ... : NONE;`) 956 (3354 B, +0x7); the
// detail tag as one conditional initialiser 449 (3311 B); the inside-repair block without its outer bit-4/bit-2 guard
// (the other sound formed unconditionally) 756 (3302 B, +0x27); the first two together 954 (3351 B); the other sound
// formed ahead of the distance store 784 (3301 B). Body unchanged at 302.
// M3 lane 16 r280 (fast; control 302 at 3327 B, +0x2a6): the new target's floor stored as a field copy
// (`decibels.value = g_44a0b4.value`) 581 (3246 B); the inside repair's bit-4/bit-2 guard as one `flags & 6` test
// 756 (3302 B); the duplicate scan as a plain loop that sets the flag and breaks 940 (3302 B); the muted test as
// `!g_509420` 302 (same code); the choice slot taken by post-increment (`&choices.elements[choices.count++]`) 796
// (3334 B). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GA r171 (10 untried compiled single-file fast trials with all 11 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x18a5e0, 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650, 0x14b240 and 0x13cb40 MATCH every run, 0 caveats on
// 0x18ae80; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0, al=289, mk=45; body unchanged): commuted compares in
// `loop_path_decibels` tie 302 (`3327 B`, identical code); replacing `approach_126660` with `loop_path_pin` (`+=` or
// explicit `x = x +`) at all four sites 303 each (`3327 B, mk=46`), at the target two sites 304 (`mk=48`), and at the
// fade two sites (`+=` or `x = x +`) 307 each (`mk=47`, still folding the target home into `addss`); two-use
// `override_sound` tag local 305 (`3327 B`); upper-first `loop_path_decibels` 577 (`3302 B`); binding `other` ahead
// of the inside-repair tag compare 652 (`3327 B, +0x27`); fade `!(fabs(gain) >= 0.0001f)` 263 (`3327 B, +0x2a6,
// al=288, mk=45`, NOT kept: flipped compare emitting spurious `fxch st(1)` and `jae` absent in retail, purely
// re-aligning the 1-insn fade approach shift). Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane 5 r344 (reduced-image screens with 0x18bb80, 0x188f90, 0x18a5a0, 0x126660, 0x18a5e0, 0x16b840, 0x2195f0,
// 0x2197b0, 0x2197f0, 0x219650, 0x14b240, 0x13cb40, 0x18d730, 0x18dc90 and 0x12aff0, MATCH each run unless named;
// control 302). The r309 lead re-measured after this round's 0x1f5c0 match changed the image: still 293 in the fast
// and plain checks with every peer matching, and the plain check still loses layout flipper 0x24cf66 (2 at +0x3bd,
// and 0x41640), so it stays HELD and main's body is back. Forms: the portal file's fraction helper written with
// 0x12aff0's own clamp statements (`if (t < 0.0f) t = 0.0f; else if (t > 1.0f) t = 1.0f;`), to see whether one
// shared helper could serve both files: 0x18d730 and 0x18dc90 162 each (4 B longer), so that file needs its ternary
// pin while this function's blend block needs 0x12aff0's statements, and the two cannot share one helper body; the
// blend block's two pins through that file's fixed-range pin (`0.0f > value ? 0.0f : (value > 1.0f ? 1.0f : value)`)
// in place of loop_path_pin with constant limits 302 (same code); the fraction's pin alone that way 302 (same code);
// both with a named two-use square 305. A likely reading of the lead's last register difference in the target loop
// (listener in DL, cluster in CX, source in DL for retail's CL, DX, CL): the scratch registers are handed out in
// turn, and ours takes one more ahead of those three, for the load of the floor global that the new target's store
// copies, where retail stores an immediate; so that difference goes with the floor store and is not a cause of its
// own. Still BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane 15 r248 (reduced-image screens with 0x18bb80, 0x188f90 and 0x18a5a0, MATCH each run; control 302 at 3327 B,
// +0x2a6). Forms: both pool scans through the existing steps that call the next-index scan,
// data_iterator_next_calling or data_datum_iterator_next_called, 652 each (3202 B: retail expands the scan); one
// linear-level local shared by the target loop and the fade scan 306; the target loop's bit 4 set ahead of bit 7 303;
// the target loop's index declared ahead of its target pointer 302 (same code); the primary's test as `choices.count
// && inside` 307 (+0x26f). Re-measured: no `target` pointer 305, cluster stored ahead of the listener 301. Still
// BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GA r190 (11 untried compiled single-file fast trials with all 11 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x18a5e0, 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650, 0x14b240 and 0x13cb40 MATCH every run, 0 caveats on
// 0x18ae80; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): `fabsf(gain)` in the fade scan alone,
// `continue` guards for `index == NONE` / `tag == NONE` / `duplicate` in the choice loop, and `target->audible == false`
// in `word_flags_set` all tie 302 (`3327 B`, identical code); `fabsf` at all three `fabs` sites 306 (`3327 B, +0x2a6`);
// `fabsf(-range)` + `fabsf(definition->fade_time)` 309 (`3327 B, +0x2a6`); shifted `(bool)` bit tests in the inside
// repair block 651 (`3327 B, +0x27`), and in both choice and repair blocks 858 (`3338 B, +0x27`); testing `inside` first
// in the inside-repair guard 766 (`3327 B, +0x27`); duplicate scan `if (choices.elements[j].tag == tag) duplicate = true;`
// 893 (`3327 B, +0x10`) and `duplicate |= ...` without `&& !duplicate` 925 (`3301 B, +0x10`); writing
// `targets.elements[targets.count - 1]` directly in the override add block 947 (`3382 B, +0x17`). Still BLOCKED-BY
// 0x12aff0 and 0x188f90. Body unchanged at 302.
// M3 lane GA r194 (12 untried compiled single-file fast trials with all 11 matched peers 0x18bb80, 0x188f90, 0x18a5a0,
// 0x18a5e0, 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650, 0x14b240 and 0x13cb40 MATCH every run, 0 caveats on
// 0x18ae80; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): dropping the `(long)` cast in
// `loop_path_source`, `const` read-only pointers with `0xffffu` masks, pointer arithmetic in `loop_path_get`, explicit
// `fraction = fraction / range`, left-associated `3.0f * fraction * fraction - 2.0f * fraction * fraction * fraction`,
// and `dword` loop counters across the four later loops all tie 302 (`3327 B, +0x2a6`); a named `fade` local at both
// `elapsed / loop_path_fade_time` sites and an explicit `used` bit read-modify-write local with `1u` 305 each (`3327
// B`); explicit `(word)` flag-update assignments at all five sites 307 (`3327 B`); dropping `index = NONE` and
// re-reading the detail slot with swapped `&&` 418 (`3327 B`); preset `target->audible = false` with a single `if` 724
// (`3302 B, +0x27`); dropping `definition` in `loop_path_fade_time` 773 (`3310 B, +0x27`). Still BLOCKED-BY 0x12aff0
// and 0x188f90. Body unchanged at 302.
// M3 lane 13 r258 (fast screens; control 302 at 3327 B, first +0x2a6). Forms: the file's pin helper with assigning
// ifs 771 (3302 B), through a result local 771, either with the squared fraction in a shared local 769; the helper
// with early returns, or as a condition-first conditional, each with the shared square 302 (same code); the shared
// square alone 305. Body unchanged at 302; still BLOCKED-BY 0x12aff0 and 0x188f90.
// F667. Matched 0x188f90 sets bit 8 through a word bitfield. Both retail starts OR 1 at +5. Only the
// target loop here uses BX at +4. The two matched callers of 0x188f90 pass no flag mask.
// Conditional allocation result in loop_path_start 412. Carrying the found datum through the search 570
// (NONE in EBP), resolving a datum on each path 546. Remembering the miss for the initial level 547
// (NONE in EBX only after the search). Encoded floor with the conditional result 583 or saved miss 604.
// Two pool iterators initialized as at 0x21a1e0 305. Skipping missing or unrelated entries together 302.
// data_next_absolute_index_inlined and data_datum_iterator_set_current for collection or fade 302 each,
// absolute fade scan with data_datum_index only at stop 538.
// normalize on the quotient 1026, pinning only that arm 1023 (seven extra math calls). Conditional ratio
// into loop_path_pin 738, pinning just the quotient 741, common pin with a shared distance 617 (XMM0
// through division, then XMM2 and the cubic ahead of the repair). Still BLOCKED-BY 0x12aff0 and 0x188f90.
// M3 lane GA r197 (11 untried compiled clean single-file fast trials with all 11 matched peers 0x18bb80, 0x188f90,
// 0x18a5a0, 0x18a5e0, 0x16b840, 0x2195f0, 0x2197b0, 0x2197f0, 0x219650, 0x14b240 and 0x13cb40 MATCH every run, 0
// caveats on 0x18ae80; control 302 at 3327/3327 B, +0x2a6, fr=0x4e0; body unchanged): existing
// `data_datum_iterator_next_inlined` on the fade scan only, prefix increments on `choices.count`/`targets.count`/
// `existing.count`, dropping the `bsp` local to read `bsp_data` directly, and implicit narrowing on `listener`/
// `cluster`/`source` with `listener << 1` in the detail tail all tie 302 (`3327 B, +0x2a6`); target bit-9 set after
// `word_flags_set` bits 7 and 4 scores 304 (`3327 B`); separate squared and cubed fraction locals in the blend 305
// (`3327 B`); `byte` `muted`/`audible` fields on the choice and target records 536 (`3327 B, +0x27`); override
// `gain + targets.elements[i].decibels` 590 (`3327 B, +0x2e`); indexing `choices.elements[i]` directly without a
// `choice` pointer in the build loop 618 (`3327 B, +0x27`); ternary `s_decibels(g_44a0b4)` in `loop_path_logarithmic`
// with immediate `s_decibels(0xc2800000ul)` at new-target init 661 (`3373 B`); and `s_decibels(g_44a0b4).value` inside
// `loop_path_decibels` with immediate `s_decibels(0xc2800000ul)` at new-target init 693 (`3333 B, +0x2`). Still
// BLOCKED-BY 0x12aff0 and 0x188f90. Body unchanged at 302.
// @retail 0x18ae80
void __stdcall function_18ae80(s_portal_path_bsp *bsp_data, long listener, point3f const *point,
	long cluster, long override_tag, real elapsed)
{
	s_loop_path_bsp *bsp = (s_loop_path_bsp *)bsp_data;
	s_loop_path_targets targets;
	targets.count = 0;
	long primary = NONE;
	if (cluster != NONE)
	{
		long indices[64], gains[64], portals[64], clusters[64];
		long count = 0;
		function_18d730(bsp_data, cluster, point, 20.0f, indices, gains, portals, clusters, &count);
		s_loop_path_choices choices;
		choices.count = 0;
		for (long i = 0; i < count && choices.count != 2; i++)
		{
			long index = indices[i];
			if (index != NONE)
			{
				long tag = bsp->sounds[index].tag;
				if (tag != NONE)
				{
					bool duplicate = false;
					for (long j = 0; j < choices.count && !duplicate; j++)
						duplicate = choices.elements[j].tag == tag;
					if (!duplicate)
					{
						s_loop_path_sound *sound = &bsp->sounds[index];
						dword flags = sound->flags;
						choices.count++;
						s_loop_path_choice *choice = &choices.elements[choices.count - 1];
						choice->tag = tag;
						choice->source = index;
						choice->decibels = s_decibels((dword)gains[i]);
						choice->cluster = clusters[i];
						if (flags & 1)
						{
							choice->inside = sound->inside;
							choice->portal = sound->portal;
							choice->outside = sound->outside;
						}
						else
						{
							choice->inside = 1.0f;
							choice->portal = 1.0f;
							choice->outside = 1.0f;
						}
						if (flags & 8)
						{
							real scale = g_4670fc;
							choice->inside *= scale;
							choice->muted = g_509420 == 0;
							choice->portal *= scale;
							choice->outside *= scale;
						}
						else choice->muted = false;
						if (portals[i] != NONE)
							choice->distance = function_14b240((s_14b240_owner *)bsp,
								(s_bsp3d_disk *)(bsp->portals + portals[i] * 0x24), point);
						else choice->distance = 0.0f;
					}
				}
			}
		}
		bool inside = cluster == clusters[0];
		if (count > 1 && choices.count && inside)
		{
			s_loop_path_sound *sound = &bsp->sounds[choices.elements[0].source];
			for (long i = 1; i < count; i++)
			{
				long index = indices[i];
				if (index != NONE && bsp->sounds[index].tag == choices.elements[0].tag)
				{
					choices.elements[0].distance = function_14b240((s_14b240_owner *)bsp,
						(s_bsp3d_disk *)(bsp->portals + portals[i] * 0x24), point);
					if ((sound->flags & 4) || (sound->flags & 2))
					{
						s_loop_path_sound *other = &bsp->sounds[index];
						if (sound->flags & 4) choices.elements[0].outside = sound_inside_gain(other);
						if (sound->flags & 2) choices.elements[0].portal = sound_inside_gain(other);
					}
					break;
				}
			}
		}
		count = choices.count;
		for (long i = 0; i < count; i++)
		{
			s_loop_path_choice *choice = &choices.elements[i];
			real fraction = choice->distance;
			real range = bsp->sounds[choice->source].range;
			if (!(fabs(-range) < 0.0001f))
				fraction /= range;
			else
				fraction = fraction < 0.0f ? 0.0f : 1.0f;
			fraction = loop_path_pin(fraction, 0.0f, 1.0f);
			real blend = loop_path_pin(fraction * fraction * 3.0f - fraction * fraction * fraction * 2.0f, 0.0f, 1.0f);
			real portal = choice->portal;
			choice->gain = ((inside ? choice->inside : choice->outside) - portal) * blend + portal;
			targets.count++;
			s_loop_path_target *target = &targets.elements[targets.count - 1];
			target->tag = choice->tag;
			target->decibels = choice->decibels;
			target->gain = choice->gain;
			target->audible = i == 0 && (!g_510c50 || !((byte *)g_510c50)[5] || g_4ed288->flag240);
			target->cluster = choice->cluster;
			target->priority = i;
			target->source = choice->source;
			target->step = elapsed / loop_path_fade_time(choice->source);
			target->muted = choice->muted;
		}
		if (inside && choices.count) primary = choices.elements[0].source;
	}
	if (override_tag != NONE)
	{
		s_loop_path_override *definition = (s_loop_path_override *)g_4e3b44[override_tag & 0xffff].data;
		for (long i = 0; i < targets.count; i++)
		{
			s_decibels gain = loop_path_logarithmic(1.0f - definition->suppression);
			targets.elements[i].decibels += gain;
		}
		if (definition->tag != NONE)
		{
			targets.count++;
			s_loop_path_target *target = &targets.elements[targets.count - 1];
			target->tag = definition->tag;
			target->decibels = loop_path_logarithmic(definition->gain);
			target->gain = 1.0f;
			target->audible = true;
			target->priority = 2;
		}
	}
	dword used[2] = { 0, 0 };
	s_loop_path_existing existing;
	existing.count = 0;
	s_record_pool_iterator iterator;
	s_loop_path_datum *existing_sound;
	iterator.data = g_4ed28c;
	iterator.index = NONE;
	while ((existing_sound = (s_loop_path_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		if (loop_path_source(existing_sound) != NONE)
		{
			existing_sound->flags &= ~0x200;
			existing.elements[existing.count++] = iterator.datum_index;
		}
	}
	for (long i = 0; i < targets.count; i++)
	{
		s_loop_path_target *target = &targets.elements[i];
		long index = NONE;
		for (long j = 0; j < existing.count; j++)
		{
			long candidate = existing.elements[j];
			if (candidate != NONE && loop_path_get(g_4ed28c, candidate)->tag == target->tag)
			{
				index = candidate;
				bit_vector_set(used, j, true);
				break;
			}
		}
		if (index == NONE)
		{
			index = loop_path_start(g_4ed28c, target->tag, target->gain);
			if (index != NONE) loop_path_get(g_4ed28c, index)->decibels = g_44a0b4;
		}
		if (index != NONE)
		{
			s_loop_path_datum *sound = loop_path_get(g_4ed28c, index);
			real current = loop_path_linear(sound->decibels);
			approach_126660(&current, loop_path_linear(target->decibels) - current, target->step);
			sound->decibels = loop_path_logarithmic(current);
			sound->flags |= 0x200;
			word_flags_set(&sound->flags, 7, !target->audible);
			word_flags_set(&sound->flags, 4, target->muted);
			sound->listener = (char)g_4686c4;
			sound->cluster = (short)target->cluster;
			approach_126660(&sound->gain, target->gain - sound->gain, target->step);
			sound->source = (char)target->source;
		}
	}
	iterator.data = g_4ed28c;
	iterator.index = NONE;
	s_loop_path_datum *sound;
	while ((sound = (s_loop_path_datum *)data_iterator_next_inlined(&iterator)) != NULL)
	{
		long source = loop_path_source(sound);
		if (source != NONE && !(bool)(((dword)sound->flags >> 9) & 1))
		{
			real step = elapsed / loop_path_fade_time(source);
			real gain = loop_path_linear(sound->decibels);
			approach_126660(&gain, 0.0f - gain, step);
			approach_126660(&sound->gain, 0.0f - sound->gain, step);
			if (fabs(gain) < 0.0001f) loop_path_get(g_4ed28c, iterator.datum_index)->flags |= 2;
			else sound->decibels = loop_path_logarithmic(gain);
		}
	}
	long detail = NONE;
	if (primary != NONE) detail = bsp->sounds[primary].detail_tag;
	long index = g_4ed288->indices[listener * 2];
	if (index != NONE && loop_path_get(g_4ed28c, index)->tag != detail)
	{
		loop_path_get(g_4ed28c, index)->flags |= 2;
		g_4ed288->indices[listener * 2] = NONE;
		index = NONE;
	}
	if (index == NONE && detail != NONE)
		g_4ed288->indices[listener * 2] = loop_path_start(g_4ed28c, detail, 1.0f);
}
#include "local_cameras.h"
#include "local_players.h"
#include "sound_sources.h"
#include <float.h>
#include <string.h>

struct s_sound_portal_bsp;
struct s_sound_listener_rotation;
struct s_sound_portal_angles
{
	real lower;
	real upper;
	real horizontal_scale;
	real vertical_scale;
};
void function_18ab70(s_sound_listener_rotation const *listener, s_sound_portal_bsp const *bsp, long portal_index, point3f const *point, real radius, bool reverse, s_sound_portal_angles *angles);
void __stdcall function_18dc90(s_portal_path_bsp *bsp, long cluster_index, point3f const *point,
	real maximum_range, long *indices, long *gains, long *portals, long *clusters, long *count);

struct s_sound_environment
{
	real transition_time;
	real fade;
	long index;
	s_sound_portal_angles angles;
};
void sound_environments_update(s_sound_environment const *requests);
long function_189fe0(s_sound_request const *request, long tag_index);

struct s_listener_environment_definition
{
	byte field_0[0x24];
	long tag;
	real radius;
	real transition_time;
	byte field_30[0x18];
};
struct s_listener_environment_bsp
{
	byte field_0[0xe0];
	s_listener_environment_definition *environments;
};

PRIVATE inline long sound_first_listener()
{
	long first = NONE;
	for (long i = 0; i < 4; ++i)
		if (g_4e8c20->entries[i] != NONE) { first = i; break; }
	return first;
}

/* the sounds a listener's environment tag starts when it becomes or stops being
   the current one */
struct s_sound_environment_cues
{
	byte unknown00[0x54];
	long enter_cue;
	byte unknown58[4];
	long exit_cue;
};

PRIVATE __forceinline void sound_environment_play_cue(long tag)
{
	s_sound_request request;
	request.location.unknown02 = 0;
	request.location.flags = 0;
	request.location.audible = 0;
	request.location.requested_audible = 0;
	request.location.scale = 1.0f;
	request.location.unknown08 = 0;
	request.object_index = NONE;
	request.platform_playback = NONE;
	request.marker = NULL;
	request.source = NULL;
	request.variant = NULL;
	function_189fe0(&request, tag);
}

// @retail 0x18bb80
void __stdcall function_18bb80(real elapsed)
{
	long tags[4];
	memset(tags, 0xff, sizeof(tags));
	s_portal_path_bsp *bsp = (s_portal_path_bsp *)g_4e0348;
	for (long listener = 0; listener < 4; ++listener)
	{
		if (local_player_exists(listener))
		{
			long first_listener = sound_first_listener();
			s_local_camera *camera = local_camera_get(listener);
			if (listener == first_listener)
			{
				if (camera->active && camera->index != NONE)
				{
					s_sound_environment requests[2];
					{
						long cluster = camera->index;
						point3f position = camera->position;
						function_18ae80(bsp, listener, &position, cluster, NONE, elapsed);
						long count;
						long indices[2], portals[2], clusters[2];
						if (cluster != NONE)
						{
							function_18dc90(bsp, cluster, &position, FLT_MAX, indices, NULL, portals, clusters, &count);
							if (count <= 1)
							{
								for (long j = count; j < 2; ++j)
								{
									indices[j] = NONE;
									portals[j] = NONE;
									clusters[j] = NONE;
								}
								count = 2;
							}
							if (portals[0] == NONE) portals[0] = portals[1];
						}
						long i = 0;
						do { requests[i].index = NONE; ++i; } while (i < 2);
						for (i = 0; i < count; ++i)
						{
							long index = indices[i];
							long tag = NONE;
							if (index != NONE)
								tag = ((s_listener_environment_bsp *)bsp)->environments[index].tag;
							real transition = 2.0f;
							if (index != NONE)
							{
								s_listener_environment_definition *definition = &((s_listener_environment_bsp *)g_4e0348)->environments[index];
								if (!(fabs(definition->transition_time) < 0.0001f))
									transition = definition->transition_time;
							}
							requests[i].transition_time = transition;
							requests[i].index = tag;
							requests[i].fade = 1.0f;
							s_sound_portal_angles angles;
							if (index != NONE)
								function_18ab70((s_sound_listener_rotation *)camera, (s_sound_portal_bsp *)bsp, portals[i], &position, ((s_listener_environment_bsp *)bsp)->environments[index].radius, cluster == clusters[i], &angles);
							else
							{
								angles.lower = 0.0f;
								angles.upper = 6.2831855f;
								angles.horizontal_scale = 0.0f;
								if (tag != NONE)
									angles.horizontal_scale = 1.0f;
								angles.vertical_scale = 0.0f;
							}
							requests[i].angles = angles;
						}
					}
					sound_environments_update(requests);
				}
			}
			long tag = tags[listener];
			long *current = &g_4ed288->indices[listener * 2 + 1];
			if (*current != tag)
			{
				if (*current != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_4e3b44[*current & 0xffff].bytes;
					if (definition->exit_cue != NONE) sound_environment_play_cue(definition->exit_cue);
				}
				if (tag != NONE)
				{
					s_sound_environment_cues *definition = (s_sound_environment_cues *)g_4e3b44[tag & 0xffff].bytes;
					if (definition->enter_cue != NONE) sound_environment_play_cue(definition->enter_cue);
				}
				*current = tag;
			}
		}
	}
}
