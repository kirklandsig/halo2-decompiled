// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_09A9F0.CPP: the turret simulation entity definition (vtable at
   0x452788) */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_0a58d0.h"
#include "object_types_21_2.h"
#include "unknown_xa19f52.h"
#include <string.h>

c_turret_entity_definition g_479848;

#define OBJECT_HEADER(index) (&((s_object_header *)g_4e0300->data)[(index) & 0xFFFF])
#define OBJECT(index) (OBJECT_HEADER(index)->object)

void object_dispatch_attach_simulation_entity(long object_index);
void object_dispatch_detach_simulation_entity(long object_index);
__declspec(noinline) void function_bb7b0(long object_index);
// @retail 0x9f9d0
long c_turret_entity_definition::v0()
{
	return 0xf;
}

// @retail 0xa3980
const char *c_turret_entity_definition::v1()
{
	return "turret";
}

// @retail 0xa06a0
long c_object_type_definition::v2()
{
	return 0x90;
}

// @retail 0x9fce0
long c_object_type_definition::v3()
{
	return 0x14;
}

// @retail 0xa0250
long c_object_type_definition::v4()
{
	return 0xa;
}

// @retail 0x9a9f0
long c_object_type_definition::v5()
{
	return 0x3f;
}

// @retail 0xa59d0
bool c_object_type_definition::v6(s_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		result = v28(entity->object_index);
	}
	return result;
}

// @retail 0xa5bb0
bool c_object_type_definition::v7(s_entity *entity)
{
	if (entity->object_index != NONE && entity->field_6)
	{
		return true;
	}
	return false;
}

// @retail 0xa5750
bool c_object_type_definition::v8(long a, long b)
{
	return true;
}

// @retail 0xa3b10
void c_turret_entity_definition::v9(long a, long b, long *size)
{
	*size = 0x74;
}

// @retail 0xa3b20
void c_turret_entity_definition::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_4cef68[request->definition_index];
	if (!(entry->weight > g_45dbd8))
	{
		relevance = function_aa4d0(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	}
	function_11c9c0(buffer, size, "turret creation: relevance=%5.3f", relevance);
}

// @retail 0xa0ab0
void c_object_type_definition::v11(long a, long b, long c)
{
	((s_flags_a6900 const *)b)->function_a6900((long *)c, this);
}

// @retail 0xa3b90
void c_turret_entity_definition::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
	c_turret_entity_definition *volatile self = this;
	function_a6660(info, stream);
	if (stream->size_in_bytes * 8 - stream->bit_position >= 1 && info->identifier != NONE)
	{
		stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
	}
	stream->bit_position++;
	if (info->identifier != NONE)
	{
		simulation_write_entity_identifier(info->identifier, stream);
	}
}

// @retail 0xa3c00
bool c_turret_entity_definition::v13(long a, s_entity_info *info, s_bitstream *stream)
{
    c_turret_entity_definition const *volatile unused_this = this;
	bool valid = function_a6810(info, stream);
	if (function_1957d0(stream))
	{
		long index = function_1959c0(stream, 10);
		info->identifier = ((byte)function_1959c0(stream, 4) << 28) | index;
	}
	else
	{
		info->identifier = NONE;
	}
	if (stream->bit_position <= stream->size_in_bytes * 8 && valid)
    {
        return true;
    }
    return false;
}

// @retail 0xa3cd0
bool c_object_type_definition::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
	bool result = false;
	if (function_a69a0(a1, a2 & 0x3ff, a3, a5, a7, v33(), a8))
	{
		result = true;
	}
	return result;
}

// @retail 0xa0960
bool c_object_type_definition::v15(long a, long b, long c, long d, s_bitstream *stream)
{
	c_object_type_definition const *volatile saved_definition = this;
	if (function_a6d50(b, d, stream) && stream->bit_position <= stream->size_in_bytes * 8)
	{
		return true;
	}
	return false;
}

// @retail 0xa3d10
bool c_object_type_definition::v16(long a, long b, long c)
{
	c_object_type_definition *volatile definition = this;
	return function_a7180(a, b);
}

// @retail 0xa4870
bool c_object_type_definition::v17(long a, long b, long c)
{
	return true;
}

// @retail 0xa59f0
void c_object_type_definition::v18(s_entity *entity, long b, s_entity_state *state)
{
	v26(entity->object_index, b, state);
}

// @retail 0xa07b0
bool c_object_type_definition::v19(long a, long b, long c, s_entity_data *data)
{
    c_object_type_definition *volatile self = this;
    (void)&self;
	bool result = false;
	memset(data, 0, sizeof(s_entity_data));
	if (function_a5bd0((s_entity_info const *)b, (s_z_initial_state *)data))
	{
		result = true;
	}
	return result;
}

// @retail 0xa5a00
bool c_object_type_definition::v20(s_entity *entity, long *index, long c, long d)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		long value = *index;
		if (OBJECT(entity->object_index)->type == 1)
		{
			value &= 0x3ff;
		}
		*index = v27(entity->object_index, value, c, d);
		result = true;
	}
	return result;
}

