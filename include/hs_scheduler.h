/* The script scheduler and evaluator share these records. Each thread keeps its stack
   and wake time so it can resume an unfinished expression on a later tick. */

#ifndef HS_SCHEDULER_H
#define HS_SCHEDULER_H

#include "base_definitions.h"
#include "data_array.h"
#include "hs.h"
#include "layout_checks.h"

enum
{
	k_hs_name_capacity = 32,
	k_hs_frame_data_bytes = 2,
	k_hs_thread_stack_bytes = 0x418 - 0x28,
	k_maximum_hs_threads = 0x140,
	k_maximum_hs_expression_nodes = 0x9000,
	k_maximum_hs_globals = 0xc00,

	/* The scenario's globals follow the engine's reserved slots in g_hs_global_values. */
	k_hs_engine_global_count = 0x41d,

	/* The cast table has one row and one column for each value of e_hs_type. */
	k_hs_type_count = 0x3e,

	/* hs_thread_wake cancels a condition wait by index alone. A call to scenario script 21 also matches. */
	k_hs_function_sleep_until_condition = 21
};

CHECK_LAYOUT(k_hs_type_count == _hs_type_scenery_name + 1);

/* A scenario script's type determines when to start it and whether to run it again. */
enum e_level_script_kind
{
	_hs_script_startup = 0,
	_hs_script_dormant = 1,
	_hs_script_continuous = 2,
	_hs_script_command = 5
};

/* The AI checks whether to finish the command script, resume it or wait for its wake tick. */
enum e_hs_command_result
{
	_hs_command_finished = 0,
	_hs_command_yielded = 1,
	_hs_command_sleeping = 2
};

enum
{
	k_hs_word_shift = 5,
	k_hs_word_bit_mask = 31
};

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
	_hs_thread_kind_command_script			/* The AI runs command scripts on demand. */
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
   expression where to store its value. The size field counts bytes in use starting at data.
   Each visit resets size to zero but leaves the previous values in place. */
struct s_hs_frame
{
	s_hs_frame *next;
	long expression_node_index; /* NONE in the bottom frame. */
	long *result;
	short size;
	byte data[k_hs_frame_data_bytes]; /* Local values continue into the thread stack. */
};
CHECK_SIZE(s_hs_frame, 0x10);
CHECK_OFFSET(s_hs_frame, data, 0xe);

/* Each thread in g_hs_threads holds its own stack. New frames grow from stack into stack_bytes.
   The type and flags fields use e_hs_thread_kind and e_hs_thread_flags. */
struct s_hs_thread
{
	short salt;
	byte type;
	byte flags;
	long script_index;			/* NONE for global initialization and standalone expressions. */
	long sleep_until; /* Absolute game tick or a negative sleep state. */
	long saved_sleep_until; /* Restored when another script wakes an overridden sleep. */
	s_hs_frame *frame;			/* This points to the top of the stack. */
	long result; /* Destination for an expression evaluated on its own. */
	s_hs_frame stack;
	byte stack_bytes[k_hs_thread_stack_bytes];
};
CHECK_SIZE(s_hs_thread, 0x418);
CHECK_OFFSET(s_hs_thread, frame, 0x10);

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
	long source_offset; /* String literals use a byte offset into scenario string data. */
	long value; /* Literal, global index or the node naming the function in a call. */
};
CHECK_SIZE(s_hs_expression_node, 0x14);
CHECK_OFFSET(s_hs_expression_node, next_node_index, 8);
CHECK_OFFSET(s_hs_expression_node, value, 0x10);

/* A scenario script starts at its root node. Its kind determines how the scheduler runs it. */
struct s_hs_script
{
	char name[k_hs_name_capacity];
	short type; /* e_level_script_kind */
	short return_type; /* e_hs_type */
	long root_node_index;
};
CHECK_SIZE(s_hs_script, 0x28);
CHECK_OFFSET(s_hs_script, root_node_index, 0x24);

/* Each scenario global names the expression that supplies its initial value at map start. */
struct s_hs_global
{
	char name[k_hs_name_capacity];
	short type; /* e_hs_type */
	byte unknown22[2];
	long initial_value_node_index;
};
CHECK_SIZE(s_hs_global, 0x28);
CHECK_OFFSET(s_hs_global, type, 0x20);
CHECK_OFFSET(s_hs_global, initial_value_node_index, 0x24);

/* The scheduler reads these blocks from g_scenario and uses its expression nodes in place. */
struct s_hs_scenario
{
	byte unknown000[0x1b8];
	long script_count;
	s_hs_script *scripts;
	long global_count;
	s_hs_global *globals;
	byte unknown1c8[8];
	long block_1d0_count;		/* A positive count skips string binding only when there are no scripts. */
	byte unknown1d4[0x238 - 0x1d4];
	long expression_node_count;
	s_hs_expression_node *expression_nodes;
};
CHECK_OFFSET(s_hs_scenario, scripts, 0x1bc);
CHECK_OFFSET(s_hs_scenario, block_1d0_count, 0x1d0);
CHECK_OFFSET(s_hs_scenario, expression_nodes, 0x23c);

extern s_record_pool *g_hs_threads;
extern s_record_pool *g_hs_global_values;
extern s_record_pool *g_hs_expression_nodes;
extern bool g_hs_scheduler_active;	/* This flag enables the per-tick thread update. */

/* The AI can resume a command wait immediately. Timed sleeps still have to expire.
   The return value is an e_hs_command_result. */
short __fastcall hs_thread_run_if_due(long thread_index);

/* While active, the scheduler checks each wake time against the same game tick and skips command scripts.
   The AI runs those on demand. After the pass it frees object lists with a reference count of zero. */
void __fastcall hs_scheduler_update(void);

/* Return the first matching thread index, including sleeping and finished threads, or NONE if absent. */
long __fastcall hs_thread_for_script(short script_index);

/* Stop scheduling, invalidate threads and release scenario globals. Engine slots stay allocated across maps. */
void hs_scheduler_map_end(void);

/* The search ignores case and skips threads without a script. It returns NONE if no name matches. */
long __stdcall hs_thread_for_script_name(char const *name);

/* At map end the runtime clears temporary nodes before detaching the scenario's storage. It then stops the
   scheduler and invalidates both object list pools. */
void hs_map_end(void);

/* Attach the loaded scenario's nodes, bind string literals when needed, clear both object list
   pools and start the scheduler. */
void hs_map_begin(void);

/* The script system creates its pools once and immediately sets up the current map. */
void hs_init(void);

#endif
