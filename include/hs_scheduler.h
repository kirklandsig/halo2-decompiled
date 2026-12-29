/* Defines the records shared by the script scheduler and evaluator and declares the
   functions that start and stop the runtime, find threads and run them when due.
   Each thread keeps its stack and wake time so it can resume an unfinished expression
   on a later tick. */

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
	/* The thread occupies 0x418 bytes. The bottom frame ends where stack_bytes begins at offset 0x28. */
	k_hs_thread_stack_bytes = 0x418 - 0x28,
	k_maximum_hs_threads = 0x140,
	k_maximum_hs_expression_nodes = 0x9000,
	k_maximum_hs_globals = 0xc00,

	/* The scenario's globals follow the engine's reserved slots in g_hs_global_values. */
	k_hs_engine_global_count = 0x41d,

	/* The cast table has one row and one column for each value of e_hs_type. */
	k_hs_type_count = 0x3e,

	/* Index in g_hs_functions_table of the function that waits for a condition. hs_thread_wake cancels
	   such a wait by index alone. A call to scenario script 21 also matches. */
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

/* hs_thread_run_if_due reports whether the command script finishes, yields to the AI or sleeps.
   After a yield the AI can resume the thread immediately. A timed sleep must expire first. */
enum e_hs_command_result
{
	_hs_command_finished = 0,
	_hs_command_yielded = 1,
	_hs_command_sleeping = 2
};

enum
{
	/* hs_evaluate_random_sequence marks each used argument with one bit in 32-bit words. The shift turns
	   the argument's number into the index of its word. The mask gives the bit within that word. */
	k_hs_word_shift = 5,
	k_hs_word_bit_mask = 31
};

/* A positive sleep_until is an absolute game tick. Zero lets the thread run at once.
   The scheduler skips dormant threads until a wake or a timed delay changes their sleep state.
   The AI resumes command scripts through hs_thread_run_if_due. */
enum
{
	k_hs_run_immediately = 0,
	k_hs_thread_finished = NONE,
	k_hs_thread_sleep_dormant = -2,
	/* A command script handed control to the AI, for example after a move order. */
	k_hs_thread_sleep_command_script = -3
};

/* The thread type records what started it. When a map starts on a machine that runs scenario
   scripts, one thread evaluates the global initializers. Each scheduled script then gets its own thread. */
enum e_hs_thread_kind
{
	_hs_thread_kind_script = 0,
	_hs_thread_kind_global_initialize,
	_hs_thread_kind_runtime_evaluate,		/* Started by hs_start_expression_thread. The expression can sleep between ticks. */
	_hs_thread_kind_expression_evaluate,	/* Started by hs_evaluate_expression_immediately, which runs the expression at once
											   and releases the thread even if the expression sleeps. */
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

/* Each frame above the bottom one holds an unfinished call. Its next pointer links to the caller,
   whose result pointer tells the call where to store its value. The size field counts bytes in use
   starting at data. Each time the evaluator runs, size starts at zero but the previous values remain. */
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
	long source_offset; /* String binding uses this byte offset for every string-typed node. */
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

extern s_record_pool *g_hs_threads;
extern s_record_pool *g_hs_global_values;
extern s_record_pool *g_hs_expression_nodes;
extern bool g_hs_scheduler_active;	/* This flag enables the per-tick thread update. */

/* Runs an AI command thread if due and returns its status as an e_hs_command_result.
   The AI can immediately resume a thread in k_hs_thread_sleep_command_script. Timed sleeps still
   have to expire. */
short __fastcall hs_thread_run_if_due(long thread_index);

/* Runs the threads due on this tick if the scheduler is active. The scheduler checks every
   wake time against the same tick and skips command scripts, which the AI runs on demand.
   After the pass the scheduler frees object lists with a reference count of zero. */
void __fastcall hs_scheduler_update(void);

/* Return the first matching thread index, including sleeping and finished threads, or NONE if absent. */
long __fastcall hs_thread_for_script(short script_index);

/* Stop scheduling, invalidate threads and release scenario globals. Engine slots stay allocated across maps. */
void hs_scheduler_map_end(void);

/* Returns the first thread index for the named script, or NONE if no name matches.
   The search ignores case and skips threads without a script. */
long __stdcall hs_thread_for_script_name(char const *name);

/* Shuts down the script runtime for the current map. It clears temporary nodes before
   detaching the scenario's storage. It then stops the scheduler and invalidates both
   object list pools. */
void hs_map_end(void);

/* Attaches the loaded scenario's nodes, clears both object list pools and starts the scheduler.
   When string binding runs, it converts each string-typed node's source offset to a pointer
   into the scenario's string data. It stores the pointer in value, even for calls and global references. */
void hs_map_begin(void);

/* The script system creates its pools once and immediately sets up the current map. */
void hs_init(void);

#endif