// @retail 0xa3c70
void c_turret_entity_definition::v21(s_entity *entity)
{
	s_entity_info *info = entity->info;
	if (entity->object_index != NONE)
	{
		OBJECT(entity->object_index)->field_d4 = entity->field0;
	}
	if (info->identifier != NONE)
	{
		long identifier = info->identifier;
		byte salt = (byte)(((long)((dword)identifier >> 28) + 1) % 16);
		info->identifier = (salt << 28) | (identifier & 0x3ff);
	}
}
// score 8 (was 8): The entry and header check agree. The object lookup still uses movzx and an extra index store.
// MiniMax H (11-19, round 95): no new form, no lower score (8): the store between the header test and the object read is what
// makes this build reload the table's data pointer, and every copy of the index is forwarded, so the two lookups keep sharing
// one address. The second store removed measures 71 with the word cast and 77 without it (the header test loses its EBP window
// and the frame changes), the object read through the entity's field or through a copy of the index measures 42 each, and the
// flagged arm joined into a retest of the stored index measures 55; all restored.
// MiniMax H (11-20): the false result is now set before the creation call and the true one at the attachment, the entity's index is
// stored again between the header test and the object read, and the object read's index is a word, so the two addresses are formed
// independently; the second store is one more than retail makes and the object read masks with movzx where retail masks with and.
// Earlier score 8 (was 49). the entry saves EBX for the byte result as retail does, and the header flag and object addresses are now formed
// independently with the table's data pointer reloaded. The object read masks its index with movzx where retail masks with and,
// and the index is stored once more than retail stores it.
// share a scaled index and data load where retail forms each address independently.
// Earlier: entry saves EBP at +0x4 where retail saves EBX for BL. The header validation and object access still share one lookup.
// MiniMax B (11-18): no new form, no lower score (49): the outcome byte still lives in EBP where retail keeps it in BL and copies it to AL at the return, and the header test and the object read still share one lookup where retail rebuilds the table pointer between them; the recorded forms (the early bool result 77, the word-cast index 54, the attach through the entity 52) all keep the shared lookup, so nothing found this run opens the BL split.
// MiniMax H (11-18): no new form, no lower score (49): the outcome byte is still split between BL and AL where retail
// keeps it in BL from before the creation call, retail's EBP window around the header test is still missing, and the
// header and the object are still read through one shared address where retail looks the header up twice.
// Earlier score line (49, was 49): entry saves EBP at +0x4 where retail saves EBX for BL. The header validation and object access still share one lookup.
// MiniMax I (11-16, round 2): no new form, no lower score: the outcome byte's register split
// remains (retail keeps it in BL and copies it to AL at the return, ours keeps it in EBP) and retail reloads the
// table's data pointer and recomputes the scaled index between the flag test and the object read; the earlier legal
// forms stop at 42, a seven-point gain under the bar, and the lower ones need a redundant store or a volatile read.
// Body unchanged.
// MiniMax I (11-15): no new form, no lower score (49): the result byte's register split remains (retail keeps the false
// result in bl and sets it only after the compare); no untried form reached it this round.
// MiniMax G (11-14): no new form, no lower score (49): retail keeps the false result in bl and sets it only after the
// attachment, ours keeps it in ebp; retail reloads the object table's data pointer and recomputes the scaled index
// between the header flag test and the object read, ours shares one address between the two reads.
// MiniMax S (11-14): no new form, no lower score (49): retail keeps the false result in BL from before the creation call and sets it only after the attachment, branches on the creation call's result instead of materialising it as a 0/1 value, borrows EBP around the header flag test and loads the object table's data pointer again for the object read, where ours keeps the result in EBP and shares one header address between the two reads; the result byte at the entry and the data reload are not reachable from this file.
// Earlier score 49 (was 49; m3 lane 2 r79 at the end): unchanged this round: retail keeps the false result in BL from before the creation
// call and sets it only after the attachment, and it branches on the creation call's result instead of
// materialising that comparison as a 0/1 value; retail also borrows EBP around the header flag test and
// loads the object table's data pointer again for the object read, where ours shares one address between
// the two reads and keeps the result in EBP.
// MiniMax E (11-16): no new form, no lower score (49); retail keeps the result in BL from before the creation call
// and reloads the object table's data pointer between the flag test and the object read; the spellings that hold the
// result in a bool measure 64 to 77.
// MiniMax G (11-14): no new form, no lower score (49): retail keeps the false result in bl and sets it only after the
// attachment, ours keeps it in ebp; retail reloads the object table's data pointer and recomputes the scaled index
// between the header flag test and the object read, ours shares one address between the two reads.
// MiniMax S (11-14): no new form, no lower score (49): retail keeps the false result in BL from before the creation call and sets it only after the attachment, branches on the creation call's result instead of materialising it as a 0/1 value, borrows EBP around the header flag test and loads the object table's data pointer again for the object read, where ours keeps the result in EBP and shares one header address between the two reads; the result byte at the entry and the data reload are not reachable from this file.
// Earlier score line (49, was 49): unchanged this round (m3 lane 13 r77 too): the head's register roles still differ - retail saves
// earlier first lines 49 (was 49), 49 (was 49); retail's bool result in BL, the EBP borrow around the
// header test and the data reload remain; round 151's entry is the last one above the marker.
// MiniMax A (11-11, run 58): no lower score (49) - taking the result from the entity's published index after
// the arm scores 66 and the bool result set after the attach scores 80; retail keeps the false result in BL from
// before the creation call, saves EBP only around the header test and looks the header up twice, while ours
// keeps the validity result in EBP and shares one header address between the flag test and the object lookup.
// MiniMax R (11-09): no new form, no lower score; retail keeps the false result in BL, xors BL before the creation call and sets BL after it, while ours returns the result in EAX and holds the last argument in EBP, so our frame is four bytes wider (77 against the baseline's 49); the result bool declared before the creation call (77), the object lookup written as an array element (77) and the creation call's output taken through the parameter's own address (87) all score worse.
// MiniMax A (11-06, run 52): no new form, no lower score (49) - a byte result set after the attach
// reaches retail's shape but scores 77, and reading the header through the entity changes nothing;
// retail keeps the result in bl and looks the header up twice.
// Earlier (49, was 49), merged from a second score line: unchanged this round: the head's register roles still differ - retail saves
// MiniMax D (run 46): the early-return body 77, the bool result 69, the bool result with the header
// pointer in a named local 77 (the header lookups still merge into one ECX entry and EBP becomes a
// scratch register); no lower score.
// Earlier note (49, was 49): unchanged this round (m3 lane 13 r77 too): the head's register roles still differ - retail saves
// EBX and keeps a false result in BL from before the creation call, pushes EBP only around the header
// test and leaves the table global in EDX, reloading its data and recomputing the index for the
// object; ours keeps the validity result in EBP and shares one header address between the flag test
// and the object lookup, so the index arithmetic stays common.
// MiniMax R (11-09): no new form, no lower score; retail keeps the false result in BL, xors BL before the creation call and sets BL after it, while ours returns the result in EAX and holds the last argument in EBP, so our frame is four bytes wider (77 against the baseline's 49); the result bool declared before the creation call (77), the object lookup written as an array element (77) and the creation call's output taken through the parameter's own address (87) all score worse.
// MiniMax A (11-06, run 52): no new form, no lower score (49) - a byte result set after the attach
// reaches retail's shape but scores 77, and reading the header through the entity changes nothing;
// retail keeps the result in bl and looks the header up twice.
// MiniMax D (run 46): the early-return body 77, the bool result 69, the bool result with the header
// pointer in a named local 77 (the header lookups still merge into one ECX entry and EBP becomes a
// scratch register); no lower score.
// MiniMax D (run 46): the early-return body 77, the bool result 69, the bool result with the header
// pointer in a named local 77 (the header lookups still merge into one ECX entry and EBP becomes a
// scratch register); no lower score.
// Retail holds a bool result in BL from before the creation call, saves EBP
// only around the header test (pushed and popped there) and keeps the table global in EDX, reloading
// its data and recomputing the index for the object; ours keeps a long result in EBP and shares one
// header address. With the bool result every header/object spelling still shares the address, and EBP
// then caches the last argument across both virtual calls (160 bytes). Zero frame agrees.
// Tried: incoming output flags 87; later result 80; both 89; invalid header first 75; shared header
// 77; incoming flags and header 87; guard exits 77; result from validity 69; byte/native/short result
// 76/49/52; published index 70; full acceptance 73; incoming flags with byte/native result 64/69;
// early long/byte/short/signed-byte success result 67/70/65/70; byte after notification 70; native
// header acceptance 65; native rejection first 52; combined native acceptance 67; early bool result
// set after the attach 77, with the header or the object read through the entity's stored index
// 77/77, with the result declared after the in/out value 77; native result with the header read
// through the entity's index 49; signed-byte/unsigned-word/unsigned-native validity 76/52/49; shared
// success exit bool/long/byte 75/67/70; shared validity exit native/word 52/55; result declaration
// first, output role name, both, native-result header record 49 each; shared header/object/both
// getters 49/49/49; both getters with early Boolean success 77; success-default bool/native/byte at
// entry 72/49/72; after creation 70/52/70; created-index validity return 70; actual attached-index
// result 72. Bool result with: a local for the object table 78; forceinline header-test and object
// getters 77; a named flag-test bool 77; the NONE test repeated in an else-if 75; header and object
// through the entity's stored index 77; cross-file getters, guard returns and == 0 test (screened)
// still share the address; the deleted test as a named bool 77; the deleted arm first 75; the result
// set before the attach call 72 (176 bytes, the result spills to the stack); the second virtual call
// after the block under `result && value` 77; the deleted arm returning at once 75.
// retail holds a bool result in BL from before the creation call, saves EBP only
// around the header test and, for the object, reloads the table's data and recomputes the index (the
// table global stays in EDX): a CSE kill, as a store between the flag test and the object read gives.
// Ours keeps a long result in EBP and shares one header address. Tried: incoming output flags 87;
// later result 80; both 89; invalid header first 75; shared header 77; incoming flags and header 87;
// guard exits 77; result from validity 69; byte/native/short result 76/49/52; published index 70;
// full acceptance 73; incoming flags with byte/native result 64/69; early long/byte/short/signed-byte
// success result 67/70/65/70; byte after notification 70; native header acceptance 65; native
// rejection first 52; combined native acceptance 67; early bool result set after the attach 77 (160
// bytes: BL right, but EBP then caches the last argument across both virtual calls and the header
// address is still shared), with the header or the object through the entity's stored index 77/77,
// with the result declared after the in/out value 77; native result with the header through the
// entity's index 49; signed-byte/unsigned-word/unsigned-native validity 76/52/49; shared success exit
// bool/long/byte 75/67/70; shared validity exit native/word 52/55; result declaration first, output
// role name, both, native-result header record 49 each; shared header/object/both getters 49/49/49;
// both getters with early bool success 77; success-default bool/native/byte at entry 72/49/72, after
// creation 70/52/70; created-index validity return 70; actual attached-index result 72; bool result
// with a table local/forceinline getters/named flag/else-if NONE retest/entity index 78/77/77/75/77;
// cross-file getters, guard returns and an == 0 test (screened) still share the address. Round 6:
// deleted index set to NONE then published and retested 38, as a ternary 38 (both give retail's object
// read; the join keeps `cmp; mov [edi+8]; je` because a join block holding a store is never threaded);
// ternary field store with a field retest 43; flagged-arm store with a field retest 55; repeated index
// store in the clear arm 42. Round 36: a compiler barrier after the header test with the bool result
// 42 (retail's EBP window and data reload; the index arithmetic stays shared), with a word index 39;
// the header flag as a value tested twice 66; a barrier after a join on the local 38; the index
// re-read from the entity after the clear arm 67 (none kept). Round 33: a compiled-out
// `do {} while (false)` before the object read 49, with the bool result 77 (the empty block gives no
// kill here); every read through the entity's stored index with a bool/long result 82/69; the table's
// data in a local for both lookups 49.
// retail holds a bool result in BL from before the creation call, saves EBP
// only around the header test, and reloads the table data and recomputes the index for the
// object read (only the global load is shared); ours keeps a long result in EBP and shares one
// header address. Tried: incoming output flags 87; later result 80; both 89; invalid header
// first 75; shared header 77; incoming flags and header 87; guard exits 77; result from validity
// 69; byte/native/short result 76/49/52; published index 70; full acceptance 73; incoming flags
// with byte/native result 64/69; early long/byte/short/signed-byte success result 67/70/65/70;
// byte after notification 70; native header acceptance 65; native rejection first 52; combined
// native acceptance 67; signed-byte/unsigned-word/unsigned-native validity 76/52/49; shared
// success exit bool/long/byte 75/67/70; shared validity exit native/word 52/55; result
// declaration first, output role name, both, native-result header record 49 each; shared
// header/object/both getters 49/49/49, both getters with early bool success 77; success-default
// bool/native/byte at entry 72/49/72, after creation 70/52/70; created-index validity return 70;
// attached-index result 72; early bool result set after the attach 77 (BL right, but EBP caches
// the last argument and the header address stays shared), with the header or the object read
// through the entity's index 77/77, result declared after the in/out value 77; native result
// with the header read through the entity's index 49. A store between the test and the object
// read (or a join holding one) gives retail's reload: deleted index set to NONE, published and
// retested 38 (join left unthreaded); ternary field store + field retest 43; flagged-arm store +
// field retest 55. Compiler barrier after the test (with the early bool) 42: then only the index
// arithmetic is still shared; plus a (word) index at the object read 39; barrier after a join
// on the local 38; flag value tested twice 66; index re-read from the entity after the clear 67.
// Round 6: deleted index set to NONE then published and retested 38 and as a ternary 38 (both
// retail's object read; the join keeps `cmp; mov [edi+8]; je` because a join block holding a store
// is never threaded); repeated index store in the clear arm 42. With the bool result every
// header/object spelling still shares the address, so EBP is free and caches the last argument
// across both virtual calls (160 bytes). Bool result with: a local for the object table 78;
// forceinline header-test and object getters 77; a named flag-test bool 77; the NONE test repeated
// in an else-if 75; header and object through the entity's stored index 77; cross-file getters,
// guard returns and == 0 test (screened) still share the address.
// Round 118: the object store and attach call as the existing 0xbb780 (src/unknown_0bb760.cpp, the
// only other caller of 0x108e10, same two statements) 49; with the early bool result 77 (160 bytes,
// LTCG still shares the header address with the inlined body), declared after the in/out value 77,
// as long 67; 0xbb780 given the entity's stored index 49; (diagnostic) 0xbb780 moved to a non-SSE
// file with the early bool 77.
// is never threaded); ternary field store with a field retest 43; flagged-arm store with a field
// retest 55; repeated index store in the clear arm 42.
// false BL lifetime, temporary EBP save and independent header/object lookups remain.
// retail holds a bool result in BL from before the creation call, saves
// EBP only around the header test and loads the header and the object separately; ours keeps
// a long result in EBP and shares one header address.
// EBP only around the header test and loads the header and the object separately; ours
// keeps a long result in EBP and shares one header address. Incoming output flags 87; later
// result 80; both 89; invalid header first 75; shared header 77; incoming flags and header
// 87; guard exits 77; result from validity 69; byte/native/short result 76/49/52; published
// index 70; full acceptance 73; incoming flags with byte/native result 64/69; early
// long/byte/short/signed-byte success result 67/70/65/70; byte after notification 70; native
// header acceptance 65; native rejection first 52; combined native acceptance 67; early bool
// result set after the attach 77 (160 bytes: BL right, but EBP then caches the last
// argument across both virtual calls and the header address is still shared), with the
// header or the object read through the entity's stored index 77/77, with the result
// declared after the in/out value 77; native result with the header read through the
// entity's index 49.
// Zero frame agrees; early false BL, EBP lifetime and separate header lookup remain.
// Earlier: result from validity improves the score; frame 4 versus retail 0, early EBP
// save and cached header lookup remain. Incoming output flags 87; later result 80; both 89;
// invalid header first 75; shared header 77; incoming flags and header 87; guard exits 77; result
// from validity 69.
// Earlier: native validity result removes the frame gap at retail length;
// EBP result, early false lifetime and shared header lookup still differ. Incoming flags 72;
// byte/native/short result 76/49/52; published index 70; full acceptance 73;
// incoming flags with byte/native result 64/69.
// Earlier: frame agrees; false-result BL, saved EBP and shared header lookup differ.
// Early long/byte/short/signed-byte success result 67/70/65/70; byte after notification 70;
// native header acceptance 65; native rejection first 52; combined native acceptance 67.
// Signed-byte/unsigned-word/unsigned-native validity 76/52/49; shared success exit bool/long/byte
// 75/67/70; shared validity exit native/word 52/55.
// EBP result, early false lifetime and shared header lookup remain.
// Result declaration first, output role name, both, native-result header record 49 each;
// shared header/object/both getters 49/49/49; both getters with early Boolean success 77.
// Success-default bool/native/byte at entry 72/49/72; after creation 70/52/70;
// created-index validity return 70; actual attached-index result 72.
// EBP only around the header test and reloads the table's data and recomputes the index for the
// object (the table global stays in EDX); ours keeps a long result in EBP and shares one header
// address. With the bool result every header/object spelling still shares the address, so EBP is
// free and caches the last argument across both virtual calls (160 bytes). Zero frame agrees.
// Tried: incoming output flags 87; later result 80; both 89; invalid header first 75; shared
// header 77; incoming flags and header 87; guard exits 77; result from validity 69;
// acceptance 67; early bool result set after the attach 77, with the header or the object read
// through the entity's stored index 77/77, with the result declared after the in/out value 77;
// native result with the header read through the entity's index 49; signed-byte/unsigned-word/
// unsigned-native validity 76/52/49; shared success exit bool/long/byte 75/67/70; shared validity
// exit native/word 52/55; result declaration first, output role name, both, native-result header
// record 49 each; shared header/object/both getters 49/49/49; both getters with early Boolean
// success 77. Bool result with: a local for the object table 78; forceinline header-test and
// object getters 77; a named flag-test bool 77; the NONE test repeated in an else-if 75; header
// and object through the entity's stored index 77; cross-file getters, guard returns and
// == 0 test (screened) still share the address.
// Round 38 (lane 9), on the early bool (77, reference rebuild): the attach called with the entity's
// stored index 82; `result = true` before the attach 72; result declared after the value 77; the
// NONE test on the entity's field 77; `result = true` after the second call 79. EBP keeps caching
// the last argument in each.
// Also: bool result with a table local/forceinline getters/named flag/else-if NONE retest 78/77/77/75;
// deleted index cleared and retested as a ternary 38; repeated index store in the clear arm 42;
// cross-file getters, guard returns and an == 0 test (screened) still share the header address.
// Round 99 (lane 6): bool result with the arms in retail's order, a header-table pointer local for
// the test and the local index elsewhere 77 (the local is propagated, the address still shared);
// the same through the entity's index 82 (157 bytes); without the table local 77; `if (index !=
// NONE && flagged) entity->object_index = NONE;` then `if (entity->object_index != NONE)` 61 (the
// memory retest is not threaded); the same on the local, published before the retest, 68.
// Lane 18 r1, all on the early bool with the last two arguments of the second virtual call read through
// `*(long const volatile *)&e` / `&f` (diagnostic: it stops EBP caching f, as retail; allowed only with a
// match): 53, only the shared header address left (retail reloads the table's data and recomputes the
// index for the object, borrowing EBP for the test); the header test or the object through the entity's
// index 53/53; the test indexed through a word cast 50 (index recomputed, data still shared); a repeated
// `entity->object_index = object_index;` between the test and the object read 47 (gives retail's EBP
// test and data reload exactly: something retail stores there blocks the reuse); the clear-in-test then
// memory retest form 35 (header and object computed apart as retail, but the retest is not threaded);
// the same on a local 53 (threaded, shared again); every index read from the entity 41 (159 bytes).
// Round 439: complete native 12-byte header value, native/library copies at lookup/entry
// storage, 104 each; actual post-attachment Boolean success with those four copies, 82 each.
// Both result graphs grow a frame; original pointer observations and virtual calls restored.
// Round 110 (fast): bool result as a success flag set in the unflagged arm, the attach in a following
// `if (result)` 72 (threaded early, address shared, result in a stack byte); the flagged arm first 52;
// `result = true` in the attach arm of a long false result 67; the long result cleared with the field
// in one `result && flagged` test, then `if (result)` 52; a validity bool cleared with the field, then
// `if (valid)` 73; guard return on the field after the clear 60. Long result false, the field cleared
// in an `index != NONE && flagged` test, then `if (entity->object_index != NONE)` 45 (180 bytes: retail's
// whole header region, EBP pushed around the test and the data reloaded for the object, because the
// object read then has a predecessor without the header address; but the memory re-test is not threaded
// and the result is long in EBX); the same clearing the local then publishing it 45 (179 bytes); with a
// bool result first 53. Not kept: a field cleared in a test and re-tested.
// Round 30 (lane 11, fast; none kept): early bool with the deleted arm first and the object, attach
// and update through the entity's stored index 82 (157 bytes: the stored index is forwarded, header
// still shared); result decided at the header test, object block under `if (result)` 72 (threaded
// early, header shared, result spills); clear-in-test then memory retest on the bool result 53 (177
// bytes: retail's data reload and recomputed index, with EBX for the data, but the retest stays and
// EBP caches the last argument); object read as a raw byte offset from the pool data 77 (folded back
// into the shared header address); the in/out mask parameter's own address instead of the local copy
// 87 (152 bytes; the copy is retail's).
// Round 17 (m3 lane 2, fast): the entity store moved into the arms (index in the unflagged arm,
// NONE in the flagged arm and on the NONE path) with a bool/long result 78/96 (188/203 bytes);
// bool result with one `index != NONE && !flagged` test and the clear in its else 77; a header
// pointer local after the store, flagged arm first 75; bool result with the clear-in-test then
// memory retest 53 (177 bytes); a validity bool cleared in the flagged arm and retested 73.
// Compile-only screens: word/short/dword index casts, pointer arithmetic or byte offsets for the
// test or the object read all keep one data load; only the memory retest splits it (and then also
// reloads the table global, which retail keeps in EDX).
// Round 25 (fast): the field store and attach as a call of the existing 0xbb780 (inlined) 49 (same
// code); with an early bool result 77, flagged arm first 75; bool result with the clear-in-test and
// memory retest, 0xbb780 on the stored/local index 67/53. Data and index still shared. Restored.
// Round 35 (lane 10, fast): early bool result set after the attach 77 (160 bytes, header address shared, EBP
// caches the last argument), with the flagged arm first 75; on the long result, `result = false` before the
// index clear 50, the object read through a one-use header pointer 49, the header test indexed by a (word)
// cast 54 (182 bytes).
// Round 58 (lane 12, fast; none kept): early bool with `__assume(object_index != NONE)` at the top of
// the unflagged arm 77; the header test indexed through an unsigned `(dword)` index 77 (same code); f or
// e read once through its own address in the second virtual call 77/77 (propagated, EBP still caches f);
// diagnostic, not keepable: a repeated `entity->object_index = object_index;` before the object read,
// also with the object read through the entity's index, 42/42 (g stays in EDX and the data reloads as
// retail, but idx*12 is still shared by `shl ecx, 2`; retail shares neither, so a store kill alone is
// not retail's cause). Repeats confirming listed scores: flagged-arm clear then field retest 55,
// clear-in-test then memory retest 53.
// Round 52 (lane 16, fast), all on the early bool result: `entity->object_index = object_index;` repeated at the
// top of the unflagged arm 42 (retail's prologue, no EBP cache of the last argument, retail's EBP window and data
// reload; the index arithmetic stays shared as `shl ecx, 2` and the extra store remains), with the object read
// through the entity's stored index 42 (same code: the stored value is forwarded); the flagged index cleared, then
// published and retested 68 (retail's object read, join unthreaded); the creation result stored in the entity
// and read back 77; one header pointer for the test and the object 77; `result = true` first in the arm 72
// (176 bytes, result spilled); an unsigned object index 77. Retail's object read needs both the data reload and
// a recomputed index, as a join present at CSE time and threaded later would give.
// Round 21 (m3 lane 2, fast): bool result first with the flagged arm first and the object through a
// header-pointer local 75 (160 bytes); bool result with the second virtual call after the block under
// `result && value` 77; bool result declared after the creation call 80 (158); a header-pointer local
// for the test on the long result 49 (same code); the flagged arm first on the long result 52. The EBP
// cache of the last argument follows the shared header address (fewer live registers at the test).
// Round 42 (lane 11, fast), all with the early bool result set after the attach: a header pointer from
// `index != NONE ? header : NULL` tested for NULL, then for the flag 72 (the NULL test stays); the same
// set in an if 72; the flag test indexed through `(word)index` 72; the flagged index cleared in an
// `index != NONE && flag` test indexed through `(word)index`, then `if (entity->object_index != NONE)`
// 48 at 176 bytes (the object read is then retail's exactly: data reloaded from the kept global, index
// recomputed; left: the memory retest, EBP caching the last argument, the false exit as `xor al, al`
// and the movzx index); the object read through a second header pointer on `(word)index` 71.
// Round 12 (lane 17, fast): `entity->object_index = object_index = v29(...)` (one chained value) on the long
// result 49, on the early bool result 77; the flag tested as `(flags >> 4) & 1` on the long/early bool result
// 49/77 (same code); the chained form with the early bool and the store and attach through the existing
// 0xbb780 77 (still one shared header address under the link's inline).
// Round 28 (m3 lane 2, fast with 0x108e10/0xbb780): early bool result, the flagged arm clearing both the
// entity's index and the local, then `if (object_index != NONE)` on the local 75 (160 bytes: the join is
// threaded before CSE, so the object read still shares the header address, and EBP caches the last
// argument); the long result computed before the entity store with `return false` in the flagged arm 48,
// with the test spelled `NONE != object_index` 48; early bool with `result = true` after the attach and
// `return false` in the flagged arm 77. Permuter (600 s, 24 tries): 46, only with the second virtual call's
// arguments reordered and `value` narrowed by a cast (both change behaviour; not usable).
// Round 60 (m3 lane 9): the store and attach as the existing 0xbb780 with the early bool result, first
// built plain (earlier only fast) 77 (160 bytes: the full link inlines it and still shares the header
// address); the object pointer read before the flag test on the long/early bool result 49/77; the header
// flags in a named byte with the early bool 77; the early bool with an `== 0` flag test built 77.
// Round 65 (lane 12, fast), all on the early bool result: the NONE and flag tests as one multi-return
// inline predicate, the clear under `else if (object_index != NONE)` 77 (the predicate's exit join is
// threaded before CSE; header address still shared), with the store and attach through the existing
// 0xbb780 77; a `word` absolute index named once for the test and the object read 84 (155 bytes); the
// header data pointer named once for both lookups 78; the test through the existing object_header_get
// (slot_handler.h) with the store and attach through 0xbb780 77.
// Round 58 (lane 16, fast): early bool with the flag test through an if/return-true inline helper (a join at
// its exit) 75 (160 bytes, threaded early, header shared); the object read's table data loaded through a
// dword view (diagnostic) 75 (still shared: not a load-type split); early bool, unflagged arm first, the
// update call through the existing v23 (qualified, inlined) 70 (176 bytes, retail's layout, but v23's NONE
// test stays and EBP caches the last argument); `result = true` after the update call 79 (158 bytes); the
// NONE test read from the stored field 77 (160 bytes); early bool, unflagged arm first, the field store and
// attach through the existing 0xbb780 (inlined) 77 (160 bytes).
// Round 17 (lane 17, fast), all on the early bool result: the header flag test as an inline predicate
// with an if-built result 77, with early returns 77 (the join is threaded before CSE: the header address
// stays shared and EBP caches the last argument); the second virtual call on the local index 81;
// `entity->object_index = object_index = NONE` in the flagged arm 77; the object index declared first 77.
// Round 51 (lane 10, fast): the entity index stored inside the NONE test (NONE in its else) on the long result 93
// (194 bytes), on the early bool 68 (179 bytes); the field cleared to NONE before the creation call and the index
// stored only in a `index != NONE && !flagged` success arm, long result 79 (191 bytes), early bool 72 (176 bytes:
// the arm store between the test and the object read reloads the table data with the global kept in EDX as
// retail, but the index arithmetic stays shared as `shl ecx, 2` and EBP caches the last argument); that with the
// object and attach through the stored field 71 (176 bytes; the field is forwarded for the object read and
// reloaded for the attach).
// Round 47 (lane 11, fast): the entity's index stored only in the success arm, NONE in the else of one
// `index != NONE && !flagged` test, early bool 66 (the store after the test reloads the table data with
// the global kept in EDX as retail, but the index arithmetic stays shared and EBP caches the last
// argument); that with the long result 75 (186 bytes); with the store and attach as the existing 0xbb780
// 66; nested NONE/flag tests with a NONE store in each else 78 (188 bytes); the inverted
// `index == NONE || flagged` test 66. Retail's recomputed index needs a CSE boundary, not only a store.
// Round 127 (lane 6, fast), all with a bool result declared first and set after the attach (retail's BL: false
// before the first call, the attach argument in EBX, true after it): flagged arm first 75 (160 bytes: f cached in
// EBP, header address shared, the flagged store laid out inline), unflagged arm first 77, the value copy declared
// before the result 75, `result = true` between the field store and the attach 72 (176 bytes, result spilled);
// the clear under `index != NONE && flagged` then `else if (index != NONE)` 75 (the repeated test is threaded
// before CSE, as round 65 found for the predicate form).
// Round 24 (lane 17, fast): the object read through a NONE-checked ternary (`index != NONE ? object : NULL`)
// on the early bool 77 (folded before CSE, address shared), on the long result 64 (185 bytes: the NONE test
// stays); a separate `deleted` bool set under `index != NONE`, then `if (deleted)` clear `else if (index !=
// NONE)` the attach block, with the early bool 72, with `return !deleted && index != NONE` 67; the same with
// `deleted` as one short-circuit expression 75 (160 bytes).
// Round 47 (lane 11, fast): the entity's index stored only in the success arm, NONE in the else of one
// `index != NONE && !flagged` test, early bool 66 (the store after the test reloads the table data with
// the global kept in EDX as retail, but the index arithmetic stays shared and EBP caches the last
// argument); that with the long result 75 (186 bytes); with the store and attach as the existing 0xbb780
// 66; nested NONE/flag tests with a NONE store in each else 78 (188 bytes); the inverted
// `index == NONE || flagged` test 66. Retail's recomputed index needs a CSE boundary, not only a store.
// Round 70 (lane 12, fast), early bool result set after the attach (77, 160 bytes): with a header pointer named
// in the arm for the object 77; the flag test as `== 0` 77; the NONE test, the flag test and the attach as one
// if/else-if/else chain with an empty NONE arm 75; the value call after the block under `result && value` 77;
// a bool result from the NONE test cleared in the flagged arm 69 (178 bytes). In retail EBP is pushed only around
// the test because seven values are live there (this, entity, index, result, table, scaled index, data), as in
// matched 0x656e0/0x17bf80/0x273480; ours shares the header address, so one register less is needed.
// Round 151 (lane 4, fast), on the early bool result set after the attach: the entity's field read into a
// local before the header test 77; an object pointer named in the unflagged arm 77; the NONE and flag tests as
// breaks out of a `do ... while (false)` 75; the store and attach through the existing 0xbb780 with the update
// through the existing v23 70 (176 bytes, v23's NONE test stays); that on the long result 57 (181 bytes).
// Round 154 (lane 4, one-link harness, exact at 49), all on the early bool result: dword-cast index for the flag test, byte
// arithmetic for the flag read or the object read 77 each; object read through entity->object_index with or without the macro
// 77/77; `(word)object_index` for the object read / flag test / both forms 71/72/72 (176 bytes, index recomputed as movzx, retail
// `and`); inline or forceinline lookup helper with its own pool pointer, index local or header local 77 each; one or two named
// pool pointers for the two reads 77-78; dword-bitfield view of the index for the flag / object / both 77 each.
// Round 462: multiply-used native absolute index with accepted-handle result at creation,
// attachment, notification or accepted-branch entry: long/dword each 74/68/68/51.
// Original validity result and independent source observations restored; BL/EBP and CSE remain.
// Round 328: creation/header failure result bool/byte/short/long 83/83/64/61;
// entry failure cleared after attachment in those domains 68/68/63/65.
// Original validity result, independent observations and complete body restored; BL/EBP and CSE remain.
// M320: Twice-used notification output at creation/publication/object-store/attachment,
// native validity 61/61/62/49; early Boolean success 75/75/53/77. All restored.
// Pre-attachment Boolean form recovers the prologue, but header CSE and EBP lifetime remain.
// M325: Zero-notification completion guard with bool/byte/short/long creation-validity
// results 63/93/68/65; entry-false success 70/68/73/71. All restored;
// false BL, temporary EBP and independent header/object computations remain.
// Round 200 (m3 lane 3, fast): retail shape (false result first, true after the attach, NONE in the
// flagged else) with the header test on the stored entity field 77 (160 bytes); the header test indexed
// with `(dword)object_index` 49 (same code: the lookup still shares); bool result 69 (178 bytes); the
// result from the stored field 49 (same code); v29's output through `&d` (no copy) 69. All restored.
// Round 124 (m3 lane 8, fast): the header test indexed through `(word)object_index` with the entity's index
// stored again at the top of the unflagged arm 67 (188 bytes); the entity store after the result 49; the object
// index declared before `value` 49; the entity's field read into a local before the header test 49; the header
// test or the object read through the entity's stored index (long result) 49/49 (forwarded, same code).
// m3 lane 11 r62 (fast): bool result false first, `result = true` right after the attach (retail's BL
// sequence) 77 re-measured (160 bytes: EBP then caches the last argument for both virtual calls); with the
// header flag tested through a bit-field view of the header's flags byte 77 (same code); the result set
// after the value call 79; the entity's stored index at every use 82; the result set before the attach 72
// (176 bytes).
// Lane 18 round 36 (fast): on the long result, the flag read as the byte at +2 of the header 49 (same code); the
// object store and attach through `entity->object_index` 52; the bool result cleared at entry and set after the
// attach (re-measured) 80 (158 bytes: retail's BL and branches, the header address still shared); the validity
// test written `object_index != NONE` beside the long result 76 (189 bytes); the entity's index and the local
// assigned in one chained statement 49 (same code).
// m3 lane 14 r56 (fast): the flag test through the existing object_header_get (slot_handler.h) 49 (same code);
// bool result preset false with the flagged arm first and `result = true` before the value test 75 (160 bytes);
// the long result with `if (result && flagged) { clear; result = false; }` then `if (result)` the attach block
// 52; the flagged arm setting `result = false` before the clear 50; a long result preset false and set true
// after the attach 67. All restored.
// m3 lane 11 r62 (fast): bool result false first, `result = true` right after the attach (retail's BL
// sequence) 77 re-measured (160 bytes: EBP then caches the last argument for both virtual calls); with the
// header flag tested through a bit-field view of the header's flags byte 77 (same code); the result set
// after the value call 79; the entity's stored index at every use 82; the result set before the attach 72
// (176 bytes).
// Round 208 (m3 lane 3; one-file LTCG harness, exact for this body; real-build figures in brackets): retail's
// reloaded data pointer and recomputed index for the object (pool kept in EDX) is what a join before the object
// lookup gives, as in the matched 0x10fa80/0xd1540: a memory re-test `if (entity->object_index != NONE)` after
// `if (object_index != NONE && header flag) entity->object_index = NONE;` gives retail's lookup and BL result but
// keeps the re-test 52 [53, 177 bytes]; with the entity's index everywhere 57; the local cleared and stored once
// 60; a local re-test (`entity->object_index = object_index = NONE;`, five spellings) 59-61 [75] and a flag set in
// the header test 64-75 [72] are threaded before CSE and share the lookup again; a compiled-out
// `do {} while (false);` at the arm top/before the test/both 49 (same code), at the re-test's join 52; the header
// test through same-file inline bool helpers (5 spellings) or link-inlined helpers in another file 49 (same code).
// Round 67 (m3 lane 1, fast): the header test through a forceinline bool getter 49 (same code), on the retail shape
// (false first, true after the attach) 77; retail shape with the flag test positive and the NONE arm first 75 (160
// bytes); the positive test with the NONE arm first on the long result 52; a header pointer named for the test with
// the object read through the macro 49. Lead: retail's reloaded table data and recomputed index look like an
// out-of-line getter that LTCG inlines; no existing one was found in src/.
// B415: Full validation byte in byte/word/long/dword storage, at the test then bare entry declaration:
// B415: 49/49/49/49/49/49/49/49. NOT kept: one-use field storage does not match. Original validity result,
// B415: virtual calls and complete body restored; false BL and independent header lookups remain.
// M363: Actual input-info and both repeated virtual-argument formal lexical roles,
// seven subsets, then all with complete incoming roles:
// 49/49/49/49/49/49/49/49. NOT kept: no eligible byte match or native-supported closer.
// Original complete body restored; false BL, temporary EBP and independent header/object lookup remain.
// M367: Complete output/index/result declarations split from original assignments,
// six ranks then coherent names at both endpoint ranks: 49 each at 176/176 bytes.
// NOT kept: no byte match; original initialized declarations and complete body restored.
// False BL, temporary EBP and independent header/object computations remain.
// Round 86 (m3 lane 16, fast with 0xa5b10): the bool result with a local index 75 (160 bytes; plain agrees, so the reduced image's
// global caveat hides nothing here); the entity's index at each use 82 (157 bytes); negated flag first with an else-if NONE 77;
// a named flagged bool 77, from a ternary 75; a ternary in the test 65 (176 bytes, shift and not for the flag); a byte flags
// local 75; `||` with a nested reset 77; early returns 77 (155 bytes). A retail scan finds the header flag test followed at
// once by a recomputed lookup in no other function; elsewhere a store or a loop stands between the two.
// Round 55 (m3 lane 15, fast): on the bool result (false first, true after the attach): both lookups as `[index & 0xFFFF].flags` and
// `.object` with no `&` 77, on the long result 49 (same code); `object_index == NONE || !flag` with the attach block under an inner
// `entity->object_index != NONE` or `object_index != NONE` and the store in the else 75/75 (threaded, the lookup is shared);
// the header flag through the stored index 77; the object store through it 77, with the attach too 82. Retail loads the pool after
// the NONE test, so no NONE path reaches the second lookup there (unlike 0x10fa80, which loads the pool above its test). BL also
// keeps `f` out of EBP only in retail: every bool form here caches `f` in EBP.
// M380: Native index/attached-identity/both publications through memcpy 49/49/49,
// memmove 109/76/122; both with early Boolean completion 77/94. NOT kept: no byte match;
// original scalar stores, validity result, virtual tuples and complete body restored.
// Round 153 (fast; 0xa5a00/0xa5b10/0xa5b40/0xa5b80/0x108e10 matched throughout): the validity branch on `object_index != NONE` with
// the long result kept for the return 76 (189 bytes); the flagged arm clearing the result before the entity store 50; the in/out value
// declared, then assigned 49; the creation result through a chained `entity->object_index = object_index = v29(...)` 49; `if (value != 0)`
// 49 (same code each). Re-measured: the store and attach through 0xbb780 49.
// Round 88 (m3 lane 16, fast with 0xa5b10/0xbb780/0x108e10): early bool with the store and attach through 0xbb780 77 (160 bytes),
// with `inline` on 0xbb780's definition 77; the long result with that inline helper 49; the helper's value named first 77; a header
// reference for the test 77; early bool with the in/out value copied to a local after the creation call 75 (176 bytes, aligned 35,
// masked 27: a one-use copy, not kept).
// P383: Post-attachment notification admission in bool/byte/short/long, positive/complementary:
// 49/49/49/49/49/49/49/49. NOT kept: no native false-BL/independent-lookup equality; original workspace
// observation, validity result and whole body restored.
// P392: Consistent twice-used incoming virtual options, e/f/both long then const-long, both int/const-int:
// 49/49/49/49/49/49/49/49. NOT kept: no native false-BL/temporary-EBP/independent-lookup equality.
// Original formal reads, virtual tuples and complete body restored.
// MiniMax S (11-09): no new form, no lower score; retail still keeps the false result in BL and
// re-reads the last argument from its stack slot, while ours promotes that argument into EBP and
// returns the result through EAX, which also shifts the frame by four bytes.
// Round 159 (lane 5, fast with 0xa5a00/0xa5b10/0xa5b40/0xa5b80/0x108e10/0xbb780, all matched throughout). Reading: retail's
// temporary EBP only means the pool pointer stays live in EDX across the first data load, so the pool global is shared while
// the data load and the index are not. On the bool result (false first, true after the attach): a pool-copy local at the top
// for both lookups 74, for the flag only 60, for the object only 61 (176 bytes each, but the copy is read ahead of the virtual
// call and held in EBP); the copy inside the NONE test, one or two copies, 78/77/77/77 (160, propagated); a named header
// pointer for the flag, for the object, both, a data local 77 each; the store and attach through 0xbb780 with the local or the
// entity's field as either index 77 each; no index local at all with 0xbb780 67 (176: the index is recomputed as retail does,
// the data load still shared and `f` cached in EBP), with a pool copy for the flag 67, hand-written 82 (157), with 0xbb780
// reading through a pool copy, a named object, a named header or both 67 each (0xbb780 unchanged); an address-taken flag byte
// or a by-value flag view with a test member 67 each. A reset store ahead of a second NONE test on the entity's field, flat or
// nested, 61 hand-written, 67 through 0xbb780 (the data load is then repeated with the pool kept, but the reset path is not
// threaded: store, reload, compare); the same with the local cleared too and re-tested 75 (160: threaded early, lookups
// merged). The local cleared in the flagged arm, stored to the entity again at the join and re-tested 38 (first difference
// +0x3a: retail's whole head with the temporary EBP, the repeated data load and index; left is the join, `or eax, -1; cmp;
// mov; je` for retail's `jne` to a constant store at the end), flat 64, without the first store 68/64; the entity reset plus
// the local cleared, re-tested on the entity's field 37, entity reset only 55, index from the field 61/82. The result cleared
// in the flagged arm and re-tested: bool 73 (178), long 45, long from the NONE test 52, bool from it 69. None kept: 37/38 need
// a local cleared inside a test and tested again, without a byte match.
// m3 lane 12 r103 (fast, 0xa5b10/0xbb780/0x108e10 matched throughout), all on the long result: a pool copy declared at
// the top for the flag test 72, for the object read 72, one for each 93 (188/188/194 bytes: the copies are read ahead
// of the creation call and held across it); the value call on the local index 67; the result assigned in every arm
// (no initializer) 71.
// m3 lane 10 r87 (fast, 0xa5b10/0xa5b40/0xa5b80/0xbb780/0x108e10 matched throughout; re-measures marked): `bool result`
// with the existing 0xbb780 for the store and attach, on the local 77, on the entity's field 77 (both re-measures of
// lane 5 r159), with the header test on the field too 77; the entity store moved into the valid arm with NONE stored in a joint else 66; `bool result` with the
// store and attach written out 77 (re-measure). Diagnostic only: a second `entity->object_index = object_index;` right after the
// header test 42 (retail's head with the temporary EBP and the data reload; ours keeps the index product where retail
// recomputes it). Lead: a memory write between the test and the object read in retail's source. Also new: `bool result`
// set true in the unflagged arm (NONE stored in the flagged arm) and the store and attach under `if (result)` 72 (the
// flagged path threads to the exit as retail, but the result is spilled to a stack byte and the header address stays
// shared), with 0xbb780 72, with the arms swapped 72, that with a long result 77 (188 bytes).
// m3 lane 13 r77 (fast, 0xa5a00/0xa5b10/0xa5b40/0xa5b80 matched throughout), on the early bool result set after the attach (77,
// re-measured): the second call's last argument read once through its address (`long const *last = &f;`) 77 (folded: EBP still
// caches f); the creation result stored and tested in one condition (`(entity->object_index = object_index = v29(...)) != NONE`)
// 77 (same code); the bool assigned in every arm with no initializer 84 (157 bytes); the header test kept in a `deleted` bool,
// `if (deleted) entity->object_index = NONE;` then `if (!deleted) {...}` 72. Lead (fast, reduced-image caveat, not kept: both
// parts only steer): on that bool form a repeated `entity->object_index = object_index;` first in the unflagged arm 42 (176
// bytes: without any volatile it gives retail's whole head, BL false before the call, f re-read from its slot, EBP saved only
// around the header test, the table global kept in EDX and the data reloaded; left the scaled index shared and the extra store),
// plus the test indexed through `(word)object_index` 14 (the index recomputed for the object read; left `movzx ecx, ax` for
// retail's `mov ecx, eax; and ecx, 0xffff` and the extra `mov [edi + 8], eax`). On the 42 form: the object read through
// `entity->object_index` 42 (forwarded), the test's index as `(dword)object_index` 42 (still shared); the word cast without
// the store 72, the dword cast without it 77. So retail needs one value-preserving kill between the test and the object read
// that leaves no instruction, and a second index computation that is not CSE'd with the first. Matched v22 siblings of other
// entity definitions (0x9ba90, 0xa4880, 0x9aeb0) clear a slot to NONE and then store the new value.
// m3 lane 15 r72 (fast with 0xa5a00/0xa5b10/0xa5b40/0xa5b80; the two stacked score lines merged into the first line).
// Re-measured: the local cleared in one flat `index != NONE && flagged` test, published once and retested, long result 62
// (177 bytes), bool 68 (176: the object read is retail's because the join holds the store), flat with the first store 64;
// the listed 38 form (first store, local cleared in a nested flagged arm, stored again at the join, retested) now 64 on the
// bool result. New, all match-only (a local cleared inside a test and retested, plus a redundant store): that 38 form with
// the bool's second call on the local 65, `result = true` before the attach 75 (183 bytes); with a long result 41 (178:
// `xor ebx, ebx` before the creation call, EBP pushed around the test, the data reloaded and the index recomputed as
// retail; left the join `or eax, -1; cmp; mov [edi + 8], eax; je` and the long result), flat 41, second call on the local 46,
// a short result 42 (179); a char or byte result 38 (176 bytes: retail's BL handling, `xor bl, bl` early and `mov bl, 1`;
// left the join and `test bl, bl; setne al` for retail's `mov al, bl`), flat 38, the retest on the entity's field 38, the
// second call on the local 51; the flagged arm also storing NONE to the entity 37 (178), with the retest on the field 37,
// the byte declared first 37, a short 42 (182), the second call on the local 49, without the join store 70. The bool result
// with the false assignment as its own statement before the call 64 (VC sinks the bool's false; the byte stays early).
// M3 lane 8 r151 (fast, 0xa5b10 and the file's other functions matched throughout): on the bool result set after the
// attach (77, re-measured; EBP caches f): the creation result stored into the entity and read back into the local 77; the
// attach call given `entity->object_index` 82 (157 bytes); `result = true` after the value call 79 (158); both first two 82.
// On the long result: the attach given `entity->object_index` 52; the creation result stored and read back 49 (same code).
// Diagnostic, not kept: the bool form with constants for the value call's last two arguments 64 (155 bytes): f no longer
// takes EBP and the head through the creation call is retail's, but the header test then puts the data in EDX (dropping
// the global) and needs no EBP borrow; retail keeps the global in EDX for the object read because the data is reloaded,
// which agrees with the store-between lead above.
// m3 lane 14 r84 (fast with 0xa5b10, 0xbb780 and 0x108e10, matched throughout): a bool result taken from the flag
// test inside the NONE test (`result = !(flags & 0x10); if (result) {...} else entity->object_index = NONE;`) 69 (176 B),
// the same with the arms swapped 73, as a long 76 (190 B). The other natural spellings are listed above (early returns,
// getters, 0xbb780/v23, result widths, deleted-arm orders); the matched siblings 0x9ba90/0xa4880/0x9aeb0 clear a slot to
// NONE before storing, a dead store that is not keepable here.
// Round 171 (m3 lane 5, fast with 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10; control 49): the cleared index published at a
// join and re-tested, written as one `&&` chain, re-measured (bool 64, no first store 68, long 41, byte 38: the listed
// nested scores; with the entity reset as well 64/41). On the chain: the data reload and the recomputed index come
// from the join store (the unflagged path is threaded past it), the flagged path is not threaded (`or eax, -1; cmp;
// mov; je`, where retail stores the constant at the end), and the byte result needs `setne` at the return. New: the
// value call on the local index 65; the flagged arm `{ entity->object_index = NONE; return result; }` with the join
// store kept, byte 53, bool 49 (184 B: the flagged store is then retail's, but inline and its return folds to `xor al,
// al`), long 57, nested 49 (same code); that without the join store 75 (160 B, the header address shared again).
// MiniMax G (11-11): no new form, no lower score (49); retail reloads the table's data pointer and recomputes the
// scaled index between the flag test and the object read, which needs a store between them - the only spellings
// that add one either store the entity's index a second time (32, a redundant store) or clear it up front and
// store it in the valid arm (71, and 67 with the index narrowed), so our header address stays shared and the
// result stays in ebp where retail keeps it in bl.
// m3 lane 2 r75 (fast with 0xa5b10): on the bool result set after the attach (77): `(void)&f;` 77 (same code, `f` still
// cached in EBP); the flagged arm resetting the entity's field and clearing the local, no join store, retest of the local
// 70 (char result) / 75 (bool), both threaded early (header shared); the field reset with a field retest 61 (176 B, the
// memory retest is not forwarded). Match-only, on round 72's join form (first store, local cleared in the flagged arm,
// stored again at the join, retested) with a bool result: 38 at 176 B, and all of it is retail's (head, `xor bl, bl`, the
// EBP temporary, the data reload and recomputed index, `mov al, bl`) except the join itself: ours runs the flagged path
// through `or eax, -1; cmp; mov [edi + 8], eax; je`, retail jumps to a constant store at the end. The same with the
// retest outside the NONE test, the clear as a ternary, or the clear in an else arm: 38 each (same code); with the
// entity's field also reset in the flagged arm 36 (an extra store, still not threaded). Without the join store, the
// flagged arm's local as `object_index = entity->object_index = NONE` or read back from the reset field 75 each
// (threaded early, header shared): the join with no store is threaded before CSE, the join with one never.
// m3 lane 1 r98 (control 49): no new form run; every candidate checked against this
// note is listed (the `== 0` flag test, `NONE != object_index`, the result cleared before the entity store, `value != 0`, an int
// result, split declarations, getters, early returns, the clear in an else of one `&&` test). Two leads checked, neither applies:
// the virtual v30 that 0xa5b40 calls before its detach is not the header flag test (the base returns false, the turret override
// detaches), and src/ has no out-of-line predicate on the header's 0x10 flag to call (round 67's open lead). Retail recomputes the
// whole lookup after the flag test (pool kept in EDX, data and index reloaded) with no store in between; only the match-only
// forms above (join store with a local retest 36-38, a repeated entity store plus a word index 14) reproduce it.
// 0 trials: no unlisted natural form (m3 lane 14 r84 above: "the other natural spellings are listed above").
// M3 lane 2 r79 (fast with the file's functions, 0x108e10 and 0xbb780): no new form run; the int result re-measured 49 (same
// code as the long result). Reading of retail's object lookup: the pool global stays in EDX while the data load and the
// scaled index are both recomputed, and ECX still holds the scaled index when it is recomputed, so the second lookup was never
// in the same CSE region as the header test; that is what a join in front of the object read gives when it is threaded away
// only after CSE. Every natural spelling that adds such a join (bool or local retests, early returns, predicates, do/while,
// getters) is threaded before CSE in this build, and the forms that keep it (a store at the join, a cleared field retested)
// are match-only and leave the join itself in place.
// m3 lane 6 r178 (fast with 0xa5b10/0xa5b40/0xa5b80/0x108e10/0xbb780, matched throughout): on the bool result set
// after the attach (77, re-measured: f cached in EBP from entry, so no EBP is left to borrow around the header test
// and the header address stays shared) a folded test on the second virtual call to lower its block weight, `result
// && value`, `value && object_index != NONE` or `value && entity`, 77 each (folded before allocation: f still in
// EBP); `result = true` after the second virtual call 79 (158 bytes); the creation result stored straight into the
// entity and read back into the local 77. Body unchanged.
// P490: Standard creation/header/notification predicates, masks 1/2/4/3/5/6/7,
// then complete complementary predicates: 77/116/76/140/110/141/165/162.
// NOT kept: all regress and enlarge past retail; native false BL, temporary EBP and
// independent header/object lookups remain. Original macros, virtual tuples and body restored.
// m3 lane 15 r84 (fast with 0xa5a00/0xa5b10/0xa5b40/0xa5b80/0x108e10/0xbb780, matched throughout; control 49): `__assume`
// on entity, this, info (at the top) or on object_index != NONE inside the valid arm: 49 each, same code; the early bool
// result with the entity assume 77 (the listed early-bool code). No other unlisted natural form was found (see m3 lane 14
// r84 and m3 lane 1 r98 above); body unchanged.
// M3 lane 1 r104 (fast with 0xa5b10, 0x108e10, 0xbb780, matched throughout): match-only lead 37 (176 B): early bool result
// set after the attach, the flagged index cleared in one `index != NONE && flagged` test, the field retested, and `f` read
// through its own address as a const volatile long in the second virtual call; all of it is retail's but the retest, which
// is not threaded (the NONE and flagged paths run `cmp [edi + 8], -1`; retail jumps to a constant store at the end). On it:
// the local cleared too 39; the clear and retest nested in the NONE test 46. Also with the volatile f: `else if (index !=
// NONE)` after the clear test 77 (160 B); the result set in the unflagged arm, object block under `if (result)` 73; `result =
// !(flags & 0x10)` inside the NONE test 79 (184 B).
// P501: Explicit two-state creation outcomes, two validity-owned and six attachment-owned lifetime/completion
// graphs: 51/60/64/64/63/63/64/62. NOT kept: All regress; the enum result misses the native false BL and
// independent lookup shape even where extent agrees. Original primitive result, macros and virtual calls restored.
// Original complete executable body restored.
// M3 lane 6 r182 (fast with 0xa5b10 and 0x108e10; control 49; all match-only forms, the volatile f read as lane 1 r104's):
// lane 1 r104's 37 form re-measured 37 (aligned 12: left the table global loaded ahead of the NONE branch and the flagged
// store laid inline before the unthreaded `cmp [edi + 8], -1` retest, where retail jumps to a constant store at the end);
// on it the retest as `if (entity->object_index == NONE) return result;` 61; the NONE test as an early return ahead of the
// flagged clear and the field retest 41; the field read into a named local at the join and tested 37 (same code), with the
// second virtual call given that local 63; with no first store, the local cleared in the flagged case, published at the join
// and the field retested 68 (the join `or eax, -1; cmp eax, -1; mov [edi + 8], eax; je` is not threaded; f stays in EBP).
// MiniMax R (11-16): no new form, no lower score (49): the first difference is at +0x4, where this build saves ebp
// in the prologue and retail saves ebx, and the attach's write and the flagged arm's return sit in another order.
// M3 lane 11 r105 (fast with 0xa5a00/0xa5b10/0xa5b40/0xa5b80/0x108e10/0xbb780, matched throughout; control 49): the
// flagged arm as `result = false;` before the reset 50; `if (object_index != NONE)` in place of `if (result)` 76 (189 B);
// the attach given `entity->object_index` 52; the long result computed before the entity store 49 (same code); the flagged
// arm returning false at once (no `result = false;`) 48 (one point, under the bar).
// M3 lane 1 r113 (fast with 0xa5b10/0x108e10, matched throughout; control 49): on the early bool result set after the attach
// (re-measured 77, f still cached in EBP from entry), the header test indexed through `(word)object_index` 72 (176 B: the object
// read's index is recomputed as in retail, `movzx` in the test where retail has `and`, the data pointer still shared, so no EBP
// window), the object read through the word cast instead 71, the word-cast test with the object read through the entity's stored
// index 72; on the long result: the word-cast test 54 (182 B), the field store and attach through `entity->object_index` 52.
// Retail needs both a recomputed index and a reloaded data pointer before the object read; with only the first, EBP stays free for f.
// M3 lane 12 r132 (fast with 0xa5b10, 0x108e10 and 0xbb780, matched throughout; control 49), all on retail's shape (bool
// false first, true after the attach, NONE stored in the flagged else; 77 alone): the flag test in an inline predicate
// that fills its bool in an if/else 77, the same predicate forced inline 77 (its join is threaded and its loads merged
// before CSE either way); the store and attach through the existing 0xbb780 alone 77 (it inlines and its lookup is
// merged); the flagged arm first 75; both lookups as array-element reads (`table[index & 0xffff].flags` and its object field)
// with no address-of 77. The header address stays shared and EBP caches f in every form.
// b11C (11-17) walk against retail, fast build on r843: every statement, offset and jcc agrees (d copied to the stack
// local 0xa5a67, v29 +0x74 with &value 0xa5a7d, entity+8 stored before the NONE test 0xa5a96, flag 0x10 at header+2
// 0xa5ab0, field0 to object+0xd4 0xa5aca/0xa5ace, `mov ebx, eax` 0xa5acc then 0x108e10 0xa5ad4, value tested from its
// slot 0xa5add, true set before that test 0xa5adf, v31 with entity+8 re-read 0xa5af0, NONE store 0xa5b01): no behaviour
// difference, nothing to fix. The score is the head only: retail's BL result (0xa5a8a) and the EBP window
// 0xa5aa9-0xa5ab5, with the second lookup rebuilt from the global in EDX 0xa5ab8-0xa5ac6. New match-only measurements,
// all on the early bool result set after the attach (77): `_ReadWriteBarrier()` after the flag test 42 (retail's EBP
// window and data reload, the index product still shared as `shl ecx, 2`); with the object read indexed
// `(word)object_index` 39 (movzx where retail has mov+and); with it read through `entity->object_index` 16 (177 bytes:
// index recomputed as retail, but the barrier makes the load real, `mov ecx, [esi+8]` for retail's `mov ecx, eax`
// 0xa5abb, and this/entity swap to EDI/ESI); `_ReadBarrier` 66/80, `_WriteBarrier` 77. With the barrier, the second
// index spelled `% 0x10000`, `<< 16 >> 16`, `| 0`, `* 12`, `*4*3`, `<<2*3`, or both lookups as forceinline getters: 42
// (all canonicalised and shared); a volatile header flag read 77. Not kept: a barrier is no match.
// Still differing: early BL, the temporary EBP save, and the independently loaded header and object addresses.
// Value-first deferred notification 53, bool validity before the index store 69,
// bool value-first notification 67, declaration in deferred guard long/bool 53/67,
// notification at end of creation-success arm 53, conditional value declaration 49,
// creation workspace scope 49. NOT kept: no qualifying gain or independent address recovery.
// M3 lane 17 r45 (fast with 0xa5a00/0xa5b10/0xa5b40/0xa5b80/0x108e10/0xbb780, matched throughout; control 49), all on the early
// bool result set after the attach (re-measured 77, 160 B): the flag test through a local copy of the object table pointer 77;
// the object read through such a copy 77; each through its own copy (the idiom of the matched 0xd1540) 77; both through one
// copy 78; each through its own copy with the object read indexed by `entity->object_index` 77; the macro test with that
// copy-and-entity object read 77; every object index read from the entity (the creation result stored straight into the entity,
// no index local) 82 (157 B: the attach argument is then re-read from the entity after the field store). In every one the two
// lookups still share one header address and f is cached in EBP. A scan of retail (build/r45/scan_reload2.py) finds 54 places
// where the table pointer stays in a register and its data pointer is loaded twice with no store between; the matched ones
// are parent-chain loops, joins after a branch that skips the first lookup, or the per-lookup pointer copies tried above.
// Body unchanged.
// Creation payload via memcpy with validity result 49.
// Creation payload via memmove with validity result 89.
// Creation and notification payload via memcpy with validity result 49.
// Creation and notification payload via memmove with validity result 116.
// Creation payload via memcpy with attach-owned result 77.
// Creation payload via memmove with attach-owned result 70.
// Creation and notification payload via memcpy with attach-owned result 77.
// Creation and notification payload via memmove with attach-owned result 95.
// NOT kept: payload memcpy kept the original allocation on the validity graph, and memmove or the attach-owned result regressed. Original payload and result restored.
// The early BL and independent header and object loads still differ. Association local in the attachment arm 49/49/77/77.
// association local in the validation scope 49/49/77/77.
// Round 418: Common header flag / common object datum / both / existing header getter with common object datum:
// 49/49/49/49 with validity result, 77/77/77/77 with attachment result. The typed accesses still share the
// header address, and the attachment result shortens the body to 160 bytes.
// m3 lane 10 r121 (fast with 0xa5a00/0xa5b10/0xa5b40/0xa5b80/0x108e10/0xbb780, matched throughout; control 49). Lead, match-only
// (a one-pointer wrapper type): on retail's shape (bool false first, true after the attach, NONE stored in the flagged else; 77
// alone) the object table's data pointer copied BY VALUE, as a one-pointer aggregate returned from an inline accessor, at the
// lookups gives 42 at 176 bytes with the first difference at +0x3a: retail's BL result, its `push ebp` / `pop ebp` window
// around the header test and the data pointer reloaded from the table kept in EDX all appear (an aggregate copy is not merged
// with another copy or with a plain load). The same 42 with only the flag test, or only the object read, through that accessor
// and the other through the macro. Left: retail also rebuilds the index (`mov ecx, eax; and ecx, 0xffff; lea ecx, [ecx + ecx*2]`
// twice, scale 4 in both addresses) where this shares `shl ecx, 2`. On the 42 form: the object read indexed through the
// entity's field 42; through a dword cast 42; the index as a one-long aggregate local passed by value to a lookup helper 42;
// the entity's field copied by value from an inline accessor for the object read 42; the raw index returned by value from an
// inline helper at both lookups 42 (each is forwarded before the merge); the masked index returned by value from an inline
// helper at both lookups 47 (the multiply is then repeated with scale 4 as in retail, but the mask and the data load are
// shared again and the data takes EBX). Other forms: the whole 12-byte header returned by value 120 (217 B); no index local,
// every read from the entity's field through a by-value copy 74 (one data load, f cached in EBP).
// MiniMax G (11-18): no new form, no lower score (49): setting the result where retail sets it (at the attachment,
// before the value test) gives 80, with the else arm also clearing it 74, with the true set after the value test 82,
// and the clamped value read as a word, an unsigned short or a short gives 98/98/116; a bool result compared against
// NONE gives 69 and a bool result set at the attachment gives 77, because this build then spills the flag to the
// stack and keeps a parameter in EBP; this build still holds the validity result in EBP with a setne and CSEs the
// table's data pointer, where retail keeps the result in BL and reloads the header's data pointer.
// M3 lane 10 r123 (fast with 0xa5a00, 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10, 0xbb780, matched throughout; control 49): a 600 s
// permuter run (48 tries) found only the flagged arm returning false at once, 48 (fast 48: one point); that with the object
// read through the entity's field 48; slot_handler.h included at the top and the existing inline header and object getters
// for the two lookups 49 (same code); those getters on the early bool result set after the attach 77 (160 B); early returns
// for NONE and the flagged header with a constant true at the end 77 (155 B). A scan of retail for a header-flag test
// followed by a second load of the table's data pointer from the same register finds only this function.
// M3 lane 6 r200 (fast; control 49, the early bool result set after the attach re-measured 77 at 160 B: f cached in EBP
// from entry, one header address for the test and the object read): on that early bool form the index typed dword 77,
// `long const` 77, the flag read as `(flags >> 4) & 1` 77 (each scores as the base form); the bool declared after the entity store
// 80 (158 B); an early `return false;` for NONE with the bool declared after it 72 (176 B, the NONE exit gets its own
// epilogue and the false byte is set after the header test). Retail's push/pop EBP window is a code-generation temporary
// (all six other registers busy at the test: index in EAX, false in BL, the table global in EDX, the scaled index in ECX,
// this and entity); matched windows of the same kind sit in 0x130f60, 0x15e530, 0x1e18f0 and 0x263670.
// M3 lane 7 r186 (fast with 0xa5a00, 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10, 0xbb780, 0xa3c70, matched throughout; control 49,
// aligned/masked [35/27 best]): retail's shape (bool false first, true after the attach, NONE in the flagged else) 77 (160 B,
// re-measured: retail's BL result, but `f` cached in EBP); one combined test `object_index != NONE && !(flags & 0x10)` with
// the entity's index stored in each arm 66 (176 B: the store between the test and the object read makes the data pointer
// reload from the kept table pointer as retail [45/37]); that with the object read and attach through the stored index 65;
// with the store and attach through the existing 0xbb780 66. Diagnostics (a cast that only steers, not keepable): on the
// combined form the header indexed by `(word)object_index` 64 [35/27: the object read is then retail's instruction for
// instruction]; on retail's shape alone 72 (index rebuilt as retail, data load still shared). Reading: retail's reload of
// the data pointer needs a store between the header test and the object read, and its rebuilt index needs the header
// lookup built from a different index expression than the object read's; retail's only store is before the NONE test.
// M3 lane 2 r110 (fast with 0xa5b10/0x108e10/0xbb780/0xa5a00/0xa5b40/0xa5b80, matched throughout; control 49; R = retail's shape,
// bool false first, true after the attach, NONE stored in the flagged else, 77 at 160 B). Finding: retail's second lookup (data
// pointer loaded again from the table kept in EDX, index masked and tripled again, scale-4 address) is what VC emits when the
// object read has two predecessors: global loads survive a join, expression CSE does not. With the flagged arm storing NONE and
// falling into `if (entity->object_index != NONE)` the object read is retail's instruction for instruction, 53 at 177 B (left:
// the unthreaded `cmp [edi + 8], -1` retest and the result's home). The retest on a `valid` flag 73 (176 B, threaded before CSE,
// lookups shared), on the index local set NONE in the flagged arm 75 (160 B), that nested under the NONE test 75. So the source
// has a second path to the object read that is removed only after CSE. Other forms: the entity's index stored again between the
// header test and the object read 42 at 176 B (retail's BL result, EBP window and data reload; the second store stays, the index
// product is shared), with the read through the local 42 (same code); the store written in each arm 78 (188 B); every index read
// from the entity 77; the entity's first field in a named local 77; the header test behind a repeated validity check (an inline
// predicate with a result variable or two returns, `index == NONE || !flag`, a flag local under its own NONE test) 64/64/75/64
// (the predicate's bool is materialised); diagnostics, removed: an empty `if` (five spellings) or an empty inline call under a
// condition (four) ahead of the object read 77 each (gone before CSE). Body unchanged.
// The saved result register and shared lookup still differ. Bind the shared virtual-call size, state,
// size then state, or state then size. Creation-validity result 49/49/49/49. Attachment-success
// result 77/77/77/77 at 160 bytes, with the last argument still cached in EBP.
// Shared header/datum accessor at flag/store/both 49/49/49; with attachment-set Boolean
// 77/77/77; both with a shared table local, validity/attachment result 49/78.
// The two reads still share the scaled address. The attachment-set result shortens to
// 160 bytes. Original body restored.
// M3 lane 6 r206 (fast with 0xa5a00, 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10 and 0xbb780, matched throughout; control 49;
// R = retail's shape, bool false first, true after the attach, NONE stored in the flagged else, re-measured 77 at 160 B):
// the object read through a forced-inline getter that returns NULL for NONE (a join the inliner leaves before CSE) on the
// long result 64 (185 B: its test is not folded), on R 77 (folded before CSE, lookups shared); the object read through the
// table's data field viewed as a typed header pointer (`*(s_object_header **)(table + 0x44)`) on the long result 49 and on
// R 77 (same code each: the two data loads are merged whatever their type); R with a char or byte result 70 / 70 (176 B).
// M3 lane 5 r215 (fast with 0xa5a00, 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10 and 0xbb780, matched throughout; control 49; R =
// retail's shape, bool false first, true after the attach, NONE stored in the flagged else, re-measured 77 at 160 B). On R:
// the whole header address returned by value from an inline accessor as a one-pointer aggregate, at both lookups, at the
// flag test only, at the object read only 77 / 77 / 77 (a computed address in an aggregate is scalar-replaced, unlike the
// copied data pointer of the 42 form); the flag test through an inline predicate that tests NONE again inside, with a
// result variable set under the flag test 77, with three returns 77; through an inline header getter that returns NULL
// for NONE 77; through an inline "usable" predicate (false for NONE, false when flagged) 77; that predicate as the only
// test with the flagged clear under `else if (object_index != NONE)` 77; the object read through the NULL-for-NONE header
// getter 77 (all nine the same code as R: every join is folded before CSE). Diagnostics, reverted at once (an unreachable
// call given a parameter's address keeps it memory-homed; not a keepable form): `f` so 78; `e` and `f` so 53 with the first
// difference at +0x3a (retail's whole head, `xor bl, bl` and both arguments re-read from their slots; what is left is only
// the one shared lookup, 16 bytes short); `entity` so 70; all five so 65. So the uncached `e`/`f` and the BL result follow
// from the two separate lookups, not the other way round.
// Attachment helper after repeated/guarded single publication 42/73; invalid-index guard 69; two guards 73; header rejection first and full index 75.
// Attachment helper with late success 79; publication in the admission test 77; single accepted-or-rejected publication 75. NOT kept: all raise the score.
// MiniMax R (11-20): no new form, no lower score (8): the second lookup truncates its index with a word cast where
// retail masks the full-width index, and the object index is stored again inside the branch where retail stores it
// once; the shared mask form gives both lookups one index computation (42) and the store-free form moves the value's
// stack home and adds a frame pointer (77).
// MiniMax G (11-20): the second lookup's index is only independent of the header lookup with the word cast,
// and that gives retail's `movzx ecx, ax` where retail has `mov ecx, eax; and ecx, 0xffff`; an unsigned-long
// index folds to the same value as the header's, so both lookups share one index computation (42). What still
// differs is that instruction, the inner store of the object index that retail does not repeat, and two bytes
// of padding after the last return.
// M3 lane 2 r124 (fast with 0xa5b10/0xbb780/0x108e10/0xa5a00/0xa5b40, all matched each run; this body 8): the plain bool
// form (no repeated store, no cast) re-measured 77 (160 B). On it, modelled on the matched sibling definitions (0x9ba90,
// 0xa4880 and 0x9aeb0 clear their slot under a NONE test and then store): the object's entity link cleared under a NONE
// test before the store 62 (190 B: retail's head, EBP borrowed around the header test and the data reloaded, but the
// conditional clear stays in the code, the two object lookups not being one address to the compiler); that with the
// store and attach on the entity's stored index 95 (201 B); an unconditional clear, then the store and attach on the
// entity's stored index 71 (188 B). On this body: the store and attach through the existing 0xbb780, given the local 42
// or the entity's stored index 42 (176 B each: the inlined callee's index is shared with the header test's again).
// Retail's header test with EBP pushed and popped around it occurs in no other function of the image, so no matched
// function shows the source form.
// M3 lane 1 r141 (fast with 0xa5b10, 0x108e10 and 0xbb780, matched throughout; control 8, left: `movzx ecx, ax`, the second
// store and the data reload where retail has the reload, `mov ecx, eax` and `and ecx, 0xffff`). On this body: the object
// read indexed `(short)object_index`, `(long)(word)object_index`, `(word)(short)object_index` or through a word local
// declared after the first store 8 / 8 / 8 / 8 (the same code: every narrowing spelling gives the movzx); the word cast on
// the header test and the plain index at the object read 14; the attach given the entity's field 21; the second store as
// a self-assignment of the entity's field with the object read through that field 42 (the store stays, the index is
// forwarded and shared); the second store kept with the object read through the entity's field and no cast 42. With no
// second store: the object read through the entity's field 77 (160 B); `(short)object_index` 71; the header test behind
// `object_index == NONE || !(flags & 0x10)` under the NONE test 75 (160 B), that guard on the entity's field 75; the
// flagged clear under one `object_index != NONE && (flags & 0x10)` test with the valid block in `else if
// (entity->object_index != NONE)` 75, with the block's lookups and attach through the entity's field 82 (157 B), every
// index read from the field 82, the valid block nested as `if (object_index == NONE || !flagged) { if
// (entity->object_index != NONE) ... } else clear` 75, the else-if on the local 75 (each retest of the stored field is
// forwarded and threaded before the lookups are merged, so no join is left in front of the object read). Diagnostic,
// removed at once (a made-up 16:16 bit-field view of the index): at the object read from the field or the local, with
// and without the second store, at both lookups, at the header test only 42 / 77 / 42 / 77 / 77 / 77 (a bit-field
// read is canonicalised to the same mask and shared). The store and attach through the existing 0xbb780 (retail's code
// from the object read to the attach call is that function's body): with the second store kept 42, given the entity's
// field 42, given `(word)object_index` 45 (179 B); with no second store and the flagged arm clearing the local and
// storing it 77 (160 B), given the entity's field 77 (the expanded lookup is merged with the header test's each time).
// A 1200 s permuter run (121 tries) found nothing below 8. Body unchanged.
// M3 lane 7 r208 (H2M_FAST with 0xa5a00, 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10 and 0xbb780, matched throughout; control 8).
// On retail's shape (77): the flag test through an inline predicate taking the index by const reference 77; the object
// read through an inline getter taking the index by const reference 77 (both the shape's code). A new retest: the
// flagged arm storing NONE inside the NONE test and the valid block under `if (entity->object_index == object_index)`
// 56 (176 B: the data pointer is reloaded as retail, but the scaled index is shared, `shl ecx, 2`, and the retest
// `cmp [edi + 8], eax` stays in the code), with the comparison's operands exchanged 56. On this body: the object read
// indexed `(dword)object_index` re-measured 42 (shared index). Reading: the scaled index is shared whenever the object
// read is dominated by the header test, even across a join; retail's recomputed index needs a path to the object read
// that skips the header test until after CSE. Body unchanged.
// M3 lane 12 r166 (fast screen; control 8), all on this body: `result = false;` again at the top of the flagged arm 63;
// the second store moved after the object field store 69; the object read through a const-reference-bound header
// pointer taken before the second store 64; the flag test through a const-reference-bound header pointer 40 (178 B,
// first difference back at +0x3a); the bool declared after the creation call 34. Body unchanged.
// M3 lane 6 r224 (H2M_FAST; control 8): the second store replaced by `__assume(entity->object_index == object_index)` with
// the plain object read 77 (160 B, retail's-shape code); the `(dword)` cast on the header test's index only, second store
// kept, plain object read 42 (lookups shared); `result` declared ahead of `value` 8 (same code); no store before the NONE
// test, the index stored at the top of the non-NONE arm and in the NONE else arm 68 (179 B: the two arm stores are not
// merged into one store ahead of the test, and the header address is formed whole and reused for the object read); the
// entity's index field bound by a reference and used as the index everywhere 82 (157 B). Body unchanged.
// M3 lane 8 r222 (H2M_FAST with 0xa5b10, 0x108e10 and 0xbb780, matched throughout; control 8): file-local forceinline
// helpers taking the index by `long const &` (a header-flag predicate, an object getter): the getter at the object read with
// the second store and no cast 42, the predicate at the header test with a plain object read 42, both 42, both without the
// second store 77 (160 B), the predicate alone without the second store, word read kept 71; the header test as
// `(flags & 0x10) == 0` 8 (same code); the object read as `OBJECT(object_index & 0xffff)` 42 (the double mask folds and
// is shared), that with the header test on `(word)object_index` 14 (the object read is then retail's `mov ecx, eax; and
// ecx, 0xffff`, the header test takes the movzx); the second store moved ahead of the header test (word read kept) 70.
// Body unchanged.
// M3 lane 4 r246 (H2M_FAST with 0xa5a00, 0xa5b10 and 0xbb780, matched throughout; control 8): a copy of the index set NONE
// in the flagged arm with the valid block under a retest of the copy 75 (160 B: threaded before CSE); the flag test through
// a forced-inline predicate on retail's shape 77 (merged as a plain inline is); on this body the object read as a byte
// offset `data + (index & 0xffff) * 12 + 8` with no word cast 42 (the index product is still shared); retail's shape with
// the flagged arm first and the set-and-attach through the existing 0xbb780 75; the result assigned from the header test
// and then tested 79 (184 B). Body unchanged.
// M3 lane 7 r216 (H2M_FAST with 0xa5b10 and 0x108e10, matched throughout; control 8): the header flag test read as
// the header's first dword `& 0x100000` 8 (same code, narrowed to the byte test), with the object read unmasked (second
// store kept) 42, with no second store and a plain object read 72 (176 B: `test dword [ecx], 0x100000`, the header
// address shared, f in EBP); the flag read as the header's byte [2] 8, with no second store 77 (160 B); the object read
// as header-pointer arithmetic `(header *)data + (index & 0xffff)` 42, with no second store 77 (160 B). Body unchanged.
// M3 lane 12 r175 (H2M_FAST; control 8), all on retail's shape (no second store, plain index, bool false first, true after
// the attach; 77): the object read and attach through a `long const &` to the creation result 77; the header test through a
// `const &`-bound temporary of the table's data pointer 73 (176 B: the lookups still share `shl ecx, 2`, f cached in EBP);
// a second such temporary for the object read 73; the header test through a reference bound to a local copy of the table
// pointer and both lookups through it 78. Diagnostic, not keepable (it takes the object table global's address): both
// lookups through a reference bound to the global itself 42 (retail's EBP window and data reload, the scaled index still
// shared), with the object read indexed by the entity's field 42, the header test alone through it 77. Body unchanged.
// M3 lane 5 r236 (H2M_FAST with 0xbb780, matched throughout; control 8), no second store unless noted: the NONE test on the
// entity's field, the rest on the local 77 (160 B); 0xbb780 given the local with the tests on the field 77; every read after
// the store through `entity->object_index` (NONE test, header test, 0xbb780's index, the v31 call) 67 at 176 B: the object
// read's index is then recomputed `mov ecx, eax; and ecx, 0xffff` as retail (the only form so far that does not share
// it), but the data pointer stays shared in EDX and `f` is cached in EBP (no EBP window); the same with the call result
// stored straight into the field (no local) 67; the other seven field/local mixes of the NONE and header tests with
// 0xbb780 or the plain store and attach 77/82; that form with the second store `entity->object_index = object_index` before
// the call 42 (the data reload and window come back, but the scaled index is shared again), with the field stored to
// itself 45 (179 B); the current body with `(word)entity->object_index` at the object read 18. Diagnostics (allowed only
// with a match, reverted): on the 67 form `e` and `f` read at the v31 call through const volatile casts of their addresses
// 45 (retail's whole head to +0x3a; left: data shared in EDX where retail keeps g_4e0300 in EDX and reloads data after the
// EBP window), `f` alone 68, `f` through a pointer to it 67. Also on the field-read form: the flagged clear first
// (`if (index != NONE && flagged) index = NONE;`, flat or nested) and the valid block under a retest of the field 67 / 67
// (the retest is threaded away). Lead: the 67 form plus a barrier that emits no code between the header test and the
// object read.
// M3 lane 7 r217 (H2M_FAST), at 8: no second store with the object read masked and `result = true` ahead of the field
// store 72; the object read as `OBJECT_HEADER((word)object_index)->object` 8 (same code); the attach passed
// `entity->object_index` 21; no second store with the object lookup and the attach both through `entity->object_index` 82
// (157 B); the second store moved after the field store 69.
// M3 lane 7 r219 (H2M_FAST; control 8): the flag test inverted (clear first, valid block in the else) 33; `result = true`
// ahead of the attach call 76 (182 B). The field-read form (call result stored into the field, every later read through
// `entity->object_index`, store and attach through 0xbb780) re-measured 67: on it `result = true` ahead of the 0xbb780 call
// 61 (178 B), the flag test inverted 67, `result` declared ahead of `value` 67 (same code); its listing has retail's
// recomputed index but `f` cached in EBP and the data pointer shared in EDX, so no EBP window.
// M3 lane 7 r222 (H2M_FAST with 0xa5a00, 0xa5b10, 0xa5b40, 0x108e10 and 0xbb780, matched throughout; control 8):
// retail's shape with 0xbb780 given the local re-measured 77 (160 B); diagnostic, that with the header flag test moved
// into a function of another file, so that both lookups come from bodies inlined at link time, 77 (the same code: the
// merge does not depend on where the lookups are written); the flagged arm clearing the field and the valid block under
// `if (entity->object_index != NONE)` with 0xbb780 on the field 67 at 176 B (the data pointer is reloaded from the kept
// table pointer and the index recomputed from the re-read, as retail does, but the re-read and its `cmp ecx, -1` stay);
// a flag cleared in the flagged arm and tested after it, 0xbb780 on the field or on the local, 75 / 75 at 160 B (the
// flag test is threaded before the lookups are merged). Reading: retail's reload needs a path with a pointer store to
// reach the object read while the lookups are merged and to be gone afterwards; no form here does both.
// M3 lane 6 r238 (H2M_FAST with 0xa5b10, 0xbb780, 0x108e10 and 0xa5a00, matched throughout; control 8). Reading: the
// EBP window is the pass after allocation loading the header test's memory operand into the first dead register; retail
// keeps the table pointer in EDX across both lookups and loads the data pointer twice, so the first data load's reach
// ended between the header test and the object read (as a store through a pointer ends it) while the entity's stored
// index was still forwarded from EAX. Field-read form (call result stored into the field, every later read through it,
// store and attach through 0xbb780) re-measured 67; on it the write-only barrier ahead of the 0xbb780 call 67 (same code),
// the read-only barrier 57 (179 B); a self-copy of the entity's first field there 67 (removed before the loads are
// merged); that field read into a named local, stored back and passed to 0xbb780 39 at 176 B (first +0x3a: retail's
// head; the store is removed and both indexes are recomputed from EAX, but the data pointer stays in EBP across both
// lookups); a self-assignment of the address-taken value local 67; the identifier in a named local 67. On this body: the
// write-only barrier in place of the second store 71 with the word read, 77 (160 B) with the plain index; the second
// store written as a read of the field stored back 8 with the word read (same code), 42 with the plain index; the first
// field stored back in place of the second store 77 (160 B, plain or field index), 50 with the word read. Body unchanged.
// M3 lane 7 r225 (H2M_FAST; control 8; R = retail's shape, no second store, plain index, 77 at 160 B): R with the header
// test on `entity->object_index` 77; R with the object read as `OBJECT_HEADER(object_index)->object` 77; R with the
// result declared after the creation call 80 (158 B); `value != 0` 8 (same code); the second store moved after the
// object read 69. Diagnostic: the back end's allocator search on R (20 forced decisions) finds nothing near a match
// (best 51): the difference is made before allocation (the two lookups merged), so the allocator readings do not reach
// it. Body unchanged.
// M3 lane 13 r155 (H2M_FAST with 0xa5b10 and 0xbb780, matched throughout; control 8; R = retail's shape with 0xbb780
// given the local, re-measured 77 at 160 B; F = the field-read form, re-measured 67 at 176 B). Reading of F against
// retail: both recompute the index, but F shares one data pointer (EDX) and caches `f` in EBP, where retail keeps the
// table pointer in EDX, loads the data pointer twice and reads `f` from the stack at both calls. Forced allocator
// decisions (diagnostic) do not give that: with the shared header address or the shared data pointer left without a
// register (R 65, F 79) the value gets a stack home and is not loaded again from the table, so retail's second data
// load is a real second load, made because the first was no longer valid when the lookups were merged. New forms: the
// header test through a local copy of the table pointer (`s_record_pool *headers = g_4e0300;`) declared in the NONE
// block, on F 67 (same code), on R 77 (same code); that local declared at the function's top, ahead of the creation
// call, on F 53 at 183 B (the table pointer is loaded before the call and kept in EBP across it); diagnostics, removed
// at once: the header flags read through a volatile byte view on F 67, on R 77 (same code each: a volatile read does not
// end the data pointer's reach); the header test through a reference bound to the table global on F 67 (same code).
// The retest form (flagged arm storing NONE, then `if (entity->object_index != NONE)`) re-measured 67 at 176 B with
// its re-read and compare. Body unchanged.
// M3 lane 16 r189 (H2M_FAST with 0xbb780 and 0xa7870, MATCH throughout; control 8; R = retail's shape, no second store,
// re-measured 77 at 160 B): the second store kept with the object read through the re-read field 42 (the index is
// shared); the flagged arm clearing both the field and the local with the valid block under a retest of the local 75
// (160 B); the valid block under `if (result)` with the result set in the header test's clear arm 72 (176 B); R through
// 0xbb780 with that function's own body given a local copy of its index, of the table pointer, or of the object pointer
// (its bytes unchanged) 77 / 77 / 77: the copies fold before the two lookups are merged. Body unchanged.
// M3 lane 3 r309 (H2M_FAST with 0xbb780 and 0x108e10, MATCH throughout; control 8). A store through a pointer local
// ends cached field reads, so placed between the two lookups: the field-read form with the read index stored back
// through a `long *` to the field and 0xbb780 given the local 45 (179 B); the creation result stored through a `long *`
// to the field (the flagged arm's NONE the same way) with the object read on the field 68; the field bound by `long &`
// and used as the index everywhere 82 (157 B). Join markers: retail's shape with `do {} while (false);` ahead of the
// object read 77 (160 B); the field-read form with 0xbb780 and that marker 67 (same code as without it). Body unchanged.
// M3 lane 4 r262 (H2M_FAST with 0xbb780, MATCH throughout; control 8). Tracer reading of retail's plain shape (R, no
// second store, plain index, re-measured 77 at 160 B): the header address is one shared value kept in ECX across the
// header test and the object read, and `f` (two uses) takes EBP for the whole body; retail keeps only the table global
// (EDX) across the test, gives the data pointer EBP inside the test block alone and loads it again for the object read.
// Forms, with a file-local inline taking the pool pointer and the index (`&((s_object_header *)pool->data)[index &
// 0xffff]`, as matched 0x151ea0's getter does): R with the header test through it 77, the object read through it 77,
// both 77 (160 B each: same code as R); this body with the object read through it in place of the word read 42, with the
// header test through it as well 42 (the scaled index is shared again). Body unchanged.
// M3 lane 5 r249 (H2M_FAST; control 8). The base type's own field store (`c_object_type_definition::v21`, matched,
// another file, the same `if (index != NONE) field_d4 = field0` that retail runs here) called directly in place of the
// second store and the hand store 77 (160 B: inlined and merged with the header lookup); with the second store kept
// ahead of it 42 (the data pointer is reloaded, but the scaled index is shared); the second store kept and 0xbb780 given
// the re-read field 42; the header test on the re-read field with that call 77; that call, then the second store 72.
// Reading: retail keeps the table global in EDX but reloads the data field and recomputes the index from EAX, so at the
// merge the object read uses a value the header test does not share; no form here does that.
// M3 lane 15 r151 (H2M_FAST with 0xbb780, MATCH throughout; control 8; R = retail's shape, no second store): one
// `valid` bool (`object_index != NONE && !(flags & 0x10)`) with the valid block under `if (valid)` and the clear in
// `else if (object_index != NONE)` 77 (160 B: the test is threaded before the lookups are merged); R with the owner
// value read into a local ahead of the store 77; this body with the object read and the attach both through the
// entity's re-read field 46; R with the flag test inverted (clear arm first) and 0xbb780 given the local and the
// entity's first field 75; R with only the object read through the entity's re-read field 77 (the re-read is
// forwarded before the merge when no store lies between). Body unchanged.
// M3 lane 5 r254 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, control 8; R re-measured 77, F with the
// store and attach through 0xbb780 re-measured 67). Retail scan: this is the only function in the image that tests the
// header flag and then reloads the table data. Forms: a by-value copy of the entity between the two lookups with its
// fields given to 0xbb780, on F, on the local form, or with the store and attach written out, 114 each (frame +0x18:
// the copy is kept and the data pointer stays shared, so a store to a local that never escapes does not end its
// reach); `result` raised through a file-local inline taking `bool &` ahead of the object read, on R 72, on F 61; the
// second store through a file-local inline taking `long &` with the plain index 42, the second store kept with the
// store and attach through 0xbb780 on the re-read field 42 (the listed plain-index code); a file-local attach inline
// whose parameters are `dword const &` (converted temporaries) for the value, the index or both, on F 67 each and on R
// 77 each (the temporaries fold before the lookups are merged). Diagnostic, a lead: the out value stored again from
// `d` between the two lookups, on R 63, on F 53: on F the data pointer is then reloaded through the kept table pointer
// and the index masked again from EAX, as retail does, with no field store; what is left is the emitted store of the
// out value itself and `d` cached in EBP for it. So the reach is ended by a store to memory that has really escaped
// (the out value's address goes to the first virtual call; its home is the incoming slot of `d`, and the entry's `mov
// [esp + 0x1c], eax` is `value = d` written over `d` itself); retail has such a store between the lookups before code
// generation and none in its bytes.
// M3 lane 14 r165 (fast screen with 0xbb780, MATCH throughout; control 8): the creation result as `long const` 8 (same
// code); as `dword` 8 (same code), that without the word cast 42 (shared again: the type does not split the two
// index expressions); the out value passed as `&d` with no `value` local 70 (the entry's self-store goes, first +0x1);
// `result = true` as the valid block's first statement 76 (182 B); the header test on `entity->object_index` 8 (same
// code), that with the object read on the plain index 42 (the field read is forwarded before the lookups are merged).
// Body unchanged.
// M3 lane 11 r178 (fast screen with 0xbb780 and 0x108e10, MATCH throughout; control 8): the object read indexed
// `(dword)object_index % 0x10000` 42 (folded to the mask before the lookups are merged), that without the second store
// 77 (160 B); the header flag test positive with the clearing arm first 33; `char result` 23 (180 B); the header test
// through a named header pointer 8 (same code). On retail's plain shape (77) the whole header address is one shared
// value (`lea ecx, [ecx + edx*4]`, then `[ecx + 2]` and `[ecx + 8]`) and f takes EBP for the body. Body unchanged.
// M3 lane 8 r250 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape, no
// second store, plain index, re-measured 77 at 160 B). On R, through the existing getters of the slot handler header
// (included ahead of this function): the header test through `object_header_get` 77, that with the object read through
// `object_get` 77; the store and attach through 0xbb780 with the header test through `object_header_get` 77; the
// creation result stored by a chained assignment (`long object_index = entity->object_index = v29(...)`) 77 (all the
// same code as R: the getters' pool lookups merge like the macro's). Body unchanged.
// M3 lane 2 r165 (h2m fast with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape, no
// second store, plain index). On R: the object read's pool data read through a dword view of the field 77 (the load
// type does not split the two lookups); the object read's index taken from a 16-bit bit-field overlaying a copy of
// the index 77 (folds to the mask); the clear as `if (index != NONE && flagged) entity->object_index = index = NONE;` and
// the attach block under a separate `if (index != NONE)` 75 (160 B: threaded first, then merged); that with the flagged
// arm returning false 75. LEAD (diagnostic shape, not retail's flow): the clear arm storing only the entity's field and
// the attach block under `if (entity->object_index != NONE)` 53 (177 B): the object read is then retail's exactly (pool
// data reloaded through the kept table pointer, index masked again from EAX) because its block is a join with a store
// on one incoming edge, but the re-test stays (`cmp [edi + 8], -1`) and f takes EBP. So retail's object read sat in a
// block that the optimiser saw as a join when it merged expressions, and a later pass removed the other edge.
// M3 lane 2 r166 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): the clear as
// `entity->object_index = object_index = NONE;` 8 (same code); the header test indexed through `(word)object_index` as
// well 48 (the scaled index is shared again); retail's shape (no second store, plain index) with the entity store moved
// into both arms of the NONE test 68 (179 B: the stores are not hoisted and the lookups merge); the flag test as
// `(... & 0x10) == 0` 8; the creation result by a chained declaration on this body 8 (both the same code). Body
// unchanged.
// M3 lane 1 r184 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): the creation result stored
// straight into the entity and read back into the local 8; the NONE test on the entity's field, the rest on the local 8;
// `result` declared ahead of `value` 8 (the three the same code); the object read indexed by `entity->object_index`
// after the second store (no word cast) 42; the second store moved ahead of the header test 70. Body unchanged.
// M3 lane 11 r184 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape, no
// second store, re-measured 77 at 160 B): R with `__assume(object_index != NONE)` at the top of the unflagged arm 77, at
// the top of the NONE block 77; this body with it in the unflagged arm 8; R with the header test through a
// const-qualified header view of the pool data 77 (all the same code: the assumption adds no block boundary ahead of
// the merge). Body unchanged.
// M3 lane 2 r169 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). A file-local
// inline holding the header flag test and the clearing store, returning whether the object can be used (early returns
// or one result variable, `inline` or `__forceinline`): with every read through the entity's field 82 (157 B) each, with
// the local index 75 (160 B) each; that inline also holding the NONE test 75 (160 B) (all threaded before the lookups
// are merged, as the flag forms were); a void inline that only clears the field of a flagged object, with the valid
// block under a retest of the field 35 (176 B: the reload and `cmp ecx, -1` stay, the object read is retail's). The
// local cleared in the flagged arm and ONE field store at the join, ahead of a retest of the local (`if (flagged)
// object_index = NONE; entity->object_index = object_index; if (object_index != NONE) { ... }`, the creation result
// stored first as now) 38 at 176 B: everything from the object read to the end is retail's (data pointer reloaded
// through the kept table pointer, index masked again from EAX, e and f read from the stack, no EBP home), and what
// differs is the join itself, which is not threaded (`je; or eax, -1; cmp eax, -1; mov [edi + 8], eax; je`, where
// retail jumps straight to the clearing block); that with the object read through `(word)` 68, through the field 38;
// the same join with the retest on the field 38; without the first store (one store at the join only) 68 (f takes
// EBP); the flagged arm clearing local and field, the other arm storing the local, then the retest of the local 42;
// the flagged arm storing NONE and reading the local back from the field ahead of the retest 75 (160 B, threaded
// early); the join store as a conditional expression (`flagged ? NONE : object_index`) with a retest of the field
// 45; a named `deleted` bool, the clear under it and the valid block under `!deleted` 72; the flag test positive
// with the clearing arm first and no second store, re-measured 75 (160 B: a store in the sibling arm written first
// does not end the data pointer's reach). Reading: a store at a join gives retail's object read without any second
// store on the valid path, but this build threads a retest only when the join holds nothing else (and then merges
// the lookups), so the form that joins, stores and is then threaded was not found.
// M3 lane 15 r165 (h2m fast with 0xbb780, 0x108e10, 0xa5b10 and 0xa5a00, MATCH throughout; control 8; R = retail's shape,
// no second store, plain index, re-measured 77 at 160 B). A block operation that leaves no store behind as the thing
// that ends the data pointer's reach (diagnostics, on R, ahead of the object read): a zero-length memset of the entity
// 52 (180 B); a zero-length memcpy of the entity onto itself 39 at 176 B (the data pointer is reloaded through the kept
// table pointer, but the scaled index stays shared and the copy leaves `xor ecx, ecx` and an EDI set-up behind); an
// empty-record assignment through the entity pointer 77 (removed before the lookups are merged); the zero-length copy
// with the object read on the entity's field 53 (183 B), with the attach argument on the field as well 52 (180 B: the
// index is then really re-read from the field where retail copies it from EAX, so retail's second lookup is on the
// local). Retests an early pass cannot fold (the flagged arm clearing the field and the local in one `index != NONE &&
// flagged` test, the valid block under the retest): `index + 1 != 0` 63 (177 B), `(index ^ NONE) != 0` 67 (178 B),
// `~index` 67 (178 B), `index > NONE` 45 (181 B), `(dword)index < 0xffffffff` 45 (181 B); each retest stays in the code,
// none is folded after the lookups are merged. Body unchanged.
// M3 lane 5 r266 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout unless noted; control 8; R =
// retail's shape, no second store, plain index, re-measured 77 at 160 B; F = the field-read form with the store and
// attach through 0xbb780, re-measured 67 at 176 B; S = F with the entity's first field read into a local, stored back
// and passed to 0xbb780, re-measured 39). The link store as a 4-byte record assignment on R (the object's field and
// the entity's first field viewed as a one-long record) 77 (R's code: a record copy of one long is no barrier between
// the lookups); the header test through a by-value one-pointer view of the table's data on F 67, through a by-value
// one-pointer view of the table pointer on F 67, the data view on S 39 (each the base form's code: on the field-read
// forms the by-value copy is merged, where on R it gave the reload, lane 10 r121's 42). 0xbb780 reading its own index
// parameter once through its address: R 77, F 67, and 0xbb780 itself 14 (47 B: the index leaves EAX for the stack).
// 0xbb780 reading its own value parameter once through its address (0xbb780 MATCH): R 77; F 39, S's code exactly
// without the stored-back field (retail's head to +0x3a, both indexes masked again from EAX, but the data pointer
// held in EBP across both lookups and the entity's first field read ahead of the object lookup, where retail reloads
// the data through the kept table pointer and reads the field after it); both parameters so 39 (0xbb780 14). On that
// value-address form, the seven mixes of the local and the entity's field for the NONE test, the header test and
// 0xbb780's index: 77 (160 B) for every mix that reads the local anywhere, 39 with the field at all three. The object
// read's mask taken on a widened index (`(dword)((__int64)object_index & 0xffff)`, meant to keep the two index
// expressions apart without the movzx): signed 42 with the second store and 77 (160 B) without, unsigned 42 and 77 (the
// wide mask folds to the plain one and is shared); a 64-bit `% 0x10000` with the store 90 (195 B, real code); the index
// through a short widened again with the store 8 (same code). Body and 0xbb780 unchanged.
// Creating and publishing before validation 75, returning a validated handle 75, returning
// validity with the handle in the entity or a separate output 75/75. Creating and attaching
// together 143, forced inline 75. Publishing and attaching the returned handle 75, returning
// the validated header 75, filtering the virtual result before attachment 75, validating
// through the published field 67. Publishing through a handle output and returning validity,
// the accepted handle, or corrected-field validity 71/75/71, validating the raw result into
// the output 71. The 176-byte forms still save EBP across both virtual calls.
// Single publication with the dispatch object accessor 77. Salted/absolute pool validation
// before the attachment helper 51/47, sharing the checked header for association 68/57.
// Salted dispatch header plus dispatch object access 84, absolute dispatch header plus
// attachment helper 47. Carrying the resolved object through association 78/63, admitting
// NONE through the salted reader 90. The unchecked pool-stride reader for the flag, object,
// both through one header, or dispatch flag plus fixed-stride object scored 48/49/79/48.
// Its runtime stride multiply survives where retail scales the index by the header size.
// Single handle publication and the association helper with the update mask cleared
// on failure, carried past attachment, or cleared by a compound rejection scored
// 75 each. Selecting an accepted entity for both calls scored 52. The all-type
// object lookup with an immediate, uncancelled or carried update scored 72 each.
// The existing entity-update method with a carried mask, accepted entity or
// uncancelled mask scored 71/53/71. None recovered the second header lookup.
// M3 lane 14 r180 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): retail's shape (no second
// store, plain index) as one exit with `goto done` from the NONE test and the flagged arm 75 (160 B); the value call
// through the sibling `c_object_type_definition::v23(entity, value, e, f)` called directly 32 (179 B: its NONE retest of
// the entity's field stays); this body flattened the same way with `goto done` 33; this body with `return true` after
// the value call, `return false` at the end and no result local 66; the index declared ahead of `value` 8 (same code).
// Body unchanged.
// Merging the clear and reverse-link store using branch-selected destinations, a selected
// pointer, or a conditional lvalue scored 70/70/70. Selecting the identity source
// scored 49, carrying the reverse link or selecting its destination at the join
// 66/77, resolving the reverse link or both destination and identity 72/49.
// M3 lane 11 r194 (H2M_FAST with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): the second store made
// conditional (`if (entity->object_index != object_index) entity->object_index = object_index;`) with the plain index 77
// (160 B: the forwarded compare folds before the lookups are merged); the object read indexed `((dword)object_index << 16)
// >> 16` with the second store kept 42 (folds to the mask and is shared); the field-read form (call result stored into the
// entity, every read through the field, store and attach through 0xbb780) with early returns and no result local 69 (the
// index is recomputed from EAX, the data pointer still shared in EDX); that form with the out value passed as `&d` 76
// (first +0x0); that form with the store and the NONE test in one condition 67 (same code). Body unchanged.
// Resolving the header, flag address, nonempty header, or header array before publishing the
// handle scored 73/80/78/70 with the association call, or 77/80/78/70 with the base entity
// method and dispatch. All changed the entry saves before the virtual creation call.
// Carrying the admitted pool or header array into association scored 37/71. Acquiring either for a
// created handle and discarding it on rejection scored 70/74, or 64/69 when publishing the filtered
// handle once. Guarding the optional update with the pool or array scored 37/71, returning on a missing
// pool 66. The pool form reloads its data but keeps the scaled index and tests the pool for NULL.
// M3 lane 5 r276 (fast screens with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape, no
// second store, plain index, re-measured 77 at 160 B). On R: `do {} while (false);` at the top of the unflagged arm 77,
// ahead of the header test 77 (an empty block ends no reach); the deleted test bound to `bool const &` 64 (176 B: the
// flag is built with shr/and and stored to the stack, f in EBP); the table's data field bound as `void *const &` for
// both lookups 78 (160 B); the masked index bound as `long const &` for both lookups 77 (160 B). Body unchanged.
// Reconstructing the accepted handle from its validated slot after initial publication scored 74,
// at publication 87, with a single full-handle test 89, or with rejection clearing the slot 87.
// Carrying the admitted generation to publication scored 93, testing it after publication 107,
// and retaining it after initial publication 86. Joining the high half and slot before a single
// publication scored 68 at 191 bytes. The second mask and the repeated entity store still differ.
// M3 lane 16 r222 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, matched throughout; control 8). Lane 5 r236's lead measured:
// the field-read form with a compiler barrier between the header test and the 0xbb780 call 69 (the barrier also re-reads the
// entity's index from memory, where retail takes it from EAX). On retail's shape (no second store, plain index): the object
// read masked with an unsigned constant 77, the table's data read through a const-qualified access at the object read 77;
// that access on the field-read form 82 (157 B); the entity's first field named ahead of the object lookup 77 (160 B); the
// header test through a bit-field member 77 (160 B). That bit-field test on main's body 8 (same code). Body unchanged.
// Returning the full handle with the flag byte, header, flag address, header array or pool for
// association scored 82/44/46/75/45. Returning the array or pool with the absolute slot for
// validation and associating with the original handle scored 52/41. Returning the pool and full
// handle for validation and passing the original handle to 0xbb780 scored 0 at 176 bytes.
// Not kept: that lookup is a second, file-local accessor for the object header beside OBJECT_HEADER (a pool-and-handle
// pair made only for this function), and in the full link it also costs 0x24cf66 (two frame loads
// exchange order).
// Writing a changed creation handle before validation scored 73 through the return value
// or 60 through the entity. Writing only a changed accepted handle scored 60/65 through
// those two paths. Clearing only a different rejected binding scored 64, guarding both
// accepted and rejected writes 68. Filtering then publishing a change scored 65/64.
// Guarding the reverse link scored 68, guarding both endpoints 57, using the base link
// method with a changed forward/reverse link 76/58. All saved EBP at entry.
// The accepted lookup still repeats the handle store and zero-extends the slot.
// Getting the slot from the checked header's position scored 97 for association,
// 101 for a single accepted publication, 113 for a shared slot join and 83 for
// publishing the recovered key while dispatching the original. Intersecting the
// requested state with the creation output in its slot at admission or creation
// scored 63/65, in a separate mask at admission or notification 74/73. Checking
// consumed bits scored 64, cancelling rejected updates 64 and carrying the
// accepted subset of the incoming request 72.
// M3 lane 8 r271 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). The attach through the
// existing 0xbb780 (retail inlines its body here: the object read masks with `and`) on this body, second store kept, 42;
// retail's flow with 0xbb780 and the header read through a file-local (pool, index) inline 77 (160 B: an inline's
// parameter copies are merged like the macro's); the flagged clear as its own test with 0xbb780 under a retest of the
// field 53 (177 B, the retest stays); the header test on the stored field with 0xbb780 on the local 77; the flagged arm
// clearing and returning false, 0xbb780 after it 75 (160 B). Body unchanged.
// Selecting the entity identity address for attachment, filtered handle publication
// or the success result scored 75/83/79. Selecting the forward object field for
// the same roles scored 69/74/56. Carrying the forward field to the optional update
// before or after dispatch scored 34/34 at retail length. Both merged the header
// lookups. Selecting it only for pending state scored 72, and using it for success 44.
// M3 lane 2 r190 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): the object read and
// attach through the existing 0xbb780 with no second store 77 (160 B: its inlined body shares the header address),
// with the second store 42 (re-measured); the header test as `switch (flags & 0x10)` (case 0 attach, default clear)
// with the second store and word index 33, with neither 75 (160 B), through 0xbb780 75, the flagged case first 77;
// the header test as `(flags >> 4) & 1` with neither 77 (160 B). Body unchanged.
// Scope-exit rollback released before or after attachment scored 77/77. Publishing on
// construction scored 51, ending the scope before attachment 84. Registering rejection
// for cleanup scored 77, deferring successful association to scope exit 72.
// Keeping the created handle and remaining state together locally, returning the pair,
// or filling it through an output scored 67/68/67. Returning the admitted pair,
// the attached result with remaining state, or acceptance with an output pair scored
// 116/165/108, and 76/65/67 with the stages forced inline.
// The full flag byte or NONE tested for presence first scored 66, deletion first 62.
// The rejected bit or NONE scored 70, publishing from the optional flags 70.
// Distinguishing a rejected byte by the original handle scored 62, with deletion as
// the missing default 64, or by the nonnegative byte range 61. A separate missing bit
// with cleanup by deletion or presence scored 75/70. An early failure exit scored 69,
// a byte-output reader with a deletion default or presence first 88/75. The deletion-
// first forms recovered the data-pointer reload and second AND but kept a missing-value join.
// M3 lane 5 r288 (fast screens with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape, no
// second store, plain index, 77 at 160 B; F = the field-read form with the store and attach through 0xbb780, 67 at
// 176 B). Reading of the entry: `value = d` is a load of `d` stored back to `d`'s own incoming slot, which is what an
// expanded by-value parameter with its address taken leaves, so the body may be an inline taking the six arguments by
// value. Forms: the whole body as a file-local inline taking the type and the six arguments by value, `&d` given to the
// creation call, on R 198 (43 B: it stays a call), `__forceinline` 77 (160 B, R's code); the same on F 198 / 67 (F's
// code: the parameter copies fold before the lookups are merged); the first store written at the head of both arms of
// the NONE test (no store ahead of it) 68 (179 B); F with the clear arm first 67 (same code); F with the owner value
// named ahead of the 0xbb780 call 67 (same code). Body unchanged.
// M3 lane 13 r194 (fast screen with 0xbb780, 0x108e10, 0xa5b10 and 0xa5a00, all MATCH; control 8; body unchanged).
// Tested whether retail's second lookup comes from a store between the lookups that the compiler removes late. It
// removes none: the second store as `entity->object_index = entity->object_index;` 42 (176 B, the store kept); the
// field-read form with that self-store ahead of the attach through 0xbb780 45 (179 B: all retail's but the 3-byte
// store and `this`/entity in EDI/ESI swapped), without the self-store 67, with the attach written out 46;
// `entity->field0 = entity->field0;` in place of the second store 77 (160 B: removed early, the lookups merge); the
// field-read form with a first link store ahead of 0xbb780 76 (185 B), with the base type's own v21 called ahead of
// it 74 (183 B), with `field_d4 = NONE` ahead of it 71 (187 B); the local form with the first link store 51
// (183 B), with the qualified v21 56 (181 B). Retail keeps calls to an empty function elsewhere (0x175f40 has
// callers), so a call that vanished is unlikely too.
// M3 lane 4 r307 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): the second
// store moved after the link store 69 (176 B: the lookups merge again); `result = true` ahead of the second store 76
// (182 B); the entity's first field named in a `long link` before the link store 8 (same code); the link store and
// attach through the existing 0xbb780 called with `(word)object_index` 45 (179 B); the value call on the local
// instead of the entity's field 42 (176 B). Body unchanged.
// M3 lane 3 r354 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8): the entity's
// index stored only where each path settles it (NONE in the NONE arm, the index in the valid arm after the flag test,
// no store ahead of the NONE test) 79 (187 B), that with the plain index for the object read 75 (184 B); this body with
// the plain index 42, with an unsigned `(dword)` index 42 (merged with the flag test's like the plain one); the flagged
// arm first with the test not negated 33. Body unchanged.
// M3 lane 1 r210 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape, no
// second store, plain index, 77 at 160 B). Diagnostics: 64, 150 or 300 dead initialised locals at the top of R 77 each
// (the lookups still merge, so the merge does not follow the symbol count), 150 on this body 8; global optimisation
// switched off for the function on R 96 (204 B), on this body 114 (frame pointer, every value in memory: not
// informative). Forms: `result = true` after the value call 32; the entity's first field read into a local ahead of
// the creation call and stored from it 58 (181 B); the header test through a named header pointer 8 (same code); the
// flagged arm first, clearing the field and returning false, the attach after it 64. Body unchanged.
// M3 lane 7 r274 (fast screen with 0xbb780, 0x108e10 and 0xa5b10 MATCH each run; control 8). Left: the second index
// store and the `movzx` object-read index; without them the two header lookups merge. Colouring reading: on main no
// parameter takes a register (EBP stays free, so the header test borrows it in a push/pop window as retail); without
// the second store the merged header address frees a register and `f` takes EBP (priority 19), or `e` when `f` is read
// late. Forms: no second store with the object read through the entity's stored field 77 (160 B); the second store
// after the object's field write 72; no second store with a named header pointer for the flag test 77 (160 B); no
// second store with the object read through a `long const &` to the index 77 and with the flag test through it 77
// (both 160 B: the reference does not keep the lookups apart). Body unchanged.
// M3 lane 1 r213 (fast screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). Forms: the object read
// indexed by `(dword)object_index % 0x10000` 42 (folded to the mask and merged); the value call after the arms as `if
// (result && value)` 52 (177 B: `f` takes EBP and the table global is loaded twice), that on retail's shape (no second
// store, plain index) 77 (160 B); the object read through `entity->object_index` after the second store 42, with the
// attach call on the field too 46. Allocator reading on retail's shape: the header address is one candidate over both
// blocks (24, ECX) and the table data another (30); ranking either last in a forced compile leaves the code unchanged,
// and the data in EBP gives 51 with the address still merged, so a merged address is never recomputed: retail's two
// lookups were already separate before allocation. Body unchanged.
// M3 lane 13 r204 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). Retail's second lookup
// and attach are 0xbb780's body (index in EAX, `mov ebx, eax` ahead of the attach), inlined. Join forms, the flagged
// arm's NONE store ahead of a join: the creation result stored to the entity, the field cleared when flagged, then `if
// (entity->object_index != NONE)` around the attach block with the field read at each use 61 (176 B: the two lookups
// are formed apart as retail's, but the join stays as a reload and re-test of the field); that with the write and attach
// through 0xbb780 67; with the index local for the first test and the header 61; the result set in the unflagged arm,
// the field cleared in the other and `if (result)` around the attach block 72 (the constant join is threaded before the
// lookups are compared, so they merge); that with the object read and attach on the field 75. Body unchanged.
// M3 lane 2 r205 (reduced-image screen with 0xa5b10, 0xa5b40, 0xa5b80, 0x108e10 and 0xbb780, MATCH throughout; control 8;
// R = retail's shape, no second store and a plain index, 77 at 160 B). Reading: the table global is loaded after the NONE
// test and kept, the data pointer and the masked index are formed again, which is what the matched 0x10fa80 shows at
// a join one of whose paths skipped the lookup. Forms on R: a NONE test of the entity's stored index ahead of the header
// flag in one `&&` test inside the local's NONE block (the object block then joins a path without the lookup) 75, that
// with the flag indexed through the stored index 75 (160 B each: the stored value is forwarded and the test folded
// before the lookups are compared); the object read through a table-pointer local declared in the unflagged arm 77,
// that with the stored index 77, with the attach on the stored index too 82 (157 B); one table-pointer local for the
// flag test and one for the object read, both declared in the NONE block, 77 (a one-use copy of the table pointer is
// propagated and the header address shared; 0xd1540's copies each have two reads). Body unchanged.
// M3 lane 5 r301 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's shape,
// no second store, plain index, 77 at 160 B). Retail's 0x108e10 takes its index in EBX, so the `mov ebx, eax` ahead of the
// attach is only its argument. Diagnostics on whether the flag test's lookup stays apart when it is a different
// expression: the flag read as a one-bit bitfield of a flags-byte view on R 77 and on this body 8 (same code); the flag
// read through a four-byte view of the header (identifier, flags, type) on R 77; the flag read as byte 2 of the record
// through a byte pointer (`data[(index & 0xffff) * 12 + 2]`) on R 77; so the compiler merges both lookups whatever the
// spelling, and retail's second lookup needs both its data load and its masked index to come from other values. Form:
// a named header pointer used for the flag test and the object read, no second store, 77 (160 B). Body unchanged.
// M3 lane 2 r207 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). Index widths on
// the two lookups: no second store with the header test on `(word)object_index` and the plain object read 72, both
// `(word)` 84 (155 B), the header test on `(short)object_index` 72; the second store kept with both lookups `(word)` 48;
// the second store kept with the object read on `(word)entity->object_index` 18. Body unchanged.
// M3 lane 16 r248 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). Forms: no
// second store, the index re-read from the entity after the header test 77 (160 B); the second store kept with the
// object store and attach through the existing 0xbb780 42 (the scaled index shared, `shl ecx, 2`); the object read
// indexed `(short)object_index` 8 (same code); the entity store only in the valid arm of one `&&` test with NONE in its
// else 66 (the data reloads, the scaled index stays shared); the second store kept with the object read through
// `entity->object_index` 42. Body unchanged.
// M3 lane 8 r292 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8). Forms on
// retail's shape (no second store, plain index): the creation result stored to the entity and the index read back
// from it 77 (160 B); the header flags read into a named byte ahead of their test 77 (160 B); the NONE test on the
// stored field 77 (160 B). On this body: the header test on the entity's stored index 8 (same code); the object read
// through the header macro's object member on the plain index 42. Body unchanged.
// M3 lane 7 r286 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's
// shape, no second store, plain index, 77 at 160 B; R with the link store and attach through the existing 0xbb780 77,
// the same code). Reading: retail's two lookups stay apart when the first one's table pointer and index reach it
// through a by-value copy, which the compiler only sees through after it has compared the lookups. Held lead, a byte
// MATCH in the screen and in the listed fast and plain checks (0x24cf66, 0x185be0 and 0x1c4590 unchanged there):
// an unnamed two-member local (table pointer, index) set from the table global and the index local and
// copied by value into a second one, the flag test read through the copy, the link store and attach through 0xbb780
// on the index local, no second store. Not kept: the copy exists only so that the compiler does not merge the two
// lookups, the kind of form the review holds. What each half does: the table pointer alone through a copied
// one-member local 42 (the data pointer reloads as retail's, the scaled index stays shared); the index alone 77
// (160 B); both members set but read without the copy 42; the pair as the data-array header's three-member iterator
// record 87 (191 B: the copy is emitted); the table-pointer form with the attach on the entity's stored index 42.
// Other forms: the header record read by value into a local ahead of the flag test, on R 99 (200 B: the 12-byte copy
// is emitted), with 0xbb780 99. Body unchanged.
// M3 lane 5 r307 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8), on this body: the
// header test written `(flags & 0x10) == 0` 8; `result` declared ahead of `value` 8; `object_index` declared bare at the
// top and assigned from the creation call 8 (the three the same code); the attach call on the entity's stored field 21;
// `result = true` between the link store and the attach call 76 (182 B). Body unchanged.
// M3 lane 14 r212 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's
// shape, no second store, plain index): R with the index local reset to NONE in the flagged arm and the attach block
// under a second `if (object_index != NONE)` 75 (160 B: the join is threaded early and the lookups merge); R with the
// flagged arm as an early return 75 (160 B); the rejection bit in a named bool tested for the clear arm and again for
// the attach arm 72 (the bool is kept in a stack byte); on this body without the second store (object read still on
// `(word)object_index`) 71; `result` declared after the creation call 34. Body unchanged.
// M3 lane 12 r244 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8; R = retail's
// shape, no second store, plain index, 77 at 160 B). Looking for a join ahead of the object read that is threaded only
// after the lookups are compared: on R the attach index taken through a ternary on the header flag (NONE or the index)
// and tested 77; on R a repeated `entity->object_index == NONE` test guarding a store of the index ahead of the object
// read 77 (both threaded early, the lookups shared); R with the field store and attach through the existing 0xbb780 on the
// entity's stored index 77; R with the header flag read by pointer arithmetic on the table 77; on this body `if (value !=
// 0)` 8 (same code). Body unchanged.
// M3 lane 6 r304 (reduced-image screen with 0xbb780, 0x108e10 and 0xa5b10, MATCH throughout; control 8), on this body:
// the body as a file-local forceinline taking the type and the arguments by value, `&d` given to the creation call
// (no `value` local), 8 (same code); the NONE test on the entity's stored field 8 (same code); the second store moved
// ahead of the header test 70 (the frame and the register homes change); the header test on `(word)object_index` and
// the object read on the plain index, second store kept, 14; the creation result stored to the entity first and the
// index read back from the field 8 (same code). Body unchanged.
// M3 lane 7 r288 (reduced-image screen with 0xbb780, 0x108e10, 0xa5b10 and 0xa5a00, MATCH throughout; control 8).
// Allocator reading: on this body the second store ends the data load's reuse (the pool global survives it, the
// table's data field does not), and the header test's data load is a scratch temporary that finds EAX, ECX and EDX busy
// and takes EBP inside a push/pop. On R (one store, plain index, 77) a forced-ranking search over 25 single decisions
// found no match (best 51; its first difference is at +0x5, and the shared data load is not an allocator decision).
// Forms on this body: the entity's index preset to NONE ahead of the NONE test, the creation result stored only in the
// accepted arm 10 (178 B); the object read on `(long)(word)object_index` 8 (same code); the header test on the word
// index too 48; the second store moved after the object's field store 69; the second store kept and the field store
// and attach through the existing 0xbb780 42. Body unchanged.
// M3 lane 12 r246 (reduced-image screens with 0xbb780, 0x108e10, 0xa5b10 and 0xa5a00, MATCH throughout; control 8; R =
// retail's shape, no second store, plain index, rebuilt 77 at 160 B). Retail loads the table global once but reads the
// table's data pointer and forms the masked, scaled index once for the header test and again for the object read.
// Forms on R, each 77 with R's code (one address still serves both lookups): the header test's data pointer read as an
// integer (`*(dword *)&table->data`) with the offset added as integers; the object read so with the header test
// through the macro; both lookups so; the integer header test with its index read from the entity's stored field (the
// field read is forwarded first); the header flags read as a 16-bit value at +2 (narrowed back to the byte test).
// Body unchanged.
// DigitalEpidemic (2026-12-09; fast screens with 0xbb780, 0x108e10, 0xa5b10 and 0xa5a00, MATCH throughout; control 8;
// R = retail's shape, no second store, plain index). The header test reading the table's data pointer through a
// volatile view (`*(byte *volatile *)&g_4e0300->data`) gives retail's second data load for the object read without the
// second store. On R 42 (the scaled index is formed once, `shl ecx, 2`, and shared by both lookups); R with the object
// read through 0xbb780 42; the volatile view in both lookups 42; the object read on `(dword)object_index` 42 (the index
// still shared in each). The volatile header test with the object read on `(word)object_index` 39 (176 B, 39 in the
// full image too): the data loads line up with retail's, and the next divergence is the object read's index,
// `movzx ecx, ax` where retail has `mov ecx, eax; and ecx, 0xffff`. The shorter form shifts the listing, so later rows
// are flagged though the sequence lines up again; whether it accounts for every difference is open. In a 10-try fast
// permuter run from that form, the best variant scored 37 and was rejected because it swapped v31's arguments (a
// virtual call). Body unchanged.
// DigitalEpidemic follow-up: publish the handle once and use the existing 0xbb780 for
// association. Reduced control 67 (both masks emitted, one data load). A named absolute
// slot for validation also scored 67 with identical code. Reading the pointer member via
// *(byte *volatile *)&g_4e0300->data matched all 176 bytes in the reduced and plain checks.
// The volatile pool view also matched all 176 bytes and is used below.
// Publishes the new object index, rejects flagged headers, and attaches the simulation entity.
// @retail 0xa5a60
bool c_object_type_definition::v22(s_entity *entity, long b, s_entity_info *info, long d, long e, long f)
{
    long value = d;
    bool result = false;
    entity->object_index = v29(b, info, &value, e, f);
    if (entity->object_index != NONE)
    {
        // Retail reloads the pool's data pointer after the header flag check.
        // This volatile read prevents the compiler from reusing the first load.
        if (!(((s_object_header *)((s_record_pool volatile *)g_4e0300)->data)[entity->object_index & 0xFFFF].flags & 0x10))
        {
            extern void function_bb780(long object_index, long value);
            function_bb780(entity->object_index, entity->field0);
            result = true;
            if (value)
            {
                v31(entity->object_index, value, e, f);
            }
        }
        else
        {
            entity->object_index = NONE;
        }
    }
    return result;
}

