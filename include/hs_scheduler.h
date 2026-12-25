/* The script scheduler and evaluator share these records. Each thread keeps its stack
   and wake time so it can resume an unfinished expression on a later tick.
   The interpreter in hs_script_execution.cpp uses its own views of the same records. */

#ifndef HS_SCHEDULER_H
#define HS_SCHEDULER_H

#include "base_definitions.h"
#include "data_array.h"
#include "hs.h"
#include <stddef.h>

enum
{
	k_maximum_hs_threads = 0x140,
	k_maximum_hs_expression_nodes = 0x9000,
	k_maximum_hs_globals = 0xc00,

	/* The scenario's globals follow the engine's reserved slots in g_hs_global_values. */
	k_hs_engine_global_count = 0x41d,

	/* The cast table has one row and one column for each value of e_hs_type. */
	k_hs_type_count = 0x3e,

	/* hs_thread_wake uses this function index to cancel a wait in hs_evaluate_wait_for_condition. */
	k_hs_function_sleep_until_condition = 21
};

typedef char assert_hs_type_count[(k_hs_type_count == _hs_type_scenery_name + 1) ? 1 : -1];

/* A positive sleep_until is an absolute game tick. Zero lets the thread run at once.
   The scheduler skips dormant threads until a wake or a timed delay changes their sleep state.
   The AI resumes command scripts through hs_thread_run_if_due. */
enum
{
	k_hs_thread_finished = NONE,
	k_hs_thread_sleep_dormant = -2,
	k_hs_thread_sleep_command_script = -3
};

/* The thread type records what started it. When a map starts on a machine that runs scenario
   scripts, one thread evaluates the global initializers. Each scheduled script then gets its own thread. */
enum e_hs_thread_kind
{
	_hs_thread_kind_script = 0,
	_hs_thread_kind_global_initialize,
	_hs_thread_kind_runtime_evaluate,		/* An external expression can sleep between ticks. */
	_hs_thread_kind_expression_evaluate,	/* The caller runs the expression immediately. */
	_hs_thread_kind_static_script			/* The AI runs command scripts on demand. */
};

/* A new frame needs initialization on its first evaluation. If another script overrides a
   thread's sleep, hs_thread_wake restores the original wait from saved_sleep_until. */
enum e_hs_thread_flags
{
	_hs_thread_flag_initialize = 1,
	_hs_thread_flag_sleep_overridden = 2,
	_hs_thread_flag_verbose = 4			/* Verbose expressions format values as text. */
};

/* A primitive supplies a constant or a global value directly. Other nodes call a built-in
   function or a scenario script. Permanent nodes survive hs_temporary_data_release. */
enum e_hs_expression_node_flags
{
	_hs_expression_node_flag_primitive = 1,
	_hs_expression_node_flag_script_call = 2,
	_hs_expression_node_flag_global_reference = 4,
	_hs_expression_node_flag_permanent = 8
};

/* A frame links to its caller through next. The caller's result pointer tells the returning
   expression where to store its value. The size field counts bytes in use starting at data. */
struct s_hs_frame
{
	s_hs_frame *next;
	long expression_node_index;
	long *result;
	short size;
	byte data[2];
};
typedef char assert_hs_frame_size[(sizeof(s_hs_frame) == 0x10) ? 1 : -1];

/* Each thread in g_hs_threads holds its own stack. New frames grow from stack into stack_bytes.
   The type and flags fields use e_hs_thread_kind and e_hs_thread_flags. */
struct s_hs_thread
{
	short salt;
	byte type;
	byte flags;
	long script_index;			/* Expression threads use NONE. */
	long sleep_until;
	long saved_sleep_until;
	s_hs_frame *frame;			/* This points to the top of the stack. */
	long result;
	s_hs_frame stack;
	byte stack_bytes[0x418 - 0x28];
};
typedef char assert_hs_thread_size[(sizeof(s_hs_thread) == 0x418) ? 1 : -1];
typedef char assert_hs_thread_frame[(offsetof(s_hs_thread, frame) == 0x10) ? 1 : -1];

/* The flags in e_hs_expression_node_flags determine whether the union identifies a function
   in g_hs_functions_table, a scenario script or a constant's original type. The type field
   specifies the result the parent expects. */
struct s_hs_expression_node
{
	short salt;
	union
	{
		short function_index;
		short script_index;
		short constant_type;
	};
	short type;
	byte flags;
	byte unknown07;
	long next_node_index;		/* Arguments form a chain ending in NONE. */
	long source_offset;
	long value;
};
typedef char assert_hs_expression_node_size[(sizeof(s_hs_expression_node) == 0x14) ? 1 : -1];

/* Scenario scripts and globals each name a root node to evaluate, either as a script body
   or as the initial value of a global. */
struct s_hs_script
{
	char name[32];
	short type;
	short return_type;
	long root_node_index;
};
typedef char assert_hs_script_size[(sizeof(s_hs_script) == 0x28) ? 1 : -1];

struct s_hs_global
{
	char name[32];
	short type;
	byte unknown22[2];
	long initial_value_node_index;
};
typedef char assert_hs_global_size[(sizeof(s_hs_global) == 0x28) ? 1 : -1];

/* The scheduler reads these blocks from g_scenario and uses its expression nodes in place. */
struct s_hs_scenario
{
	byte unknown000[0x1b8];
	long script_count;
	s_hs_script *scripts;
	long global_count;
	s_hs_global *globals;
	byte unknown1c8[8];
	long block_1d0_count;		/* String binding tests whether this block is empty. */
	byte unknown1d4[0x238 - 0x1d4];
	long expression_node_count;
	s_hs_expression_node *expression_nodes;
};
typedef char assert_hs_scenario_scripts[(offsetof(s_hs_scenario, scripts) == 0x1bc) ? 1 : -1];
typedef char assert_hs_scenario_block_1d0[(offsetof(s_hs_scenario, block_1d0_count) == 0x1d0) ? 1 : -1];
typedef char assert_hs_scenario_expression_nodes[(offsetof(s_hs_scenario, expression_nodes) == 0x23c) ? 1 : -1];

extern s_record_pool *g_hs_threads;
extern s_record_pool *g_hs_global_values;
extern s_record_pool *g_hs_expression_nodes;
extern bool g_hs_scheduler_active;	/* This flag enables the per-tick thread update. */

/* A call from the AI resumes a thread waiting on a command, but respects a timed sleep. The result is 0 if
   the script finishes, 1 if it yields to the AI again, or 2 if the thread is not due or goes to sleep. */
short __fastcall hs_thread_run_if_due(long thread_index);

/* The scheduler checks each wake time against the same game tick and skips command scripts, which the AI
   runs on demand. After the pass it frees object lists with a reference count of zero. */
void __fastcall hs_scheduler_update(void);

/* The search ignores case and skips threads without a script. It returns NONE if no name matches. */
long __stdcall hs_thread_for_script_name(char const *name);

/* At map end the runtime clears temporary nodes before detaching the scenario's storage. It then stops the
   scheduler and invalidates both object list pools. */
void hs_map_end(void);

/* At map start the node pool uses the scenario's own records. */
void hs_map_begin(void);

/* The script system creates its pools once and immediately sets up the current map. */
void hs_init(void);

#endif