// @retail 0xa5b10
bool c_object_type_definition::v23(s_entity *entity, long b, long c, long d)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		v31(entity->object_index, b, c, d);
		result = true;
	}
	return result;
}

// @retail 0xa5b40
bool c_object_type_definition::v24(s_entity *entity)
{
	bool result = false;
	if (entity->object_index != NONE)
	{
		if (!v30(entity->object_index))
		{
			function_bb7b0(entity->object_index);
			function_b8540(entity->object_index);
		}
		entity->object_index = NONE;
		result = true;
	}
	return result;
}

// @retail 0xa5b80
bool c_object_type_definition::v25(s_entity *entity)
{
	long index = entity->object_index;
	bool result = false;
	if (index != NONE)
	{
		// Retail reloads the object index for the virtual call.
		result = v32(*(long volatile *)&entity->object_index);
	}
	return result;
}

// @retail 0xa3990
void c_turret_entity_definition::v26(long index, long b, s_entity_state *state)
{
	s_object_view *object = OBJECT(index);
	memset(state, 0, sizeof(*state));
	s_object_view *current = OBJECT(index);
	state->field4 = current->definition_index;
	state->field0 = current->field1a;
	state->field8 = current->field_af;
	state->fieldc = current->field24;
	state->field10 = function_a5930(object->field14);
}

// @retail 0xa3a00
long c_object_type_definition::v27(long a, long b, long c, long d)
{
	return function_a5e70(a, b & 0x3ff, d, this);
}

// @retail 0xa09b0
bool c_object_type_definition::v28(long index)
{
	s_object_view *object = OBJECT(index);
	bool result = false;
	if (object->field_ab != 2 || !TEST_FIELD_BIT(object->flag2))
	{
		result = true;
	}
	return result;
}

// @retail 0xa3a20
long c_turret_entity_definition::v29(long a, s_entity_info *info, long *c, long d, long e)
{
	long result = NONE;
	long found = function_a58d0(info->identifier);
	if (found != NONE)
	{
		long child = OBJECT(found)->first_child;
		if (child != NONE)
		{
			long definition_index = info->definition_index;
			do
			{
				s_object_view *object = OBJECT(child);
				if (object->definition_index == definition_index && object->field_d4 == NONE && result == NONE)
				{
					result = child;
				}
				child = object->next_sibling;
			}
			while (child != NONE);
		}
	}
	return result;
}

// @retail 0xa3a90
bool c_turret_entity_definition::v30(long index)
{
	bool result = false;
	s_object_view *object = OBJECT(index);
	long field14 = object->field14;
	if (field14 != NONE)
	{
		object_dispatch_detach_simulation_entity(index);
		object->field_d4 = NONE;
		object->field_d8 = 0;
		result = true;
	}
	return result;
}

// @retail 0xa3ae0
void c_object_type_definition::v31(long a, long b, long c, long d)
{
	long index = b & 0x3ff;
	if (index)
	{
		function_a6430(this, index, a, d);
	}
}

// @retail 0x9bed0
bool c_object_type_definition::v33()
{
	return false;
}

// @retail 0xa0410
bool c_object_type_definition::v34(long a, s_entity_data *source, long *block)
{
	memcpy(block, source->block, sizeof(source->block));
	return true;
}

// @retail 0x9dcd0
void c_object_type_definition::v35(long a, s_entity_data *data, long *block)
{
	memcpy(data->block, block, sizeof(data->block));
}

#include "object_types_21_2.h"

class c_generic_type : public c_object_type_definition
{
public:
	virtual const char *v1();
	virtual void v10(s_creation_request *request, long parameter, long size, char *buffer);
	virtual bool v28(long index);
	virtual long v0() { return 11; }
	virtual void v36(long a, long b, long c, long d) {}
};
c_generic_type g_479810;

// @retail 0xa0690
const char *c_generic_type::v1()
{
	return "generic";
}

// @retail 0xa06b0
bool c_generic_type::v28(long index)
{
	s_object_view *object = OBJECT(index);
	bool result = false;
	if (object->field_ab != 2 || (((1 << object->type) & 2) && !TEST_FIELD_BIT(object->flag2)))
		result = true;
	return result;
}

// @retail 0xa0440
void c_item_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_4cef68[request->definition_index];
	if (!(entry->weight > g_45dbd8))
		relevance = function_aa4d0(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	function_11c9c0(buffer, size, "item creation: relevance=%5.3f", relevance);
}

// @retail 0xa0890
void c_generic_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_4cef68[request->definition_index];
	if (!(entry->weight > g_45dbd8))
		relevance = function_aa4d0(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	function_11c9c0(buffer, size, "generic creation: relevance=%5.3f", relevance);
}

// @retail 0xa0ee0
void c_projectile_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_4cef68[request->definition_index];
	if (!(entry->weight > g_45dbd8))
		relevance = function_aa4d0(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	function_11c9c0(buffer, size, "projectile creation: relevance=%5.3f", relevance);
}

// @retail 0xa2310
void c_weapon_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_4cef68[request->definition_index];
	if (!(entry->weight > g_45dbd8))
		relevance = function_aa4d0(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	function_11c9c0(buffer, size, "weapon creation: relevance=%5.3f", relevance);
}

// @retail 0xa40a0
void c_device_type::v10(s_creation_request *request, long parameter, long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_4cef68[request->definition_index];
	if (!(entry->weight > g_45dbd8))
		relevance = function_aa4d0(1, &request->entity_index, entry->maximum_distance, (s_relevance_observers const *)parameter, 0);
	function_11c9c0(buffer, size, "device creation: relevance=%5.3f", relevance);
}


// @retail 0xa02e0
long c_item_type::v27(long a, long b, long c, long d)
{
 byte *object = (byte *)OBJECT(a);
 long result = function_a5e70(a, b & 0x3ff, d, this);
 if (b & 0x400)
 {
  bool flag = (object[0xc1] & 1) != 0;
  if (flag != *(bool *)(d + 0x90))
  {
   *(bool *)(d + 0x90) = flag;
   result |= 0x400;
  }
 }
 return result;
}

// @retail 0xa0be0
long c_projectile_type::v27(long a, long b, long c, long d)
{
 long result = function_a5e70(a, b & 0x3ff, d, this);
 if (b & 0x400)
 {
  byte *object = (byte *)OBJECT(a);
  bool flag = (object[0xc1] & 1) != 0;
  if (flag != *(bool *)(d + 0x90))
  {
   *(bool *)(d + 0x90) = flag;
   result |= 0x400;
  }
 }
 return result;
}

class c_handle_table_450cd0;
__declspec(noinline) bool function_99640(c_handle_table_450cd0 *self, long handle);

// @retail 0xa0e50
bool c_projectile_type::v8(long a, long b)
{
 bool result = true;
 byte const *state = *(byte const **)(a + 0x14);
 if (*(long const *)(state + 0x14) != NONE)
 {
  byte *table = *(byte **)(*(long *)(*(long *)b + 4) + 8);
  if (!function_99640((c_handle_table_450cd0 *)(table + 0x30), *(long const *)(state + 0x14))) result = false;
 }
 return result;
}

/* the device type's part of an object update: the base update, then the power value (bit 10) and the
   value of the power group (bit 11). The base update takes the definition last and never reads it:
   retail stores `this` to a stack slot of its own ahead of each of its five calls */
// @retail 0xa3df0
long c_device_type::v27(long a, long b, long c, long d)
{
 byte *object = (byte *)OBJECT(a);
 long result = function_a5e70(a, b & 0x3ff, d, this);
 if ((b & 0x400) && *(real *)(d + 0x90) != *(real *)(object + 0x140))
 {
  *(real *)(d + 0x90) = *(real *)(object + 0x140);
  result |= 0x400;
 }
 if (b & 0x800)
 {
  long index = *(long const *)(object + 0x13c);
  if (index != NONE)
  {
   byte *entry = g_4e0328.groups->data + (index & 0xffff) * 12;
   if (*(real *)(d + 0x94) != *(real *)(entry + 4))
   {
    *(real *)(d + 0x94) = *(real *)(entry + 4);
    result |= 0x800;
   }
  }
 }
 return result;
}

#include "unknown_1946f0.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
void simulation_write_position(s_bitstream *stream, real const *position, long bits, bool keep_inside);
void simulation_read_position(s_bitstream *stream, real *position, long bits);
void scenario_object_name_encode(long object_name, s_bitstream *stream);

struct s_z_impact_payload
{
 long object_name;
 real scale_a;
 real scale_b;
 vector3f direction;
 vector3f position;
 vector3f normal;
 word field_30;
 byte unknown32[2];
 bool field_34;
 dword field_38;
};

PRIVATE inline void z_write_impact_scale(s_bitstream *stream, real value)
{
 function_195720(stream, real_to_long(value * 126.0f), 7);
}

PRIVATE inline real z_read_impact_scale(s_bitstream *stream)
{
 long value = function_1959c0(stream, 7);
 real result;
 if (value == 0) result = 0.0f;
 else if (value >= 126) result = 1.0f;
 else result = ((126 - value) * 0.0f + value * 1.0f) * (1.0f / 126.0f);
 return result;
}

struct s_z_impact_scenario
{
 byte unknown000[0x3d8];
 long count;
 long *names;
};

PRIVATE __forceinline long z_impact_read_name(s_bitstream *stream)
{
 long result = NONE;
 long index = function_1959c0(stream, 9) - 1;
 if (index != NONE)
 {
  s_z_impact_scenario *scenario = (s_z_impact_scenario *)g_4e0350;
  result = NONE;
  if (scenario && scenario->count > 0)
   if ((index < 0 ? 0 : (index > scenario->count - 1 ? scenario->count - 1 : index)) == index)
    result = scenario->names[index];
 }
 return result;
}

// @retail 0xa18c0
void c_projectile_impact_effect_event::v9(long a, void const *data, s_bitstream *stream)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 scenario_object_name_encode(event->object_name, stream);
 z_write_impact_scale(stream, event->scale_a);
 z_write_impact_scale(stream, event->scale_b);
 function_194bc0(stream, &event->direction);
 simulation_write_position(stream, (real const *)&event->position, 12, true);
 function_194bc0(stream, &event->normal);
 function_1955d0(stream, &event->field_30, 16);
}

// @retail 0xa1ba0
void c_projectile_object_impact_effect_event::v9(long a, void const *data, s_bitstream *stream)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 scenario_object_name_encode(event->object_name, stream);
 z_write_impact_scale(stream, event->scale_a);
 z_write_impact_scale(stream, event->scale_b);
 function_194bc0(stream, &event->direction);
 simulation_write_position(stream, (real const *)&event->position, 12, true);
 function_194bc0(stream, &event->normal);
 function_1955d0(stream, &event->field_30, 16);
 stream_write_checked(stream, event->field_38, 8);
 stream_write_bit(stream, event->field_34);
}

// @retail 0xa1960
bool c_projectile_impact_effect_event::v10(long a, void *data, s_bitstream *stream)
{
 s_z_impact_payload *event = (s_z_impact_payload *)data;
 event->object_name = z_impact_read_name(stream);
 event->scale_a = z_read_impact_scale(stream);
 event->scale_b = z_read_impact_scale(stream);
 long packed_direction_1 = function_1959c0(stream, 17);
 function_24f6b0(packed_direction_1, &event->direction);
 simulation_read_position(stream, (real *)&event->position, 12);
 long packed_direction_2 = function_1959c0(stream, 17);
 function_24f6b0(packed_direction_2, &event->normal);
 function_195820(stream, &event->field_30, 16);
 return true;
}

// @retail 0xa1cc0
bool c_projectile_object_impact_effect_event::v10(long a, void *data, s_bitstream *stream)
{
 s_z_impact_payload *event = (s_z_impact_payload *)data;
 event->object_name = z_impact_read_name(stream);
 event->scale_a = z_read_impact_scale(stream);
 event->scale_b = z_read_impact_scale(stream);
 long packed_direction_3 = function_1959c0(stream, 17);
 function_24f6b0(packed_direction_3, &event->direction);
 simulation_read_position(stream, (real *)&event->position, 12);
 long packed_direction_4 = function_1959c0(stream, 17);
 function_24f6b0(packed_direction_4, &event->normal);
 function_195820(stream, &event->field_30, 16);
 event->field_38 = function_1959c0(stream, 8);
 event->field_34 = function_1957d0(stream);
 return true;
}

void __stdcall function_107520(long object_index);
void function_107370(long device_index, real value);
bool __stdcall function_1071e0(long group_index, real value);

// @retail 0xa3fd0
void function_a3fd0(long index, bool immediate, bool set_position, real position, bool set_power, real power)
{
 byte *object = (byte *)OBJECT(index);
 if (set_position && !(position < 0.0f || position > 1.0f))
 {
  *(real *)(object + 0x140) = position;
  *(real *)(object + 0x144) = 0.0f;
  function_107520(index);
  long group = *(long *)(object + 0x13c);
  if (group != NONE)
   *(real *)(g_4e0328.groups->data + (group & 0xffff) * 12 + 4) = position;
 }
 if (set_power && !(power < 0.0f || power > 1.0f))
 {
  long group = *(long *)(object + 0x13c);
  if (group != NONE)
  {
   if (immediate)
    function_107370(index, power);
   else
    function_1071e0(group, power);
  }
 }
}

__declspec(noinline) void *function_122c10(long group_tag, long tag_index);
void function_fd0e0(long definition_index, real scale_a, real scale_b, vector3f const *direction,
 point3f const *point, vector3f const *normal, word index, bool attached, long object_index,
 long node_index, bool alternate);

// score 28 (was 28): the effect call's arguments are pushed in the other order
// and the field is loaded into the low half of a cleared register instead of
// being zero extended
// payload reference 28; const payload pointer 28; const data parameter 28;
// validation name snapshot 28; shared name snapshot 42; late name snapshot 28;
// explicit lookup null test 28; separate negated scale tests 28; paired tests 28.
// @retail 0xa1a80
bool c_projectile_impact_effect_event::v11(long a, long const *entities, long c, void const *data)
{
 s_z_impact_payload const *event = (s_z_impact_payload const *)data;
 if (event->object_name != NONE && function_122c10(0x70726f6a, event->object_name) &&
  !(event->scale_a < 0.0f || event->scale_a > 1.0f || event->scale_b < 0.0f || event->scale_b > 1.0f))
 {
  function_fd0e0(event->object_name, event->scale_a, event->scale_b, &event->direction,
   (point3f const *)&event->position, &event->normal, event->field_30, false, NONE, NONE, false);
 }
 return true;
}


bool function_100f00(long weapon_index);

/* Copies the weapon's flag bits, counters and timer into the update record
   for each requested field that changed, after the item fields. */
// @retail 0xa1f70
long c_weapon_type::v27(long a, long b, long c, long d)
{
 long object_offset = (a & 0xffff) * 12;
 byte *object = *(byte **)(object_offset + g_4e0300->data + 8);
 long result = ((c_item_type *)this)->c_item_type::v27(a, b & 0x7ff, 0x94, d);
 dword requested = b;
 s_object_view *updated_object = OBJECT(a);
 byte *definition = g_4e3b44[updated_object->definition_index & 0xffff].bytes;
 if (*(short *)(definition + 0x290))
 {
  if (requested & 0x800)
  {
   dword source_flags = *(word *)(object + 0x16c);
   byte flags = (byte)((source_flags >> 8) & 1);
   if (source_flags & 0x200) flags |= 2; else flags &= ~2;
   if (source_flags & 0x400) flags |= 4; else flags &= ~4;
   if (source_flags & 0x800) flags |= 8; else flags &= ~8;
   if (*(byte *)(d + 0x94) != flags)
   {
    *(byte *)(d + 0x94) = flags;
    result |= 0x800;
   }
  }
  if ((requested & 0x1000) && *(short *)(d + 0x96) != *(short *)(object + 0x17e))
  {
   *(short *)(d + 0x96) = *(short *)(object + 0x17e);
   result |= 0x1000;
  }
 }
 if (requested & 0x2000)
 {
  definition = g_4e3b44[*(long *)object & 0xffff].bytes;
  bool changed = false;
  bool force = !function_100f00(a);
  if (*(real *)(d + 0x9c) != *(real *)(object + 0x184) || force)
  {
   *(real *)(d + 0x9c) = *(real *)(object + 0x184);
   result |= 0x2000;
   changed = true;
  }
  if (*(long *)(definition + 0x2c0) > 0 &&
   (*(short *)(d + 0x98) != *(short *)(object + 0x22c) ||
    *(short *)(d + 0x9a) != *(short *)(object + 0x22a) || changed || force))
  {
   *(real *)(d + 0x9c) = *(real *)(object + 0x184);
   *(short *)(d + 0x98) = *(short *)(object + 0x22c);
   *(short *)(d + 0x9a) = *(short *)(object + 0x22a);
   result |= 0x2000;
  }
 }
 return result;
}


// Retail calls this decoder out of line and still passes its two unused inputs.
__declspec(noinline) bool function_a0640(c_object_type_definition *definition, long a, long *flags, long state, s_bitstream *stream);

// @retail 0xa0640
bool function_a0640(c_object_type_definition *definition, long a, long *flags, long state, s_bitstream *stream)
{
 // Keep the two unused parameters in their retail stack slots.
 c_object_type_definition *const *definition_reference = &definition;
 long const *a_reference = &a;
 (void)*definition_reference;
 (void)*a_reference;
 bool result = function_a6d50((long)flags, state, stream);
 if (function_1957d0(stream))
 {
  *(bool *)(state + 0x90) = function_1957d0(stream);
  *flags |= 0x400;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

// @retail 0xa0520
bool c_item_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 return function_a0640(this, a, (long *)b, d, stream);
}

// @retail 0xa1350
bool c_projectile_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 c_object_type_definition *volatile definition = this;
 bool result = function_a6d50(b, d, stream);
 if (function_1957d0(stream))
 {
  *(bool *)(d + 0x90) = function_1957d0(stream);
  *(long *)b |= 0x400;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

PRIVATE inline real z_read_object_fraction(s_bitstream *stream, long bits, long maximum)
{
 long value = function_1959c0(stream, bits);
 real result;
 if (!value) result = 0.0f;
 else if (value >= maximum) result = 1.0f;
 else result = ((maximum - value) * 0.0f + value * 1.0f) * (1.0f / maximum);
 return result;
}

// @retail 0xa4320
bool c_device_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 c_object_type_definition *volatile definition = this;
 bool result = function_a6d50(b, d, stream);
 if (function_1957d0(stream))
 {
  *(real *)(d + 0x90) = z_read_object_fraction(stream, 14, 16383);
  *(long *)b |= 0x400;
 }
 if (function_1957d0(stream))
 {
  *(real *)(d + 0x94) = z_read_object_fraction(stream, 14, 16383);
  *(long *)b |= 0x800;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}

// @retail 0xa26d0
bool c_weapon_type::v15(long a, long b, long c, long d, s_bitstream *stream)
{
 bool result = function_a0640(this, a, (long *)b, d, stream) != false;
 if (function_1957d0(stream))
 {
  *(byte *)(d + 0x94) = (byte)function_1959c0(stream, 4);
  *(long *)b |= 0x800;
 }
 if (function_1957d0(stream))
 {
  *(short *)(d + 0x96) = (short)(function_1959c0(stream, 5) - 1);
  *(long *)b |= 0x1000;
  if (*(short *)(d + 0x96) != NONE)
   result = result && *(short *)(d + 0x96) >= 0 && *(short *)(d + 0x96) < 9;
 }
 if (function_1957d0(stream))
 {
  *(word *)(d + 0x98) = (word)function_1959c0(stream, 8);
  *(word *)(d + 0x9a) = (word)function_1959c0(stream, 11);
  *(real *)(d + 0x9c) = z_read_object_fraction(stream, 7, 126);
  *(long *)b |= 0x2000;
 }
 if (result && stream->bit_position <= (stream->size_in_bytes << 3)) return true;
 return false;
}


#include "flags_writer.h"
void function_194830(s_bitstream *stream, bool value);

// @retail 0xa0540
bool function_a0540(c_object_type_definition *definition, long a, long requested, long *written, long state, s_bitstream *stream, long reserve)
{
 bool result = false;
 long const *reserve_reference = &reserve;
 long total_reserve = reserve + 1;
 if (function_a69a0(a, requested & 0x3ff, (long)written, state, (long)stream, definition->v33(), total_reserve))
 {
  s_flags_writer writer;
  flags_writer_initialize(&writer, stream, 10, 1, requested & 0x400, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "at-rest-exists"))
    function_194830(stream, *(bool const *)(state + 0x90));
   flags_writer_end(&writer);
   *written |= writer.written;
   result = true;
  }
 }
 return result;
}

// @retail 0xa1250
bool c_projectile_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 bool result = false;
 long const *reserve_reference = &a8;
 long reserve = a8 + 1;
 if (function_a69a0(a1, a2 & 0x3ff, a3, a5, a7, v33(), reserve))
 {
  s_flags_writer writer;
  s_bitstream *stream = (s_bitstream *)a7;
  flags_writer_initialize(&writer, stream, 10, 1, a2 & 0x400, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "at-rest-exists"))
    function_194830(stream, *(bool const *)(a5 + 0x90));
   flags_writer_end(&writer);
   *(long *)a3 |= writer.written;
   result = true;
  }
 }
 return result;
}

PRIVATE inline void z_write_device_fraction(s_bitstream *stream, real value)
{
 real scaled = value * 16383.0f;
 long quantized;
 __asm
 {
  fld scaled
  fistp quantized
 }
 function_195720(stream, quantized, 14);
}

// @retail 0xa41b0
bool c_device_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 bool result = false;
 long const *reserve_reference = &a8;
 long reserve = a8 + 2;
 if (function_a69a0(a1, a2 & 0x3ff, a3, a5, a7, v33(), reserve))
 {
  s_flags_writer writer;
  s_bitstream *stream = (s_bitstream *)a7;
  flags_writer_initialize(&writer, stream, 10, 2, a2 & 0xc00, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 10, "position-exists"))
    z_write_device_fraction(stream, *(real const *)(a5 + 0x90));
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 11, "position-group-position-exists"))
    z_write_device_fraction(stream, *(real const *)(a5 + 0x94));
   flags_writer_end(&writer);
   *(long *)a3 |= writer.written;
   result = true;
  }
 }
 return result;
}

/* by address this sits among the device type's functions (0xa40a0-0xa4410); retail's item, weapon,
   projectile and device tables all hold it, so it is the item type's and the other three inherit it */
// @retail 0xa4170
bool c_item_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
 c_object_type_definition const *volatile definition = this;
 bool valid = function_a6810(info, stream);
 if (stream->bit_position <= (stream->size_in_bytes << 3) && valid)
  return true;
 return false;
}

// @retail 0xa23a0
bool c_weapon_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
 c_object_type_definition const *volatile definition = this;
 bool valid = function_a6810(info, stream);
 valid = stream->bit_position <= (stream->size_in_bytes << 3) && valid;
 if (stream->bit_position <= (stream->size_in_bytes << 3) && valid)
  return true;
 return false;
}

// @retail 0xa04f0
bool c_item_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 return function_a0540(this, a1, a2, (long *)a3, a5, (s_bitstream *)a7, a8);
}

PRIVATE inline void z_write_weapon_fraction(s_bitstream *stream, real value)
{
 function_195720(stream, real_to_long(value * 126.0f), 7);
}

// @retail 0xa2470
bool c_weapon_type::v14(long a1, long a2, long a3, long a4, long a5, long a6, long a7, long a8)
{
 bool result = false;
 long const *reserve_reference = &a8;
 long reserve = a8 + 3;
 s_bitstream *stream = (s_bitstream *)a7;
 if (function_a0540(this, a1, a2 & 0x7ff, (long *)a3, a5, stream, reserve))
 {
  s_flags_writer writer;
  flags_writer_initialize(&writer, stream, 11, 3, a2 & 0x3800, *reserve_reference);
  if (writer.space)
  {
   if (flags_writer_begin(&writer, 11, "multiplayer-state-exists"))
    stream_write_checked(stream, *(byte const *)(a5 + 0x94), 4);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 12, "multiplayer-team-exists"))
    stream_write_checked(stream, *(short const *)(a5 + 0x96) + 1, 5);
   flags_writer_end(&writer);
   if (flags_writer_begin(&writer, 13, "weapon-ammo-exists"))
   {
    stream_write_checked(stream, *(short const *)(a5 + 0x98), 8);
    stream_write_checked(stream, *(short const *)(a5 + 0x9a), 11);
    z_write_weapon_fraction(stream, *(real const *)(a5 + 0x9c));
   }
   flags_writer_end(&writer);
   *(long *)a3 |= writer.written;
   result = true;
  }
 }
 return result;
}


// @retail 0xa03d0
void c_item_type::v31(long a, long b, long c, long d)
{
 if (b & 0x400)
  function_b9b90(a, *(bool const *)(d + 0x90));
 long mask = b & 0x3ff;
 if (mask)
  function_a6430(this, mask, a, d);
}

// @retail 0xa0e10
void c_projectile_type::v31(long a, long b, long c, long d)
{
 long mask = b & 0x3ff;
 if (mask)
  function_a6430(this, mask, a, d);
 if (b & 0x400)
  function_b9b90(a, *(bool const *)(d + 0x90));
}


// @retail 0xa27f0
bool c_weapon_type::v16(long a, long b, long c)
{
 c_object_type_definition *volatile definition = this;
 bool result = function_a7180(a, b) &&
  fabs(*(real const *)(b + 0x9c) - *(real const *)(a + 0x9c)) < 0.007936508394777775f;
 *(real *)(b + 0x9c) = 0.0f;
 *(real *)(a + 0x9c) = 0.0f;
 return result;
}

// @retail 0xa3f70
void c_device_type::v31(long a, long b, long c, long d)
{
 long mask = b & 0x3ff;
 if (mask)
  function_a6430(this, mask, a, d);
 if (b & 0xc00)
  function_a3fd0(a, false, (bool)(((dword)b >> 10) & 1), *(real const *)(d + 0x90),
   (bool)(((dword)b >> 11) & 1), *(real const *)(d + 0x94));
}

// @retail 0xa4410
bool c_device_type::v16(long a, long b, long c)
{
 c_object_type_definition *volatile definition = this;
 bool result = function_a7180(a, b) &&
  fabs(*(real const *)(b + 0x90) - *(real const *)(a + 0x90)) < 6.103888154029846e-05f;
 *(real *)(b + 0x90) = 0.0f;
 *(real *)(a + 0x90) = 0.0f;
 result = result &&
  fabs(*(real const *)(b + 0x94) - *(real const *)(a + 0x94)) < 6.103888154029846e-05f;
 *(real *)(b + 0x94) = 0.0f;
 *(real *)(a + 0x94) = 0.0f;
 return result;
}


void function_15e130(long object_index);
void function_15e050(long object_index, short value);

struct s_z_weapon_update_object
{
 long definition_index;
 byte unknown004[0x16c - 4];
 word flag0 : 1;
 word flag1 : 1;
 word flag2 : 1;
 word flag3 : 1;
 word flag4 : 1;
 word flag5 : 1;
 word flag6 : 1;
 word flag7 : 1;
 word flag8 : 1;
 word flag9 : 1;
 word flag10 : 1;
 word flag11 : 1;
 word flag12 : 1;
 word flag13 : 1;
 word flag14 : 1;
 word flag15 : 1;
 byte unknown16e[0x17e - 0x16e];
 short field17e;
 byte unknown180[4];
 long field184;
 byte unknown188[0x22a - 0x188];
 short field22a;
 short field22c;
};

// @retail 0xa2140
void c_weapon_type::v31(long a, long b, long c, long d)
{
 s_z_weapon_update_object *object = (s_z_weapon_update_object *)OBJECT(a);
 word mask = b & 0x7ff;
 if (mask)
 {
  if (mask & 0x400)
   function_b9b90(a, *(bool const *)(d + 0x90));
  long low_mask = mask & 0x3ff;
  if (low_mask)
   function_a6430(this, low_mask, a, d);
 }
 long state_mask = b & 0x800;
 if (state_mask || (b & 0x1000))
 {
  byte *tag = *(byte **)((byte *)g_4e3b44 + (OBJECT(a)->definition_index & 0xffff) * 16 + 8);
  if (*(short const *)(tag + 0x290))
  {
   if (state_mask)
   {
    if (*(byte const *)(d + 0x94) & 1) object->flag8 = true;
    else object->flag8 = false;
    if (*(byte const *)(d + 0x94) & 2) object->flag9 = true;
    else object->flag9 = false;
    if (*(byte const *)(d + 0x94) & 4) object->flag10 = true;
    else object->flag10 = false;
    if (*(byte const *)(d + 0x94) & 8) object->flag11 = true;
    else object->flag11 = false;
   }
   if ((b & 0x1000) && object->field17e != *(short const *)(d + 0x96))
   {
    if (TEST_FIELD_BIT(object->flag6))
     function_15e130(a);
    word value = *(word const *)(d + 0x96);
    if (value != 0xffff)
     function_15e050(a, value);
   }
  }
 }
 if (b & 0x2000)
 {
  byte *tag = *(byte **)((byte *)g_4e3b44 + (object->definition_index & 0xffff) * 16 + 8);
  object->field184 = *(long const *)(d + 0x9c);
  if (*(long const *)(tag + 0x2c0) > 0)
  {
   byte *entry = *(byte **)(tag + 0x2c4);
   short first = *(short const *)(d + 0x98);
   short second = *(short const *)(d + 0x9a);
   if (first <= *(short const *)(entry + 0xa) && second <= *(short const *)(entry + 0xc))
   {
    object->field22c = first;
    object->field22a = *(short const *)(d + 0x9a);
   }
  }
 }
}

// @retail 0xa1120
bool c_projectile_type::v13(long a, s_entity_info *info, s_bitstream *stream)
{
    c_object_type_definition const *volatile definition = this;
    bool valid = (unsigned char)function_a6810(info, stream) != 0;
    long *fields = (long *)info->vehicle_data;
    if (function_1957d0(stream))
    {
        fields[0] = function_1959c0(stream, 4);
        valid = valid && fields[0] >= 0 && fields[0] < 16;
    }
    else
        fields[0] = NONE;
    if (function_1957d0(stream))
    {
        long index = function_1959c0(stream, 10);
        byte salt = (byte)function_1959c0(stream, 4);
        fields[1] = index | ((dword)salt << 28);
        if (function_1957d0(stream))
            fields[2] = function_1959c0(stream, 5);
        else
            fields[2] = NONE;
    }
    else
    {
        fields[1] = NONE;
        fields[2] = NONE;
    }
    info->vehicle_data[12] = function_1957d0(stream);
    info->vehicle_data[13] = function_1957d0(stream);
    if (valid && stream->bit_position <= (stream->size_in_bytes << 3))
        return true;
    return false;
}


struct s_z_initial_state;
void __stdcall function_a6660(s_entity_info const *, s_bitstream *);
bool function_a5bd0(s_entity_info const *, s_z_initial_state *);

// @retail 0xa3db0
bool c_device_type::v19(long a, long info, long c, s_entity_data *data)
{
    c_device_type *volatile self = this;
    memset(data, 0, 0x98);
    bool result = false;
    if (function_a5bd0((s_entity_info *)info, (s_z_initial_state *)data)) result = true;
    return result;
}

// @retail 0xa02a0
bool c_item_type::v19(long a, long info, long c, s_entity_data *data)
{
    c_item_type *volatile self = this;
    memset(data, 0, 0x94);
    bool result = false;
    if (function_a5bd0((s_entity_info *)info, (s_z_initial_state *)data))
    {
        ((byte *)data)[0x90] = 0;
        result = true;
    }
    return result;
}

// @retail 0xa1f10
bool c_weapon_type::v19(long a, long info, long c, s_entity_data *data)
{
    c_weapon_type *volatile self = this;
    memset(data, 0, 0xa0);
    memset(data, 0, 0x94);
    bool result = false;
    if (function_a5bd0((s_entity_info *)info, (s_z_initial_state *)data))
    {
        ((byte *)data)[0x90] = 0;
        ((byte *)data)[0x94] = 0;
        *(short *)((byte *)data + 0x96) = NONE;
        result = true;
    }
    return result;
}

// @retail 0xa2380
void c_item_type::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
    c_item_type *volatile self = this;
    function_a6660(info, stream);
}



// @retail 0xa0f50
void c_projectile_type::v12(long a, s_entity_info *info, long c, s_bitstream *stream)
{
    c_projectile_type *volatile self = this;
    function_a6660(info, stream);
    byte const *data = (byte const *)info;
    stream_write_bit(stream, *(long const *)(data + 0x10) != NONE);
    long first = *(long const *)(data + 0x10);
    if (first != NONE) stream_write_checked(stream, first, 4);
    stream_write_bit(stream, *(long const *)(data + 0x14) != NONE);
    if (*(long const *)(data + 0x14) != NONE)
    {
        simulation_write_entity_identifier(*(long const *)(data + 0x14), stream);
        stream_write_bit(stream, *(long const *)(data + 0x18) != NONE);
        long third = *(long const *)(data + 0x18);
        if (third != NONE) stream_write_checked(stream, third, 5);
    }
    stream_write_bit(stream, data[0x1c] != 0);
    stream_write_bit(stream, data[0x1d] != 0);
}



// @retail 0xa0350
long c_item_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    c_item_type *volatile self = this;
    byte creation[0xc4];
    function_a5d90(creation, info, flags, state);
    long index;
    if (info->field0 != NONE) index = function_a73b0(info);
    else index = function_b7b40(creation);
    if (index != NONE) ((byte *)((s_object_header *)g_4e0300->data)[index & 0xffff].object)[0xaf] = info->byte8;
    return index;
}

// @retail 0xa3eb0
long c_device_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    c_device_type *volatile self = this;
    byte creation[0xc4];
    function_a5d90(creation, info, flags, state);
    long index;
    if (info->field0 != NONE) index = function_a73b0(info);
    else index = function_b7b40(creation);
    if (index != NONE)
    {
        ((byte *)((s_object_header *)g_4e0300->data)[index & 0xffff].object)[0xaf] = info->byte8;
        if (*flags & 0xc00)
        {
            function_a3fd0(index, true, (*flags & 0x400) != 0, *(real *)(state + 0x90),
                (*flags & 0x800) != 0, *(real *)(state + 0x94));
            *flags &= ~0xc00;
        }
    }
    return index;
}

struct s_projectile_target
{
    long object_index;
    short node_index;
    byte unknown06[2];
};
void projectile_set_target(long index, s_projectile_target const *target);

void function_0bfe20(dword *flags, long bit, bool value);

// @retail 0xa0c50
long c_projectile_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    c_projectile_type *volatile self = this;
    byte creation[0xc4];
    function_a5d90(creation, info, flags, state);
    byte *fields = (byte *)info;
    if (*(long *)(fields + 0x10) != NONE)
    {
        byte *record = datum_get_absolute_inlined(g_4e8c24, *(long *)(fields + 0x10));
        if (record)
        {
            long player_index = data_datum_index(g_4e8c24, *(long *)(fields + 0x10));
            *(long *)(creation + 0x60) = *(long *)(record + 0x2c);
            *(long *)(creation + 0x5c) = player_index;
            *(long *)(creation + 0x64) = (signed char)record[0xc0];
            *(long *)(creation + 0x6c) = *(long *)(record + 0x2c);
            *(long *)(creation + 0x68) = player_index;
            *(short *)(creation + 0x70) = (signed char)record[0xc0];
        }
    }
    long index;
    if (info->field0 != NONE) index = function_a73b0(info);
    else index = function_b7b40(creation);
    if (index != NONE)
    {
        long offset = (index & 0xffff) * 12;
        byte *object = *(byte **)(g_4e0300->data + offset + 8);
        object[0xaf] = info->byte8;
        if (fields[0x1d])
        {
            object = *(byte **)(g_4e0300->data + offset + 8);
            function_0bfe20((dword *)(object + 0x12c), 8, true);
        }
        long target = *(long *)(fields + 0x14);
        if (target != NONE)
        {
            s_simulation_world_view *world = (s_simulation_world_view *)g_4cf77c;
            s_simulation_entity *entity = simulation_entity_try_get(&world->database->table, target);
            if (entity && entity->object_index != NONE)
            {
                s_projectile_target request;
                request.object_index = entity->object_index;
                request.node_index = *(short *)(fields + 0x18);
                projectile_set_target(index, &request);
            }
        }
        if (!fields[0x1c])
        {
            object = *(byte **)(g_4e0300->data + offset + 8);
            function_0bfe20((dword *)(object + 0x12c), 1, false);
        }
    }
    return index;
}

// @retail 0xa2120
long c_weapon_type::v29(long a, s_entity_info *info, long *flags, long size, long state)
{
    return ((c_item_type *)this)->c_item_type::v29(0x10, info, flags, 0x94, state);
}
