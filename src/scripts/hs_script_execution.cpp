// @flags /O2 /arch:SSE /Gr
/* The script interpreter runs scenario scripts and individual expressions. Start at hs_thread_run, its loop.
   A thread is one running script or expression. It keeps each unfinished call as a frame on its own stack,
   so it can sleep and resume on a later tick.
   An evaluator carries out one built-in function, usually over several visits. It asks for an
   argument with hs_thread_evaluate_expression and returns. The loop visits it again once the argument has its
   value. On its last visit it passes the result to the caller with hs_thread_return_value.
   The tables at the top list the 1,053 engine globals that scripts know by number. The 49 with an address
   stand for the variable there. The others have only a type and read as that type's default value.
   The evaluators start at hs_evaluate_wake_named_script. Between and after them stand the functions that start
   threads: for a map, for an AI command script and for a single expression. hs_on_object_deleted clears deleted
   objects from the script globals. The signatures at the end are mostly those of functions that do nothing. */

#include "game_loop.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "slot_handler.h"
#include "data_array.h"
#include "hs.h"
#include <stddef.h>
#include <string.h>
#include "layout_checks.h"

#include "hs_script_execution.h"
#include "render_device.h"
#include "object_render_cache.h"
#include "object_surface_lighting.h"
#include "sound_driver_channels.h"
#include "record_pool.h"
#include "decal_placement.h"
#include "breakable_surface_effects.h"
#include "unit_cameras.h"
#include "command_scripts.h"
#include "effect_instances.h"
#include "radar_blips.h"
#include "object_base_type.h"
#include "hs_global_values.h"
#include "hs_evaluation.h"
#include "hs_game_evaluators.h"
#include "script_object_list.h"
#include "object_list_storage.h"
#include "reference_lists.h"
#include "port_differences.h"

// Indices into g_hs_functions_table.
enum
{
	_hs_function_and = 5,
	_hs_function_add = 7,
	_hs_function_subtract = 8,
	_hs_function_multiply = 9,
	_hs_function_divide = 10,
	_hs_function_minimum = 11,
	_hs_function_maximum = 12,
	_hs_function_not_equal = 14,
	_hs_function_greater = 15,
	_hs_function_less = 16,
	_hs_function_greater_or_equal = 17,
	_hs_function_less_or_equal = 18,
	_hs_function_unit_filter = 24
};

// The steps of hs_evaluate_delay_script_thread and hs_evaluate_wait_for_condition, kept in their call frames.
// Either call can suspend between its steps while an optional argument is evaluated.
enum
{
	_hs_delay_read_script = 0,
	_hs_delay_apply = 1,
	_hs_wait_read_timeout = 0,
	_hs_wait_test_condition = 1
};

enum
{
	k_hs_comparison_operands = 2,
	k_hs_filter_all_objects = -1,
	k_hs_filter_count = _hs_type_scenery - _hs_type_object + 1,
	// The unit filter uses table entry 1. Entry 0 has no filter function of its own. Function 23 is the verbose evaluator.
	k_hs_filter_function_base = _hs_function_unit_filter - 1,
	k_hs_verbose_buffer_size = 1024,
	k_hs_default_poll_interval_in_thirtieths = 30 /* One second. */
};

// Scripts give delays, poll intervals and timeouts in thirtieths of a second, whatever the tick rate.
#define k_hs_seconds_per_delay_unit 0.033333335f

typedef long (__stdcall *t_hs_cast_proc)(long value);

// The conversion functions, by the wanted type and then by the type of the value.
// hs_evaluation.cpp defines the table. hs_cast_table_initialize fills it.
extern t_hs_cast_proc g_hs_type_cast_table[k_hs_type_count * k_hs_type_count];

// Values of engine globals that only scripts read and write. The number in a name is the entry in the table below.
// The sequence holds entries 805 through 821.
extern bool g_hs_external_boolean_351 = true;
extern bool g_hs_external_boolean_1047 = true;
extern real g_hs_external_real_343 = 0.03f;
extern real g_hs_external_real_344 = 0.8f;
extern real g_hs_external_real_345 = 2.0f;
extern real g_hs_external_real_346 = 0.5f;
extern real g_hs_external_real_348 = 0.05f;
extern real g_hs_external_real_349 = 0.95f;
extern real g_hs_external_real_350 = 0.5f;
extern real g_hs_external_real_352 = 0.4f;
extern real g_hs_external_real_353 = 0.8f;
extern real g_hs_external_real_354 = 0.8f;
extern real g_hs_external_real_356 = 30.0f;
extern real g_hs_external_real_357 = 15.0f;
extern real g_hs_external_real_358 = 80.0f;
extern short g_hs_integer_sequence_storage[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1, 2, 3, 4, 5, 6 };
bool g_hs_external_boolean_333;
bool g_hs_external_boolean_13;
bool g_hs_external_boolean_992;
bool g_hs_external_boolean_340;
bool g_hs_external_boolean_1019;

// The type and address of each engine global, by its number in compiled scripts. A null address gives the
// type's default value. The interpreter reaches the entries through g_hs_builtin_global_lookup_table.
extern s_hs_external_global g_hs_external_global_definitions_table[k_hs_engine_global_count] =
{
	/*    0 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    1 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    2 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    3 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    4 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    5 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    6 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    7 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    8 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*    9 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   10 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   11 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   12 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   13 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_13 },
	/*   14 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   15 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   16 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   17 */ { _hs_type_real,           { 0, 0 }, &g_camera_first_person_fov_scale },
	/*   18 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   19 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   20 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   21 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   22 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   23 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   24 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   25 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   26 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   27 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   28 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   29 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*   30 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   31 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   32 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   33 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   34 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   35 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   36 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   37 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   38 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   39 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   40 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   41 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   42 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   43 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   44 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   45 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   46 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   47 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   48 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   49 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   50 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   51 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   52 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   53 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   54 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   55 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   56 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   57 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*   58 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   59 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   60 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   61 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   62 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   63 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   64 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   65 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   66 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   67 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   68 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   69 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   70 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   71 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   72 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   73 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   74 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   75 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   76 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   77 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   78 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   79 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   80 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   81 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   82 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   83 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   84 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   85 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*   86 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   87 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   88 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   89 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   90 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*   91 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   92 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   93 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   94 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   95 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   96 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   97 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*   98 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*   99 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  100 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  101 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  102 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  103 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  104 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  105 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  106 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  107 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  108 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  109 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  110 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  111 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  112 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  113 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  114 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  115 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  116 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  117 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  118 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  119 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  120 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  121 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  122 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  123 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  124 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  125 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  126 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  127 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  128 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  129 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  130 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  131 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  132 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  133 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  134 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  135 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  136 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  137 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  138 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  139 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  140 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  141 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  142 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  143 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  144 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  145 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  146 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  147 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  148 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  149 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  150 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  151 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  152 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  153 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  154 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  155 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  156 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  157 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  158 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  159 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  160 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  161 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  162 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  163 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  164 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  165 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  166 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  167 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  168 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  169 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  170 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  171 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  172 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  173 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  174 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  175 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  176 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  177 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  178 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  179 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  180 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  181 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  182 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  183 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  184 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  185 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  186 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  187 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  188 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  189 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  190 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  191 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  192 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  193 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  194 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  195 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  196 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  197 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  198 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  199 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  200 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  201 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  202 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  203 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  204 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  205 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  206 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  207 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  208 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  209 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  210 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  211 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  212 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  213 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  214 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  215 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  216 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  217 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  218 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  219 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  220 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  221 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  222 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  223 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  224 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  225 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  226 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  227 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  228 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  229 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  230 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  231 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  232 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  233 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  234 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  235 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  236 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  237 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  238 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  239 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  240 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  241 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  242 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  243 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  244 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  245 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  246 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  247 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  248 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  249 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  250 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  251 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  252 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  253 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  254 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  255 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  256 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  257 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  258 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  259 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  260 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  261 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  262 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  263 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  264 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  265 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  266 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  267 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  268 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  269 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  270 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  271 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  272 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  273 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  274 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  275 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  276 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  277 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  278 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  279 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  280 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  281 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  282 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  283 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  284 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  285 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  286 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  287 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  288 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  289 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  290 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  291 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  292 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  293 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  294 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  295 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  296 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  297 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  298 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  299 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  300 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  301 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  302 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  303 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  304 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  305 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  306 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  307 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  308 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  309 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  310 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  311 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  312 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  313 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  314 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  315 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  316 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  317 */ { _hs_type_boolean,        { 0, 0 }, &g_effect_dead_biped_parts_enabled },
	/*  318 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  319 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  320 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  321 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  322 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  323 */ { _hs_type_real,           { 0, 0 }, &g_sound_driver_reverb_gain },
	/*  324 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  325 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  326 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  327 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  328 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  329 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  330 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  331 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  332 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  333 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_333 },
	/*  334 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  335 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  336 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  337 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  338 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  339 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  340 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_340 },
	/*  341 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  342 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  343 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_343 },
	/*  344 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_344 },
	/*  345 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_345 },
	/*  346 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_346 },
	/*  347 */ { _hs_type_boolean,        { 0, 0 }, &g_object_lighting_blend_enabled },
	/*  348 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_348 },
	/*  349 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_349 },
	/*  350 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_350 },
	/*  351 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_351 },
	/*  352 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_352 },
	/*  353 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_353 },
	/*  354 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_354 },
	/*  355 */ { _hs_type_real,           { 0, 0 }, &g_object_lighting_steepness_limit },
	/*  356 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_356 },
	/*  357 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_357 },
	/*  358 */ { _hs_type_real,           { 0, 0 }, &g_hs_external_real_358 },
	/*  359 */ { _hs_type_real,           { 0, 0 }, &g_object_lighting_fill_turn_degrees },
	/*  360 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  361 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  362 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  363 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  364 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  365 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  366 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  367 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  368 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  369 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  370 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  371 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  372 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  373 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  374 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  375 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  376 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  377 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  378 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  379 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  380 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  381 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  382 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  383 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  384 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  385 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  386 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  387 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  388 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  389 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  390 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  391 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  392 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  393 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  394 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  395 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  396 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  397 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  398 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  399 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  400 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  401 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  402 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  403 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  404 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  405 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  406 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  407 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  408 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  409 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  410 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  411 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  412 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  413 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  414 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  415 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  416 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  417 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  418 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  419 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  420 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  421 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  422 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  423 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  424 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  425 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  426 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  427 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  428 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  429 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  430 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  431 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  432 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  433 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  434 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  435 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  436 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  437 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  438 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  439 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  440 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  441 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  442 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  443 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  444 */ { _hs_type_real,           { 0, 0 }, &g_render_viewport_scale },
	/*  445 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  446 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  447 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  448 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  449 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  450 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  451 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  452 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  453 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  454 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  455 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  456 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  457 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  458 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  459 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  460 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  461 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  462 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  463 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  464 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  465 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  466 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  467 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  468 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  469 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  470 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  471 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  472 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  473 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  474 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  475 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  476 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  477 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  478 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  479 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  480 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  481 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  482 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  483 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  484 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  485 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  486 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  487 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  488 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  489 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  490 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  491 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  492 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  493 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  494 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  495 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  496 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  497 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  498 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  499 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  500 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  501 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  502 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  503 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  504 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  505 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  506 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  507 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  508 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  509 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  510 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  511 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  512 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  513 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  514 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  515 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  516 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  517 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  518 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  519 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  520 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  521 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  522 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  523 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  524 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  525 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  526 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  527 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  528 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  529 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  530 */ { _hs_type_object,         { 0, 0 }, 0 },
	/*  531 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  532 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  533 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  534 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  535 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  536 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  537 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  538 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  539 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  540 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  541 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  542 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  543 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  544 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  545 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  546 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  547 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  548 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  549 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  550 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  551 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  552 */ { _hs_type_boolean,        { 0, 0 }, &g_motion_sensor_shows_all_objects },
	/*  553 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  554 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  555 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  556 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  557 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  558 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  559 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  560 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  561 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  562 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  563 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  564 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  565 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  566 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  567 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  568 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  569 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  570 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  571 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  572 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  573 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  574 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  575 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  576 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  577 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  578 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  579 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  580 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  581 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  582 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  583 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  584 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  585 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  586 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  587 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  588 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  589 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  590 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  591 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  592 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  593 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  594 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  595 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  596 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  597 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  598 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  599 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  600 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  601 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  602 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  603 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  604 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  605 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  606 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  607 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  608 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  609 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  610 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  611 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  612 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  613 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  614 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  615 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  616 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  617 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  618 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  619 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  620 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  621 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  622 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  623 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  624 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  625 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  626 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  627 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  628 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  629 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  630 */ { _hs_type_boolean,        { 0, 0 }, &g_breakable_surface_effects_enabled },
	/*  631 */ { _hs_type_boolean,        { 0, 0 }, &g_decal_placement_enabled },
	/*  632 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  633 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  634 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  635 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  636 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  637 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  638 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  639 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  640 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  641 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  642 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  643 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  644 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  645 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  646 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  647 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  648 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  649 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  650 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  651 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  652 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  653 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  654 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  655 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  656 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  657 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  658 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  659 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  660 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  661 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  662 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  663 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  664 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  665 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  666 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  667 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  668 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  669 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  670 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  671 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  672 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  673 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  674 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  675 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  676 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  677 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  678 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  679 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  680 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  681 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  682 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  683 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  684 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  685 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  686 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  687 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  688 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  689 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  690 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  691 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  692 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  693 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  694 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  695 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  696 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  697 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  698 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  699 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  700 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  701 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  702 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  703 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  704 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  705 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  706 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  707 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  708 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  709 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  710 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  711 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  712 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  713 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  714 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  715 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  716 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  717 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  718 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  719 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  720 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  721 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  722 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  723 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  724 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  725 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  726 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  727 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  728 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  729 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  730 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  731 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  732 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  733 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  734 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  735 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  736 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  737 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  738 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  739 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  740 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  741 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  742 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  743 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  744 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  745 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  746 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  747 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  748 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  749 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  750 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  751 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  752 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  753 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  754 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  755 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  756 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  757 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  758 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  759 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  760 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  761 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  762 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  763 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  764 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  765 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  766 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  767 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  768 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  769 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  770 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  771 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  772 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  773 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  774 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  775 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  776 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  777 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  778 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  779 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  780 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  781 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  782 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  783 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  784 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  785 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  786 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  787 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  788 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  789 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  790 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  791 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  792 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  793 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  794 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  795 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  796 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  797 */ { _hs_type_ai,             { 0, 0 }, &g_ai_script_context_squad },
	/*  798 */ { _hs_type_ai,             { 0, 0 }, &g_ai_script_context_actor },
	/*  799 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  800 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  801 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  802 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  803 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  804 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  805 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[0] },
	/*  806 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[1] },
	/*  807 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[2] },
	/*  808 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[3] },
	/*  809 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[4] },
	/*  810 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[5] },
	/*  811 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[6] },
	/*  812 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[7] },
	/*  813 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[8] },
	/*  814 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[9] },
	/*  815 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[10] },
	/*  816 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[11] },
	/*  817 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[12] },
	/*  818 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[13] },
	/*  819 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[14] },
	/*  820 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[15] },
	/*  821 */ { _hs_type_short_integer,  { 0, 0 }, &g_hs_integer_sequence_storage[16] },
	/*  822 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  823 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  824 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  825 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  826 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  827 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  828 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  829 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  830 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  831 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  832 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  833 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  834 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  835 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  836 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  837 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  838 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  839 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  840 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  841 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  842 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  843 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  844 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  845 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  846 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  847 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  848 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  849 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  850 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  851 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  852 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  853 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  854 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  855 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  856 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  857 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  858 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  859 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  860 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  861 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  862 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  863 */ { _hs_type_real,           { 0, 0 }, 0 },
	/*  864 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  865 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  866 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  867 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  868 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  869 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  870 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  871 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  872 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  873 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  874 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  875 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  876 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  877 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  878 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  879 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  880 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  881 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  882 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  883 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  884 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  885 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  886 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  887 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  888 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  889 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  890 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  891 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  892 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  893 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  894 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  895 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  896 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  897 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  898 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  899 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  900 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  901 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  902 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  903 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  904 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  905 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  906 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  907 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  908 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  909 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  910 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  911 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  912 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  913 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  914 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  915 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  916 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  917 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  918 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  919 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  920 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  921 */ { _hs_type_network_event,  { 0, 0 }, 0 },
	/*  922 */ { _hs_type_network_event,  { 0, 0 }, 0 },
	/*  923 */ { _hs_type_network_event,  { 0, 0 }, 0 },
	/*  924 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  925 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  926 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  927 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  928 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  929 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  930 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  931 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  932 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  933 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  934 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  935 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  936 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  937 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  938 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  939 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  940 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  941 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  942 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  943 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  944 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  945 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  946 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  947 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  948 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  949 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  950 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  951 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  952 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  953 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  954 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  955 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  956 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  957 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  958 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  959 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  960 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  961 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  962 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  963 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  964 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  965 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  966 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  967 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  968 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  969 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  970 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  971 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  972 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  973 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  974 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  975 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  976 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  977 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  978 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  979 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  980 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  981 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  982 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  983 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  984 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  985 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  986 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  987 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  988 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  989 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  990 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  991 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  992 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_992 },
	/*  993 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  994 */ { _hs_type_short_integer,  { 0, 0 }, 0 },
	/*  995 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/*  996 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  997 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  998 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/*  999 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1000 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1001 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/* 1002 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1003 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1004 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1005 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1006 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1007 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1008 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1009 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1010 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1011 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1012 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1013 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/* 1014 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1015 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1016 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1017 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1018 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/* 1019 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_1019 },
	/* 1020 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1021 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1022 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1023 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1024 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1025 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1026 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1027 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1028 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1029 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1030 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1031 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1032 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1033 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1034 */ { _hs_type_real,           { 0, 0 }, 0 },
	/* 1035 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1036 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1037 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/* 1038 */ { _hs_type_long_integer,   { 0, 0 }, 0 },
	/* 1039 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1040 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1041 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1042 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1043 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1044 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1045 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1046 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1047 */ { _hs_type_boolean,        { 0, 0 }, &g_hs_external_boolean_1047 },
	/* 1048 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1049 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1050 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1051 */ { _hs_type_boolean,        { 0, 0 }, 0 },
	/* 1052 */ { _hs_type_boolean,        { 0, 0 }, 0 }
};

/* Points to the definitions above, in the same order. In a script's global index bit 15 marks an engine global,
   called external here, and the remaining 15 bits select its entry. */
s_hs_external_global *g_hs_builtin_global_lookup_table[k_hs_engine_global_count] =
{
	&g_hs_external_global_definitions_table[0], &g_hs_external_global_definitions_table[1],
	&g_hs_external_global_definitions_table[2], &g_hs_external_global_definitions_table[3],
	&g_hs_external_global_definitions_table[4], &g_hs_external_global_definitions_table[5],
	&g_hs_external_global_definitions_table[6], &g_hs_external_global_definitions_table[7],
	&g_hs_external_global_definitions_table[8], &g_hs_external_global_definitions_table[9],
	&g_hs_external_global_definitions_table[10], &g_hs_external_global_definitions_table[11],
	&g_hs_external_global_definitions_table[12], &g_hs_external_global_definitions_table[13],
	&g_hs_external_global_definitions_table[14], &g_hs_external_global_definitions_table[15],
	&g_hs_external_global_definitions_table[16], &g_hs_external_global_definitions_table[17],
	&g_hs_external_global_definitions_table[18], &g_hs_external_global_definitions_table[19],
	&g_hs_external_global_definitions_table[20], &g_hs_external_global_definitions_table[21],
	&g_hs_external_global_definitions_table[22], &g_hs_external_global_definitions_table[23],
	&g_hs_external_global_definitions_table[24], &g_hs_external_global_definitions_table[25],
	&g_hs_external_global_definitions_table[26], &g_hs_external_global_definitions_table[27],
	&g_hs_external_global_definitions_table[28], &g_hs_external_global_definitions_table[29],
	&g_hs_external_global_definitions_table[30], &g_hs_external_global_definitions_table[31],
	&g_hs_external_global_definitions_table[32], &g_hs_external_global_definitions_table[33],
	&g_hs_external_global_definitions_table[34], &g_hs_external_global_definitions_table[35],
	&g_hs_external_global_definitions_table[36], &g_hs_external_global_definitions_table[37],
	&g_hs_external_global_definitions_table[38], &g_hs_external_global_definitions_table[39],
	&g_hs_external_global_definitions_table[40], &g_hs_external_global_definitions_table[41],
	&g_hs_external_global_definitions_table[42], &g_hs_external_global_definitions_table[43],
	&g_hs_external_global_definitions_table[44], &g_hs_external_global_definitions_table[45],
	&g_hs_external_global_definitions_table[46], &g_hs_external_global_definitions_table[47],
	&g_hs_external_global_definitions_table[48], &g_hs_external_global_definitions_table[49],
	&g_hs_external_global_definitions_table[50], &g_hs_external_global_definitions_table[51],
	&g_hs_external_global_definitions_table[52], &g_hs_external_global_definitions_table[53],
	&g_hs_external_global_definitions_table[54], &g_hs_external_global_definitions_table[55],
	&g_hs_external_global_definitions_table[56], &g_hs_external_global_definitions_table[57],
	&g_hs_external_global_definitions_table[58], &g_hs_external_global_definitions_table[59],
	&g_hs_external_global_definitions_table[60], &g_hs_external_global_definitions_table[61],
	&g_hs_external_global_definitions_table[62], &g_hs_external_global_definitions_table[63],
	&g_hs_external_global_definitions_table[64], &g_hs_external_global_definitions_table[65],
	&g_hs_external_global_definitions_table[66], &g_hs_external_global_definitions_table[67],
	&g_hs_external_global_definitions_table[68], &g_hs_external_global_definitions_table[69],
	&g_hs_external_global_definitions_table[70], &g_hs_external_global_definitions_table[71],
	&g_hs_external_global_definitions_table[72], &g_hs_external_global_definitions_table[73],
	&g_hs_external_global_definitions_table[74], &g_hs_external_global_definitions_table[75],
	&g_hs_external_global_definitions_table[76], &g_hs_external_global_definitions_table[77],
	&g_hs_external_global_definitions_table[78], &g_hs_external_global_definitions_table[79],
	&g_hs_external_global_definitions_table[80], &g_hs_external_global_definitions_table[81],
	&g_hs_external_global_definitions_table[82], &g_hs_external_global_definitions_table[83],
	&g_hs_external_global_definitions_table[84], &g_hs_external_global_definitions_table[85],
	&g_hs_external_global_definitions_table[86], &g_hs_external_global_definitions_table[87],
	&g_hs_external_global_definitions_table[88], &g_hs_external_global_definitions_table[89],
	&g_hs_external_global_definitions_table[90], &g_hs_external_global_definitions_table[91],
	&g_hs_external_global_definitions_table[92], &g_hs_external_global_definitions_table[93],
	&g_hs_external_global_definitions_table[94], &g_hs_external_global_definitions_table[95],
	&g_hs_external_global_definitions_table[96], &g_hs_external_global_definitions_table[97],
	&g_hs_external_global_definitions_table[98], &g_hs_external_global_definitions_table[99],
	&g_hs_external_global_definitions_table[100], &g_hs_external_global_definitions_table[101],
	&g_hs_external_global_definitions_table[102], &g_hs_external_global_definitions_table[103],
	&g_hs_external_global_definitions_table[104], &g_hs_external_global_definitions_table[105],
	&g_hs_external_global_definitions_table[106], &g_hs_external_global_definitions_table[107],
	&g_hs_external_global_definitions_table[108], &g_hs_external_global_definitions_table[109],
	&g_hs_external_global_definitions_table[110], &g_hs_external_global_definitions_table[111],
	&g_hs_external_global_definitions_table[112], &g_hs_external_global_definitions_table[113],
	&g_hs_external_global_definitions_table[114], &g_hs_external_global_definitions_table[115],
	&g_hs_external_global_definitions_table[116], &g_hs_external_global_definitions_table[117],
	&g_hs_external_global_definitions_table[118], &g_hs_external_global_definitions_table[119],
	&g_hs_external_global_definitions_table[120], &g_hs_external_global_definitions_table[121],
	&g_hs_external_global_definitions_table[122], &g_hs_external_global_definitions_table[123],
	&g_hs_external_global_definitions_table[124], &g_hs_external_global_definitions_table[125],
	&g_hs_external_global_definitions_table[126], &g_hs_external_global_definitions_table[127],
	&g_hs_external_global_definitions_table[128], &g_hs_external_global_definitions_table[129],
	&g_hs_external_global_definitions_table[130], &g_hs_external_global_definitions_table[131],
	&g_hs_external_global_definitions_table[132], &g_hs_external_global_definitions_table[133],
	&g_hs_external_global_definitions_table[134], &g_hs_external_global_definitions_table[135],
	&g_hs_external_global_definitions_table[136], &g_hs_external_global_definitions_table[137],
	&g_hs_external_global_definitions_table[138], &g_hs_external_global_definitions_table[139],
	&g_hs_external_global_definitions_table[140], &g_hs_external_global_definitions_table[141],
	&g_hs_external_global_definitions_table[142], &g_hs_external_global_definitions_table[143],
	&g_hs_external_global_definitions_table[144], &g_hs_external_global_definitions_table[145],
	&g_hs_external_global_definitions_table[146], &g_hs_external_global_definitions_table[147],
	&g_hs_external_global_definitions_table[148], &g_hs_external_global_definitions_table[149],
	&g_hs_external_global_definitions_table[150], &g_hs_external_global_definitions_table[151],
	&g_hs_external_global_definitions_table[152], &g_hs_external_global_definitions_table[153],
	&g_hs_external_global_definitions_table[154], &g_hs_external_global_definitions_table[155],
	&g_hs_external_global_definitions_table[156], &g_hs_external_global_definitions_table[157],
	&g_hs_external_global_definitions_table[158], &g_hs_external_global_definitions_table[159],
	&g_hs_external_global_definitions_table[160], &g_hs_external_global_definitions_table[161],
	&g_hs_external_global_definitions_table[162], &g_hs_external_global_definitions_table[163],
	&g_hs_external_global_definitions_table[164], &g_hs_external_global_definitions_table[165],
	&g_hs_external_global_definitions_table[166], &g_hs_external_global_definitions_table[167],
	&g_hs_external_global_definitions_table[168], &g_hs_external_global_definitions_table[169],
	&g_hs_external_global_definitions_table[170], &g_hs_external_global_definitions_table[171],
	&g_hs_external_global_definitions_table[172], &g_hs_external_global_definitions_table[173],
	&g_hs_external_global_definitions_table[174], &g_hs_external_global_definitions_table[175],
	&g_hs_external_global_definitions_table[176], &g_hs_external_global_definitions_table[177],
	&g_hs_external_global_definitions_table[178], &g_hs_external_global_definitions_table[179],
	&g_hs_external_global_definitions_table[180], &g_hs_external_global_definitions_table[181],
	&g_hs_external_global_definitions_table[182], &g_hs_external_global_definitions_table[183],
	&g_hs_external_global_definitions_table[184], &g_hs_external_global_definitions_table[185],
	&g_hs_external_global_definitions_table[186], &g_hs_external_global_definitions_table[187],
	&g_hs_external_global_definitions_table[188], &g_hs_external_global_definitions_table[189],
	&g_hs_external_global_definitions_table[190], &g_hs_external_global_definitions_table[191],
	&g_hs_external_global_definitions_table[192], &g_hs_external_global_definitions_table[193],
	&g_hs_external_global_definitions_table[194], &g_hs_external_global_definitions_table[195],
	&g_hs_external_global_definitions_table[196], &g_hs_external_global_definitions_table[197],
	&g_hs_external_global_definitions_table[198], &g_hs_external_global_definitions_table[199],
	&g_hs_external_global_definitions_table[200], &g_hs_external_global_definitions_table[201],
	&g_hs_external_global_definitions_table[202], &g_hs_external_global_definitions_table[203],
	&g_hs_external_global_definitions_table[204], &g_hs_external_global_definitions_table[205],
	&g_hs_external_global_definitions_table[206], &g_hs_external_global_definitions_table[207],
	&g_hs_external_global_definitions_table[208], &g_hs_external_global_definitions_table[209],
	&g_hs_external_global_definitions_table[210], &g_hs_external_global_definitions_table[211],
	&g_hs_external_global_definitions_table[212], &g_hs_external_global_definitions_table[213],
	&g_hs_external_global_definitions_table[214], &g_hs_external_global_definitions_table[215],
	&g_hs_external_global_definitions_table[216], &g_hs_external_global_definitions_table[217],
	&g_hs_external_global_definitions_table[218], &g_hs_external_global_definitions_table[219],
	&g_hs_external_global_definitions_table[220], &g_hs_external_global_definitions_table[221],
	&g_hs_external_global_definitions_table[222], &g_hs_external_global_definitions_table[223],
	&g_hs_external_global_definitions_table[224], &g_hs_external_global_definitions_table[225],
	&g_hs_external_global_definitions_table[226], &g_hs_external_global_definitions_table[227],
	&g_hs_external_global_definitions_table[228], &g_hs_external_global_definitions_table[229],
	&g_hs_external_global_definitions_table[230], &g_hs_external_global_definitions_table[231],
	&g_hs_external_global_definitions_table[232], &g_hs_external_global_definitions_table[233],
	&g_hs_external_global_definitions_table[234], &g_hs_external_global_definitions_table[235],
	&g_hs_external_global_definitions_table[236], &g_hs_external_global_definitions_table[237],
	&g_hs_external_global_definitions_table[238], &g_hs_external_global_definitions_table[239],
	&g_hs_external_global_definitions_table[240], &g_hs_external_global_definitions_table[241],
	&g_hs_external_global_definitions_table[242], &g_hs_external_global_definitions_table[243],
	&g_hs_external_global_definitions_table[244], &g_hs_external_global_definitions_table[245],
	&g_hs_external_global_definitions_table[246], &g_hs_external_global_definitions_table[247],
	&g_hs_external_global_definitions_table[248], &g_hs_external_global_definitions_table[249],
	&g_hs_external_global_definitions_table[250], &g_hs_external_global_definitions_table[251],
	&g_hs_external_global_definitions_table[252], &g_hs_external_global_definitions_table[253],
	&g_hs_external_global_definitions_table[254], &g_hs_external_global_definitions_table[255],
	&g_hs_external_global_definitions_table[256], &g_hs_external_global_definitions_table[257],
	&g_hs_external_global_definitions_table[258], &g_hs_external_global_definitions_table[259],
	&g_hs_external_global_definitions_table[260], &g_hs_external_global_definitions_table[261],
	&g_hs_external_global_definitions_table[262], &g_hs_external_global_definitions_table[263],
	&g_hs_external_global_definitions_table[264], &g_hs_external_global_definitions_table[265],
	&g_hs_external_global_definitions_table[266], &g_hs_external_global_definitions_table[267],
	&g_hs_external_global_definitions_table[268], &g_hs_external_global_definitions_table[269],
	&g_hs_external_global_definitions_table[270], &g_hs_external_global_definitions_table[271],
	&g_hs_external_global_definitions_table[272], &g_hs_external_global_definitions_table[273],
	&g_hs_external_global_definitions_table[274], &g_hs_external_global_definitions_table[275],
	&g_hs_external_global_definitions_table[276], &g_hs_external_global_definitions_table[277],
	&g_hs_external_global_definitions_table[278], &g_hs_external_global_definitions_table[279],
	&g_hs_external_global_definitions_table[280], &g_hs_external_global_definitions_table[281],
	&g_hs_external_global_definitions_table[282], &g_hs_external_global_definitions_table[283],
	&g_hs_external_global_definitions_table[284], &g_hs_external_global_definitions_table[285],
	&g_hs_external_global_definitions_table[286], &g_hs_external_global_definitions_table[287],
	&g_hs_external_global_definitions_table[288], &g_hs_external_global_definitions_table[289],
	&g_hs_external_global_definitions_table[290], &g_hs_external_global_definitions_table[291],
	&g_hs_external_global_definitions_table[292], &g_hs_external_global_definitions_table[293],
	&g_hs_external_global_definitions_table[294], &g_hs_external_global_definitions_table[295],
	&g_hs_external_global_definitions_table[296], &g_hs_external_global_definitions_table[297],
	&g_hs_external_global_definitions_table[298], &g_hs_external_global_definitions_table[299],
	&g_hs_external_global_definitions_table[300], &g_hs_external_global_definitions_table[301],
	&g_hs_external_global_definitions_table[302], &g_hs_external_global_definitions_table[303],
	&g_hs_external_global_definitions_table[304], &g_hs_external_global_definitions_table[305],
	&g_hs_external_global_definitions_table[306], &g_hs_external_global_definitions_table[307],
	&g_hs_external_global_definitions_table[308], &g_hs_external_global_definitions_table[309],
	&g_hs_external_global_definitions_table[310], &g_hs_external_global_definitions_table[311],
	&g_hs_external_global_definitions_table[312], &g_hs_external_global_definitions_table[313],
	&g_hs_external_global_definitions_table[314], &g_hs_external_global_definitions_table[315],
	&g_hs_external_global_definitions_table[316], &g_hs_external_global_definitions_table[317],
	&g_hs_external_global_definitions_table[318], &g_hs_external_global_definitions_table[319],
	&g_hs_external_global_definitions_table[320], &g_hs_external_global_definitions_table[321],
	&g_hs_external_global_definitions_table[322], &g_hs_external_global_definitions_table[323],
	&g_hs_external_global_definitions_table[324], &g_hs_external_global_definitions_table[325],
	&g_hs_external_global_definitions_table[326], &g_hs_external_global_definitions_table[327],
	&g_hs_external_global_definitions_table[328], &g_hs_external_global_definitions_table[329],
	&g_hs_external_global_definitions_table[330], &g_hs_external_global_definitions_table[331],
	&g_hs_external_global_definitions_table[332], &g_hs_external_global_definitions_table[333],
	&g_hs_external_global_definitions_table[334], &g_hs_external_global_definitions_table[335],
	&g_hs_external_global_definitions_table[336], &g_hs_external_global_definitions_table[337],
	&g_hs_external_global_definitions_table[338], &g_hs_external_global_definitions_table[339],
	&g_hs_external_global_definitions_table[340], &g_hs_external_global_definitions_table[341],
	&g_hs_external_global_definitions_table[342], &g_hs_external_global_definitions_table[343],
	&g_hs_external_global_definitions_table[344], &g_hs_external_global_definitions_table[345],
	&g_hs_external_global_definitions_table[346], &g_hs_external_global_definitions_table[347],
	&g_hs_external_global_definitions_table[348], &g_hs_external_global_definitions_table[349],
	&g_hs_external_global_definitions_table[350], &g_hs_external_global_definitions_table[351],
	&g_hs_external_global_definitions_table[352], &g_hs_external_global_definitions_table[353],
	&g_hs_external_global_definitions_table[354], &g_hs_external_global_definitions_table[355],
	&g_hs_external_global_definitions_table[356], &g_hs_external_global_definitions_table[357],
	&g_hs_external_global_definitions_table[358], &g_hs_external_global_definitions_table[359],
	&g_hs_external_global_definitions_table[360], &g_hs_external_global_definitions_table[361],
	&g_hs_external_global_definitions_table[362], &g_hs_external_global_definitions_table[363],
	&g_hs_external_global_definitions_table[364], &g_hs_external_global_definitions_table[365],
	&g_hs_external_global_definitions_table[366], &g_hs_external_global_definitions_table[367],
	&g_hs_external_global_definitions_table[368], &g_hs_external_global_definitions_table[369],
	&g_hs_external_global_definitions_table[370], &g_hs_external_global_definitions_table[371],
	&g_hs_external_global_definitions_table[372], &g_hs_external_global_definitions_table[373],
	&g_hs_external_global_definitions_table[374], &g_hs_external_global_definitions_table[375],
	&g_hs_external_global_definitions_table[376], &g_hs_external_global_definitions_table[377],
	&g_hs_external_global_definitions_table[378], &g_hs_external_global_definitions_table[379],
	&g_hs_external_global_definitions_table[380], &g_hs_external_global_definitions_table[381],
	&g_hs_external_global_definitions_table[382], &g_hs_external_global_definitions_table[383],
	&g_hs_external_global_definitions_table[384], &g_hs_external_global_definitions_table[385],
	&g_hs_external_global_definitions_table[386], &g_hs_external_global_definitions_table[387],
	&g_hs_external_global_definitions_table[388], &g_hs_external_global_definitions_table[389],
	&g_hs_external_global_definitions_table[390], &g_hs_external_global_definitions_table[391],
	&g_hs_external_global_definitions_table[392], &g_hs_external_global_definitions_table[393],
	&g_hs_external_global_definitions_table[394], &g_hs_external_global_definitions_table[395],
	&g_hs_external_global_definitions_table[396], &g_hs_external_global_definitions_table[397],
	&g_hs_external_global_definitions_table[398], &g_hs_external_global_definitions_table[399],
	&g_hs_external_global_definitions_table[400], &g_hs_external_global_definitions_table[401],
	&g_hs_external_global_definitions_table[402], &g_hs_external_global_definitions_table[403],
	&g_hs_external_global_definitions_table[404], &g_hs_external_global_definitions_table[405],
	&g_hs_external_global_definitions_table[406], &g_hs_external_global_definitions_table[407],
	&g_hs_external_global_definitions_table[408], &g_hs_external_global_definitions_table[409],
	&g_hs_external_global_definitions_table[410], &g_hs_external_global_definitions_table[411],
	&g_hs_external_global_definitions_table[412], &g_hs_external_global_definitions_table[413],
	&g_hs_external_global_definitions_table[414], &g_hs_external_global_definitions_table[415],
	&g_hs_external_global_definitions_table[416], &g_hs_external_global_definitions_table[417],
	&g_hs_external_global_definitions_table[418], &g_hs_external_global_definitions_table[419],
	&g_hs_external_global_definitions_table[420], &g_hs_external_global_definitions_table[421],
	&g_hs_external_global_definitions_table[422], &g_hs_external_global_definitions_table[423],
	&g_hs_external_global_definitions_table[424], &g_hs_external_global_definitions_table[425],
	&g_hs_external_global_definitions_table[426], &g_hs_external_global_definitions_table[427],
	&g_hs_external_global_definitions_table[428], &g_hs_external_global_definitions_table[429],
	&g_hs_external_global_definitions_table[430], &g_hs_external_global_definitions_table[431],
	&g_hs_external_global_definitions_table[432], &g_hs_external_global_definitions_table[433],
	&g_hs_external_global_definitions_table[434], &g_hs_external_global_definitions_table[435],
	&g_hs_external_global_definitions_table[436], &g_hs_external_global_definitions_table[437],
	&g_hs_external_global_definitions_table[438], &g_hs_external_global_definitions_table[439],
	&g_hs_external_global_definitions_table[440], &g_hs_external_global_definitions_table[441],
	&g_hs_external_global_definitions_table[442], &g_hs_external_global_definitions_table[443],
	&g_hs_external_global_definitions_table[444], &g_hs_external_global_definitions_table[445],
	&g_hs_external_global_definitions_table[446], &g_hs_external_global_definitions_table[447],
	&g_hs_external_global_definitions_table[448], &g_hs_external_global_definitions_table[449],
	&g_hs_external_global_definitions_table[450], &g_hs_external_global_definitions_table[451],
	&g_hs_external_global_definitions_table[452], &g_hs_external_global_definitions_table[453],
	&g_hs_external_global_definitions_table[454], &g_hs_external_global_definitions_table[455],
	&g_hs_external_global_definitions_table[456], &g_hs_external_global_definitions_table[457],
	&g_hs_external_global_definitions_table[458], &g_hs_external_global_definitions_table[459],
	&g_hs_external_global_definitions_table[460], &g_hs_external_global_definitions_table[461],
	&g_hs_external_global_definitions_table[462], &g_hs_external_global_definitions_table[463],
	&g_hs_external_global_definitions_table[464], &g_hs_external_global_definitions_table[465],
	&g_hs_external_global_definitions_table[466], &g_hs_external_global_definitions_table[467],
	&g_hs_external_global_definitions_table[468], &g_hs_external_global_definitions_table[469],
	&g_hs_external_global_definitions_table[470], &g_hs_external_global_definitions_table[471],
	&g_hs_external_global_definitions_table[472], &g_hs_external_global_definitions_table[473],
	&g_hs_external_global_definitions_table[474], &g_hs_external_global_definitions_table[475],
	&g_hs_external_global_definitions_table[476], &g_hs_external_global_definitions_table[477],
	&g_hs_external_global_definitions_table[478], &g_hs_external_global_definitions_table[479],
	&g_hs_external_global_definitions_table[480], &g_hs_external_global_definitions_table[481],
	&g_hs_external_global_definitions_table[482], &g_hs_external_global_definitions_table[483],
	&g_hs_external_global_definitions_table[484], &g_hs_external_global_definitions_table[485],
	&g_hs_external_global_definitions_table[486], &g_hs_external_global_definitions_table[487],
	&g_hs_external_global_definitions_table[488], &g_hs_external_global_definitions_table[489],
	&g_hs_external_global_definitions_table[490], &g_hs_external_global_definitions_table[491],
	&g_hs_external_global_definitions_table[492], &g_hs_external_global_definitions_table[493],
	&g_hs_external_global_definitions_table[494], &g_hs_external_global_definitions_table[495],
	&g_hs_external_global_definitions_table[496], &g_hs_external_global_definitions_table[497],
	&g_hs_external_global_definitions_table[498], &g_hs_external_global_definitions_table[499],
	&g_hs_external_global_definitions_table[500], &g_hs_external_global_definitions_table[501],
	&g_hs_external_global_definitions_table[502], &g_hs_external_global_definitions_table[503],
	&g_hs_external_global_definitions_table[504], &g_hs_external_global_definitions_table[505],
	&g_hs_external_global_definitions_table[506], &g_hs_external_global_definitions_table[507],
	&g_hs_external_global_definitions_table[508], &g_hs_external_global_definitions_table[509],
	&g_hs_external_global_definitions_table[510], &g_hs_external_global_definitions_table[511],
	&g_hs_external_global_definitions_table[512], &g_hs_external_global_definitions_table[513],
	&g_hs_external_global_definitions_table[514], &g_hs_external_global_definitions_table[515],
	&g_hs_external_global_definitions_table[516], &g_hs_external_global_definitions_table[517],
	&g_hs_external_global_definitions_table[518], &g_hs_external_global_definitions_table[519],
	&g_hs_external_global_definitions_table[520], &g_hs_external_global_definitions_table[521],
	&g_hs_external_global_definitions_table[522], &g_hs_external_global_definitions_table[523],
	&g_hs_external_global_definitions_table[524], &g_hs_external_global_definitions_table[525],
	&g_hs_external_global_definitions_table[526], &g_hs_external_global_definitions_table[527],
	&g_hs_external_global_definitions_table[528], &g_hs_external_global_definitions_table[529],
	&g_hs_external_global_definitions_table[530], &g_hs_external_global_definitions_table[531],
	&g_hs_external_global_definitions_table[532], &g_hs_external_global_definitions_table[533],
	&g_hs_external_global_definitions_table[534], &g_hs_external_global_definitions_table[535],
	&g_hs_external_global_definitions_table[536], &g_hs_external_global_definitions_table[537],
	&g_hs_external_global_definitions_table[538], &g_hs_external_global_definitions_table[539],
	&g_hs_external_global_definitions_table[540], &g_hs_external_global_definitions_table[541],
	&g_hs_external_global_definitions_table[542], &g_hs_external_global_definitions_table[543],
	&g_hs_external_global_definitions_table[544], &g_hs_external_global_definitions_table[545],
	&g_hs_external_global_definitions_table[546], &g_hs_external_global_definitions_table[547],
	&g_hs_external_global_definitions_table[548], &g_hs_external_global_definitions_table[549],
	&g_hs_external_global_definitions_table[550], &g_hs_external_global_definitions_table[551],
	&g_hs_external_global_definitions_table[552], &g_hs_external_global_definitions_table[553],
	&g_hs_external_global_definitions_table[554], &g_hs_external_global_definitions_table[555],
	&g_hs_external_global_definitions_table[556], &g_hs_external_global_definitions_table[557],
	&g_hs_external_global_definitions_table[558], &g_hs_external_global_definitions_table[559],
	&g_hs_external_global_definitions_table[560], &g_hs_external_global_definitions_table[561],
	&g_hs_external_global_definitions_table[562], &g_hs_external_global_definitions_table[563],
	&g_hs_external_global_definitions_table[564], &g_hs_external_global_definitions_table[565],
	&g_hs_external_global_definitions_table[566], &g_hs_external_global_definitions_table[567],
	&g_hs_external_global_definitions_table[568], &g_hs_external_global_definitions_table[569],
	&g_hs_external_global_definitions_table[570], &g_hs_external_global_definitions_table[571],
	&g_hs_external_global_definitions_table[572], &g_hs_external_global_definitions_table[573],
	&g_hs_external_global_definitions_table[574], &g_hs_external_global_definitions_table[575],
	&g_hs_external_global_definitions_table[576], &g_hs_external_global_definitions_table[577],
	&g_hs_external_global_definitions_table[578], &g_hs_external_global_definitions_table[579],
	&g_hs_external_global_definitions_table[580], &g_hs_external_global_definitions_table[581],
	&g_hs_external_global_definitions_table[582], &g_hs_external_global_definitions_table[583],
	&g_hs_external_global_definitions_table[584], &g_hs_external_global_definitions_table[585],
	&g_hs_external_global_definitions_table[586], &g_hs_external_global_definitions_table[587],
	&g_hs_external_global_definitions_table[588], &g_hs_external_global_definitions_table[589],
	&g_hs_external_global_definitions_table[590], &g_hs_external_global_definitions_table[591],
	&g_hs_external_global_definitions_table[592], &g_hs_external_global_definitions_table[593],
	&g_hs_external_global_definitions_table[594], &g_hs_external_global_definitions_table[595],
	&g_hs_external_global_definitions_table[596], &g_hs_external_global_definitions_table[597],
	&g_hs_external_global_definitions_table[598], &g_hs_external_global_definitions_table[599],
	&g_hs_external_global_definitions_table[600], &g_hs_external_global_definitions_table[601],
	&g_hs_external_global_definitions_table[602], &g_hs_external_global_definitions_table[603],
	&g_hs_external_global_definitions_table[604], &g_hs_external_global_definitions_table[605],
	&g_hs_external_global_definitions_table[606], &g_hs_external_global_definitions_table[607],
	&g_hs_external_global_definitions_table[608], &g_hs_external_global_definitions_table[609],
	&g_hs_external_global_definitions_table[610], &g_hs_external_global_definitions_table[611],
	&g_hs_external_global_definitions_table[612], &g_hs_external_global_definitions_table[613],
	&g_hs_external_global_definitions_table[614], &g_hs_external_global_definitions_table[615],
	&g_hs_external_global_definitions_table[616], &g_hs_external_global_definitions_table[617],
	&g_hs_external_global_definitions_table[618], &g_hs_external_global_definitions_table[619],
	&g_hs_external_global_definitions_table[620], &g_hs_external_global_definitions_table[621],
	&g_hs_external_global_definitions_table[622], &g_hs_external_global_definitions_table[623],
	&g_hs_external_global_definitions_table[624], &g_hs_external_global_definitions_table[625],
	&g_hs_external_global_definitions_table[626], &g_hs_external_global_definitions_table[627],
	&g_hs_external_global_definitions_table[628], &g_hs_external_global_definitions_table[629],
	&g_hs_external_global_definitions_table[630], &g_hs_external_global_definitions_table[631],
	&g_hs_external_global_definitions_table[632], &g_hs_external_global_definitions_table[633],
	&g_hs_external_global_definitions_table[634], &g_hs_external_global_definitions_table[635],
	&g_hs_external_global_definitions_table[636], &g_hs_external_global_definitions_table[637],
	&g_hs_external_global_definitions_table[638], &g_hs_external_global_definitions_table[639],
	&g_hs_external_global_definitions_table[640], &g_hs_external_global_definitions_table[641],
	&g_hs_external_global_definitions_table[642], &g_hs_external_global_definitions_table[643],
	&g_hs_external_global_definitions_table[644], &g_hs_external_global_definitions_table[645],
	&g_hs_external_global_definitions_table[646], &g_hs_external_global_definitions_table[647],
	&g_hs_external_global_definitions_table[648], &g_hs_external_global_definitions_table[649],
	&g_hs_external_global_definitions_table[650], &g_hs_external_global_definitions_table[651],
	&g_hs_external_global_definitions_table[652], &g_hs_external_global_definitions_table[653],
	&g_hs_external_global_definitions_table[654], &g_hs_external_global_definitions_table[655],
	&g_hs_external_global_definitions_table[656], &g_hs_external_global_definitions_table[657],
	&g_hs_external_global_definitions_table[658], &g_hs_external_global_definitions_table[659],
	&g_hs_external_global_definitions_table[660], &g_hs_external_global_definitions_table[661],
	&g_hs_external_global_definitions_table[662], &g_hs_external_global_definitions_table[663],
	&g_hs_external_global_definitions_table[664], &g_hs_external_global_definitions_table[665],
	&g_hs_external_global_definitions_table[666], &g_hs_external_global_definitions_table[667],
	&g_hs_external_global_definitions_table[668], &g_hs_external_global_definitions_table[669],
	&g_hs_external_global_definitions_table[670], &g_hs_external_global_definitions_table[671],
	&g_hs_external_global_definitions_table[672], &g_hs_external_global_definitions_table[673],
	&g_hs_external_global_definitions_table[674], &g_hs_external_global_definitions_table[675],
	&g_hs_external_global_definitions_table[676], &g_hs_external_global_definitions_table[677],
	&g_hs_external_global_definitions_table[678], &g_hs_external_global_definitions_table[679],
	&g_hs_external_global_definitions_table[680], &g_hs_external_global_definitions_table[681],
	&g_hs_external_global_definitions_table[682], &g_hs_external_global_definitions_table[683],
	&g_hs_external_global_definitions_table[684], &g_hs_external_global_definitions_table[685],
	&g_hs_external_global_definitions_table[686], &g_hs_external_global_definitions_table[687],
	&g_hs_external_global_definitions_table[688], &g_hs_external_global_definitions_table[689],
	&g_hs_external_global_definitions_table[690], &g_hs_external_global_definitions_table[691],
	&g_hs_external_global_definitions_table[692], &g_hs_external_global_definitions_table[693],
	&g_hs_external_global_definitions_table[694], &g_hs_external_global_definitions_table[695],
	&g_hs_external_global_definitions_table[696], &g_hs_external_global_definitions_table[697],
	&g_hs_external_global_definitions_table[698], &g_hs_external_global_definitions_table[699],
	&g_hs_external_global_definitions_table[700], &g_hs_external_global_definitions_table[701],
	&g_hs_external_global_definitions_table[702], &g_hs_external_global_definitions_table[703],
	&g_hs_external_global_definitions_table[704], &g_hs_external_global_definitions_table[705],
	&g_hs_external_global_definitions_table[706], &g_hs_external_global_definitions_table[707],
	&g_hs_external_global_definitions_table[708], &g_hs_external_global_definitions_table[709],
	&g_hs_external_global_definitions_table[710], &g_hs_external_global_definitions_table[711],
	&g_hs_external_global_definitions_table[712], &g_hs_external_global_definitions_table[713],
	&g_hs_external_global_definitions_table[714], &g_hs_external_global_definitions_table[715],
	&g_hs_external_global_definitions_table[716], &g_hs_external_global_definitions_table[717],
	&g_hs_external_global_definitions_table[718], &g_hs_external_global_definitions_table[719],
	&g_hs_external_global_definitions_table[720], &g_hs_external_global_definitions_table[721],
	&g_hs_external_global_definitions_table[722], &g_hs_external_global_definitions_table[723],
	&g_hs_external_global_definitions_table[724], &g_hs_external_global_definitions_table[725],
	&g_hs_external_global_definitions_table[726], &g_hs_external_global_definitions_table[727],
	&g_hs_external_global_definitions_table[728], &g_hs_external_global_definitions_table[729],
	&g_hs_external_global_definitions_table[730], &g_hs_external_global_definitions_table[731],
	&g_hs_external_global_definitions_table[732], &g_hs_external_global_definitions_table[733],
	&g_hs_external_global_definitions_table[734], &g_hs_external_global_definitions_table[735],
	&g_hs_external_global_definitions_table[736], &g_hs_external_global_definitions_table[737],
	&g_hs_external_global_definitions_table[738], &g_hs_external_global_definitions_table[739],
	&g_hs_external_global_definitions_table[740], &g_hs_external_global_definitions_table[741],
	&g_hs_external_global_definitions_table[742], &g_hs_external_global_definitions_table[743],
	&g_hs_external_global_definitions_table[744], &g_hs_external_global_definitions_table[745],
	&g_hs_external_global_definitions_table[746], &g_hs_external_global_definitions_table[747],
	&g_hs_external_global_definitions_table[748], &g_hs_external_global_definitions_table[749],
	&g_hs_external_global_definitions_table[750], &g_hs_external_global_definitions_table[751],
	&g_hs_external_global_definitions_table[752], &g_hs_external_global_definitions_table[753],
	&g_hs_external_global_definitions_table[754], &g_hs_external_global_definitions_table[755],
	&g_hs_external_global_definitions_table[756], &g_hs_external_global_definitions_table[757],
	&g_hs_external_global_definitions_table[758], &g_hs_external_global_definitions_table[759],
	&g_hs_external_global_definitions_table[760], &g_hs_external_global_definitions_table[761],
	&g_hs_external_global_definitions_table[762], &g_hs_external_global_definitions_table[763],
	&g_hs_external_global_definitions_table[764], &g_hs_external_global_definitions_table[765],
	&g_hs_external_global_definitions_table[766], &g_hs_external_global_definitions_table[767],
	&g_hs_external_global_definitions_table[768], &g_hs_external_global_definitions_table[769],
	&g_hs_external_global_definitions_table[770], &g_hs_external_global_definitions_table[771],
	&g_hs_external_global_definitions_table[772], &g_hs_external_global_definitions_table[773],
	&g_hs_external_global_definitions_table[774], &g_hs_external_global_definitions_table[775],
	&g_hs_external_global_definitions_table[776], &g_hs_external_global_definitions_table[777],
	&g_hs_external_global_definitions_table[778], &g_hs_external_global_definitions_table[779],
	&g_hs_external_global_definitions_table[780], &g_hs_external_global_definitions_table[781],
	&g_hs_external_global_definitions_table[782], &g_hs_external_global_definitions_table[783],
	&g_hs_external_global_definitions_table[784], &g_hs_external_global_definitions_table[785],
	&g_hs_external_global_definitions_table[786], &g_hs_external_global_definitions_table[787],
	&g_hs_external_global_definitions_table[788], &g_hs_external_global_definitions_table[789],
	&g_hs_external_global_definitions_table[790], &g_hs_external_global_definitions_table[791],
	&g_hs_external_global_definitions_table[792], &g_hs_external_global_definitions_table[793],
	&g_hs_external_global_definitions_table[794], &g_hs_external_global_definitions_table[795],
	&g_hs_external_global_definitions_table[796], &g_hs_external_global_definitions_table[797],
	&g_hs_external_global_definitions_table[798], &g_hs_external_global_definitions_table[799],
	&g_hs_external_global_definitions_table[800], &g_hs_external_global_definitions_table[801],
	&g_hs_external_global_definitions_table[802], &g_hs_external_global_definitions_table[803],
	&g_hs_external_global_definitions_table[804], &g_hs_external_global_definitions_table[805],
	&g_hs_external_global_definitions_table[806], &g_hs_external_global_definitions_table[807],
	&g_hs_external_global_definitions_table[808], &g_hs_external_global_definitions_table[809],
	&g_hs_external_global_definitions_table[810], &g_hs_external_global_definitions_table[811],
	&g_hs_external_global_definitions_table[812], &g_hs_external_global_definitions_table[813],
	&g_hs_external_global_definitions_table[814], &g_hs_external_global_definitions_table[815],
	&g_hs_external_global_definitions_table[816], &g_hs_external_global_definitions_table[817],
	&g_hs_external_global_definitions_table[818], &g_hs_external_global_definitions_table[819],
	&g_hs_external_global_definitions_table[820], &g_hs_external_global_definitions_table[821],
	&g_hs_external_global_definitions_table[822], &g_hs_external_global_definitions_table[823],
	&g_hs_external_global_definitions_table[824], &g_hs_external_global_definitions_table[825],
	&g_hs_external_global_definitions_table[826], &g_hs_external_global_definitions_table[827],
	&g_hs_external_global_definitions_table[828], &g_hs_external_global_definitions_table[829],
	&g_hs_external_global_definitions_table[830], &g_hs_external_global_definitions_table[831],
	&g_hs_external_global_definitions_table[832], &g_hs_external_global_definitions_table[833],
	&g_hs_external_global_definitions_table[834], &g_hs_external_global_definitions_table[835],
	&g_hs_external_global_definitions_table[836], &g_hs_external_global_definitions_table[837],
	&g_hs_external_global_definitions_table[838], &g_hs_external_global_definitions_table[839],
	&g_hs_external_global_definitions_table[840], &g_hs_external_global_definitions_table[841],
	&g_hs_external_global_definitions_table[842], &g_hs_external_global_definitions_table[843],
	&g_hs_external_global_definitions_table[844], &g_hs_external_global_definitions_table[845],
	&g_hs_external_global_definitions_table[846], &g_hs_external_global_definitions_table[847],
	&g_hs_external_global_definitions_table[848], &g_hs_external_global_definitions_table[849],
	&g_hs_external_global_definitions_table[850], &g_hs_external_global_definitions_table[851],
	&g_hs_external_global_definitions_table[852], &g_hs_external_global_definitions_table[853],
	&g_hs_external_global_definitions_table[854], &g_hs_external_global_definitions_table[855],
	&g_hs_external_global_definitions_table[856], &g_hs_external_global_definitions_table[857],
	&g_hs_external_global_definitions_table[858], &g_hs_external_global_definitions_table[859],
	&g_hs_external_global_definitions_table[860], &g_hs_external_global_definitions_table[861],
	&g_hs_external_global_definitions_table[862], &g_hs_external_global_definitions_table[863],
	&g_hs_external_global_definitions_table[864], &g_hs_external_global_definitions_table[865],
	&g_hs_external_global_definitions_table[866], &g_hs_external_global_definitions_table[867],
	&g_hs_external_global_definitions_table[868], &g_hs_external_global_definitions_table[869],
	&g_hs_external_global_definitions_table[870], &g_hs_external_global_definitions_table[871],
	&g_hs_external_global_definitions_table[872], &g_hs_external_global_definitions_table[873],
	&g_hs_external_global_definitions_table[874], &g_hs_external_global_definitions_table[875],
	&g_hs_external_global_definitions_table[876], &g_hs_external_global_definitions_table[877],
	&g_hs_external_global_definitions_table[878], &g_hs_external_global_definitions_table[879],
	&g_hs_external_global_definitions_table[880], &g_hs_external_global_definitions_table[881],
	&g_hs_external_global_definitions_table[882], &g_hs_external_global_definitions_table[883],
	&g_hs_external_global_definitions_table[884], &g_hs_external_global_definitions_table[885],
	&g_hs_external_global_definitions_table[886], &g_hs_external_global_definitions_table[887],
	&g_hs_external_global_definitions_table[888], &g_hs_external_global_definitions_table[889],
	&g_hs_external_global_definitions_table[890], &g_hs_external_global_definitions_table[891],
	&g_hs_external_global_definitions_table[892], &g_hs_external_global_definitions_table[893],
	&g_hs_external_global_definitions_table[894], &g_hs_external_global_definitions_table[895],
	&g_hs_external_global_definitions_table[896], &g_hs_external_global_definitions_table[897],
	&g_hs_external_global_definitions_table[898], &g_hs_external_global_definitions_table[899],
	&g_hs_external_global_definitions_table[900], &g_hs_external_global_definitions_table[901],
	&g_hs_external_global_definitions_table[902], &g_hs_external_global_definitions_table[903],
	&g_hs_external_global_definitions_table[904], &g_hs_external_global_definitions_table[905],
	&g_hs_external_global_definitions_table[906], &g_hs_external_global_definitions_table[907],
	&g_hs_external_global_definitions_table[908], &g_hs_external_global_definitions_table[909],
	&g_hs_external_global_definitions_table[910], &g_hs_external_global_definitions_table[911],
	&g_hs_external_global_definitions_table[912], &g_hs_external_global_definitions_table[913],
	&g_hs_external_global_definitions_table[914], &g_hs_external_global_definitions_table[915],
	&g_hs_external_global_definitions_table[916], &g_hs_external_global_definitions_table[917],
	&g_hs_external_global_definitions_table[918], &g_hs_external_global_definitions_table[919],
	&g_hs_external_global_definitions_table[920], &g_hs_external_global_definitions_table[921],
	&g_hs_external_global_definitions_table[922], &g_hs_external_global_definitions_table[923],
	&g_hs_external_global_definitions_table[924], &g_hs_external_global_definitions_table[925],
	&g_hs_external_global_definitions_table[926], &g_hs_external_global_definitions_table[927],
	&g_hs_external_global_definitions_table[928], &g_hs_external_global_definitions_table[929],
	&g_hs_external_global_definitions_table[930], &g_hs_external_global_definitions_table[931],
	&g_hs_external_global_definitions_table[932], &g_hs_external_global_definitions_table[933],
	&g_hs_external_global_definitions_table[934], &g_hs_external_global_definitions_table[935],
	&g_hs_external_global_definitions_table[936], &g_hs_external_global_definitions_table[937],
	&g_hs_external_global_definitions_table[938], &g_hs_external_global_definitions_table[939],
	&g_hs_external_global_definitions_table[940], &g_hs_external_global_definitions_table[941],
	&g_hs_external_global_definitions_table[942], &g_hs_external_global_definitions_table[943],
	&g_hs_external_global_definitions_table[944], &g_hs_external_global_definitions_table[945],
	&g_hs_external_global_definitions_table[946], &g_hs_external_global_definitions_table[947],
	&g_hs_external_global_definitions_table[948], &g_hs_external_global_definitions_table[949],
	&g_hs_external_global_definitions_table[950], &g_hs_external_global_definitions_table[951],
	&g_hs_external_global_definitions_table[952], &g_hs_external_global_definitions_table[953],
	&g_hs_external_global_definitions_table[954], &g_hs_external_global_definitions_table[955],
	&g_hs_external_global_definitions_table[956], &g_hs_external_global_definitions_table[957],
	&g_hs_external_global_definitions_table[958], &g_hs_external_global_definitions_table[959],
	&g_hs_external_global_definitions_table[960], &g_hs_external_global_definitions_table[961],
	&g_hs_external_global_definitions_table[962], &g_hs_external_global_definitions_table[963],
	&g_hs_external_global_definitions_table[964], &g_hs_external_global_definitions_table[965],
	&g_hs_external_global_definitions_table[966], &g_hs_external_global_definitions_table[967],
	&g_hs_external_global_definitions_table[968], &g_hs_external_global_definitions_table[969],
	&g_hs_external_global_definitions_table[970], &g_hs_external_global_definitions_table[971],
	&g_hs_external_global_definitions_table[972], &g_hs_external_global_definitions_table[973],
	&g_hs_external_global_definitions_table[974], &g_hs_external_global_definitions_table[975],
	&g_hs_external_global_definitions_table[976], &g_hs_external_global_definitions_table[977],
	&g_hs_external_global_definitions_table[978], &g_hs_external_global_definitions_table[979],
	&g_hs_external_global_definitions_table[980], &g_hs_external_global_definitions_table[981],
	&g_hs_external_global_definitions_table[982], &g_hs_external_global_definitions_table[983],
	&g_hs_external_global_definitions_table[984], &g_hs_external_global_definitions_table[985],
	&g_hs_external_global_definitions_table[986], &g_hs_external_global_definitions_table[987],
	&g_hs_external_global_definitions_table[988], &g_hs_external_global_definitions_table[989],
	&g_hs_external_global_definitions_table[990], &g_hs_external_global_definitions_table[991],
	&g_hs_external_global_definitions_table[992], &g_hs_external_global_definitions_table[993],
	&g_hs_external_global_definitions_table[994], &g_hs_external_global_definitions_table[995],
	&g_hs_external_global_definitions_table[996], &g_hs_external_global_definitions_table[997],
	&g_hs_external_global_definitions_table[998], &g_hs_external_global_definitions_table[999],
	&g_hs_external_global_definitions_table[1000], &g_hs_external_global_definitions_table[1001],
	&g_hs_external_global_definitions_table[1002], &g_hs_external_global_definitions_table[1003],
	&g_hs_external_global_definitions_table[1004], &g_hs_external_global_definitions_table[1005],
	&g_hs_external_global_definitions_table[1006], &g_hs_external_global_definitions_table[1007],
	&g_hs_external_global_definitions_table[1008], &g_hs_external_global_definitions_table[1009],
	&g_hs_external_global_definitions_table[1010], &g_hs_external_global_definitions_table[1011],
	&g_hs_external_global_definitions_table[1012], &g_hs_external_global_definitions_table[1013],
	&g_hs_external_global_definitions_table[1014], &g_hs_external_global_definitions_table[1015],
	&g_hs_external_global_definitions_table[1016], &g_hs_external_global_definitions_table[1017],
	&g_hs_external_global_definitions_table[1018], &g_hs_external_global_definitions_table[1019],
	&g_hs_external_global_definitions_table[1020], &g_hs_external_global_definitions_table[1021],
	&g_hs_external_global_definitions_table[1022], &g_hs_external_global_definitions_table[1023],
	&g_hs_external_global_definitions_table[1024], &g_hs_external_global_definitions_table[1025],
	&g_hs_external_global_definitions_table[1026], &g_hs_external_global_definitions_table[1027],
	&g_hs_external_global_definitions_table[1028], &g_hs_external_global_definitions_table[1029],
	&g_hs_external_global_definitions_table[1030], &g_hs_external_global_definitions_table[1031],
	&g_hs_external_global_definitions_table[1032], &g_hs_external_global_definitions_table[1033],
	&g_hs_external_global_definitions_table[1034], &g_hs_external_global_definitions_table[1035],
	&g_hs_external_global_definitions_table[1036], &g_hs_external_global_definitions_table[1037],
	&g_hs_external_global_definitions_table[1038], &g_hs_external_global_definitions_table[1039],
	&g_hs_external_global_definitions_table[1040], &g_hs_external_global_definitions_table[1041],
	&g_hs_external_global_definitions_table[1042], &g_hs_external_global_definitions_table[1043],
	&g_hs_external_global_definitions_table[1044], &g_hs_external_global_definitions_table[1045],
	&g_hs_external_global_definitions_table[1046], &g_hs_external_global_definitions_table[1047],
	&g_hs_external_global_definitions_table[1048], &g_hs_external_global_definitions_table[1049],
	&g_hs_external_global_definitions_table[1050], &g_hs_external_global_definitions_table[1051],
	&g_hs_external_global_definitions_table[1052]
};
/* A string global without an address reads as this empty text. */
char const *g_hs_empty_string_default = "";

// The argument syntax of the special forms, the functions without a fixed list of argument types.
// Nothing in the game reads it.
extern char const g_hs_usage_object[] = "<object>";
extern char const g_hs_usage_expression[] = "<expression>";
extern char const g_hs_usage_script_name[] = "<script name>";
// As in the original, the usage text omits the optional timeout after the polling interval.
extern char const g_hs_usage_boolean_optional_short[] = "<boolean> [<short>]";
extern char const g_hs_usage_optional_script[] = "[<script>]";
extern char const g_hs_usage_short_optional_script[] = "<short> [<script>]";
extern char const g_hs_usage_two_expressions[] = "<expression> <expression>";
extern char const g_hs_usage_two_numbers[] = "<number> <number>";
extern char const g_hs_usage_numbers[] = "<number(s)>";
extern char const g_hs_usage_booleans[] = "<boolean(s)>";
extern char const g_hs_usage_variable_expression[] = "<variable name> <expression>";
extern char const g_hs_usage_cond_clauses[] = "(<boolean1> <result1>) [(<boolean2> <result2>) [...]]";
extern char const g_hs_usage_if_branches[] = "<boolean> <then> [<else>]";
extern char const g_hs_usage_expressions[] = "<expression(s)>";

long hs_thread_allocate(long script_index, byte type);
long hs_cast_primitive_value(long thread_index, short value_type, short type, long value);

// Returns the thread with the given index. Like hs_expression_get below, it uses the pool slot number and ignores
// the salt in the upper bits, which changes when a slot is reused.
inline s_hs_thread *hs_thread_get(long thread_index)
{
	return (s_hs_thread *)(g_hs_threads->data + (thread_index & k_record_pool_index_mask) * sizeof(s_hs_thread));
}

// Returns the expression node with the given index. A call's value initially indexes the node that names
// the function. The first argument follows that node. String binding overwrites value on string-typed calls.
inline s_hs_expression_node *hs_expression_get(long expression_index)
{
	return (s_hs_expression_node *)(g_hs_expression_nodes->data +
		(expression_index & k_record_pool_index_mask) * sizeof(s_hs_expression_node));
}

// Returns the scenario script at the given index. The index selects an array entry directly.
inline s_hs_script *hs_script_get(long script_index)
{
	return &g_scenario->scripts[script_index];
}

// Wakes the named script's first thread unless it has finished. A wake can restore an earlier sleep.
// Without a matching thread it does nothing. Only an AI command script can have several threads.
// The argument must hold the script index directly. The evaluator reads its low 16 bits without evaluation.
// @retail 0x208c40
void __stdcall hs_evaluate_wake_named_script(short function_index, long thread_index, bool initialize)
{
	s_hs_expression_node *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_node_index);
	s_hs_expression_node *name = hs_expression_get(expression->value);
	s_hs_expression_node *argument = hs_expression_get(name->next_node_index);
	long target_thread_index = hs_thread_for_script((short)argument->value);
	if (target_thread_index != NONE)
		hs_thread_wake(target_thread_index);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_wake_script_signature =
{
	_hs_type_void, k_hs_signature_with_usage, hs_evaluate_wake_named_script, g_hs_usage_script_name, 0, { 0 }
};

// Makes the named script's first thread dormant, even if it has finished. Without a matching thread
// it does nothing. Without a script argument the caller goes dormant. A wake can restore a saved sleep
// state. A delay of at least one rounded tick replaces dormancy with a timed sleep.
// The script argument must be a constant or global, since a call would give its result too late.
// @retail 0x208750
void __stdcall hs_evaluate_make_script_dormant(short function_index, long thread_index, bool initialize)
{
	s_hs_expression_node *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_node_index);
	s_hs_expression_node *name = hs_expression_get(expression->value);
	long argument_index = name->next_node_index;
	long target_thread_index = thread_index;
	if (argument_index != NONE)
	{
		long script_index;
		hs_thread_evaluate_expression(thread_index, &script_index, argument_index);
		target_thread_index = hs_thread_for_script((short)script_index);
	}
	if (target_thread_index != NONE)
		hs_thread_get(target_thread_index)->sleep_until = k_hs_thread_sleep_dormant;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_script_suspend_signature =
{
	_hs_type_void, k_hs_signature_with_usage, hs_evaluate_make_script_dormant, g_hs_usage_optional_script, 0, { 0 }
};

// The size in bytes of a value of each script type, in e_hs_type order. Each argument occupies
// four bytes, but equality tests compare only this many. Types without a value of their own have size 0.
extern short const g_hs_type_size_table[k_hs_type_count] =
{
	0, 0, 0, 0, 0, 1, 4, 2, 4, 4, 2, 4, 4, 2, 2, 2,
	2, 2, 4, 4, 2, 2, 2, 2, 2, 2, 2, 2, 4, 4, 2, 4,
	4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2,
	2, 2, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2, 2, 2
};

// Evaluates the four ordering tests: greater, less, greater or equal, less or equal.
// They compare real numbers, even for two integer arguments.
// Large integers can therefore compare as equal after conversion.
// @retail 0x208570
void __stdcall hs_evaluate_numeric_comparison(short function_index, long thread_index, bool initialize)
{
	// The first operand sets the expected type for both.
	s_hs_expression_node *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_node_index);
	s_hs_expression_node *name = hs_expression_get(expression->value);
	s_hs_expression_node *argument = hs_expression_get(name->next_node_index);
	short type = argument->type;
	short types[k_hs_comparison_operands];
	types[1] = type;
	types[0] = type;
	// A type mismatch leaves the second slot untouched.
	script_value *values = hs_evaluate_frame_collect_parameters(thread_index, k_hs_comparison_operands, types,
		initialize);
	if (values)
	{
		script_value result;
		bool comparison;
		switch (type)
		{
		case _hs_type_real:
		{
			real left = (real)values[0].real_value;
			real right = (real)values[1].real_value;
			switch (function_index)
			{
			case _hs_function_greater:
				comparison = left > right;
				break;
			case _hs_function_less:
				comparison = left < right;
				break;
			case _hs_function_greater_or_equal:
				comparison = left >= right;
				break;
			case _hs_function_less_or_equal:
				comparison = left <= right;
				break;
			default:
				comparison = false;
				break;
			}
			break;
		}
		case _hs_type_long_integer:
		{
			real left = (real)values[0].long_integer;
			real right = (real)values[1].long_integer;
			switch (function_index)
			{
			case _hs_function_greater:
				comparison = left > right;
				break;
			case _hs_function_less:
				comparison = left < right;
				break;
			case _hs_function_greater_or_equal:
				comparison = left >= right;
				break;
			case _hs_function_less_or_equal:
				comparison = left <= right;
				break;
			default:
				comparison = false;
				break;
			}
			break;
		}
		default:
		{
			real left = (real)values[0].short_integer;
			real right = (real)values[1].short_integer;
			switch (function_index)
			{
			case _hs_function_greater:
				comparison = left > right;
				break;
			case _hs_function_less:
				comparison = left < right;
				break;
			case _hs_function_greater_or_equal:
				comparison = left >= right;
				break;
			case _hs_function_less_or_equal:
				comparison = left <= right;
				break;
			default:
				comparison = false;
				break;
			}
			break;
		}
		}
		PORT_SET(result.bits, 0); // The original writes only the low byte. The port also clears the other three bytes.

		result.byte_value = comparison;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_greater_than_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_less_than_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_greater_or_equal_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_less_or_equal_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_numeric_comparison, g_hs_usage_two_numbers, 0, { 0 }
};

// Tests equality or inequality by comparing bits over the first operand's type size.
// This distinguishes positive and negative real zero. A type mismatch leaves the
// second slot untouched but the comparison still reads it.
// @retail 0x2084c0
void __stdcall hs_evaluate_compare_typed_values(short function_index, long thread_index, bool initialize)
{
	script_value result;
	s_hs_expression_node *expression = hs_expression_get(hs_thread_get(thread_index)->frame->expression_node_index);
	s_hs_expression_node *name = hs_expression_get(expression->value);
	s_hs_expression_node *argument = hs_expression_get(name->next_node_index);
	short types[k_hs_comparison_operands];
	types[0] = types[1] = argument->type;
	script_value *arguments = hs_evaluate_frame_collect_parameters(thread_index, k_hs_comparison_operands, types,
		initialize);
	if (arguments)
	{
		bool comparison = memcmp(arguments, arguments + 1, g_hs_type_size_table[types[0]]) == 0;
		if (function_index == _hs_function_not_equal)
			comparison = !comparison;
		PORT_SET(result.bits, 0); // the unused bytes too
		result.byte_value = comparison;
		hs_thread_return_value(thread_index, result.bits);
	}
}

extern s_hs_builtin_signature const g_hs_equality_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_compare_typed_values, g_hs_usage_two_expressions, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_inequality_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_compare_typed_values, g_hs_usage_two_expressions, 0, { 0 }
};

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Starts an AI command script and returns its thread index or NONE if the script is not a command
// script or the thread pool is full. A root expression that is a constant or global is evaluated at once.
// A call only gets its frame here. The AI runs it through hs_thread_run_if_due.
// @retail 0x209520
long hs_thread_start_command_script(short script_index)
{
	s_hs_script *script = hs_script_get(script_index);
	long thread_index = NONE;

	if (script->type == _hs_script_command)
	{
		thread_index = hs_thread_allocate(script_index, _hs_thread_kind_command_script);
		if (thread_index != NONE)
		{
			long *result = &hs_thread_get(thread_index)->result;
			// The barrier preserves the original's order of operations.
			_ReadWriteBarrier();
			hs_thread_evaluate_expression(thread_index, result, script->root_node_index);
		}
	}
	return thread_index;
}
#pragma function(_ReadWriteBarrier)

// Allocates a thread with an empty stack and returns its index or NONE if the pool is full.
// Only dormant scripts start asleep. Standalone expressions and global initializers use NONE as script_index.
// @retail 0x2097c0
long hs_thread_allocate(long script_index, byte type)
{
	long thread_index = record_pool_allocate(g_hs_threads);

	if (thread_index != NONE)
	{
		s_hs_thread *thread = hs_thread_get(thread_index);

		thread->frame = &thread->stack;
		thread->frame->next = NULL;
		thread->frame->size = 0;
		thread->frame->expression_node_index = NONE;
		thread->type = type;
		thread->script_index = script_index;
		thread->flags = 0;
		if (script_index != NONE && hs_script_get(script_index)->type == _hs_script_dormant)
		{
			thread->sleep_until = k_hs_thread_sleep_dormant;
		}
		else
		{
			thread->sleep_until = k_hs_run_immediately;
		}
	}
	return thread_index;
}

// Pushes an empty frame for a call onto the thread's stack, beyond the caller's header and local slots.
static inline void hs_thread_frame_push(long thread_index)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_frame *frame = thread->frame;
	// frame->data starts two bytes before the end of s_hs_frame, so the child frame
	// starts two bytes past the caller's last used slot.
	s_hs_frame *pushed = (s_hs_frame *)((byte *)frame + sizeof(s_hs_frame) + frame->size);

	pushed->next = frame;
	thread->frame = pushed;
	pushed->size = 0;
}

// Evaluates a constant or global immediately or pushes a new frame for a call.
// The result pointer must be nonnull. A call saves it in the caller's frame, so the destination
// must stay valid until the call returns. The call marks the thread so hs_thread_run initializes
// the new frame on its first visit.
// @retail 0x2099f0
void hs_thread_evaluate_expression(long thread_index, long *result, long expression_index)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_expression_node *expression = hs_expression_get(expression_index);
	__assume(result != NULL);

	if (hs_expression_get(expression_index)->flags & _hs_expression_node_flag_primitive)
	{
		if (expression->flags & _hs_expression_node_flag_global_reference)
		{
			word global_index = (word)expression->value;
			short type;

			if (global_index & k_hs_external_global_flag)
			{
				type = g_hs_builtin_global_lookup_table[global_index & k_hs_global_index_mask]->type;
			}
			else
			{
				type = g_scenario->globals[global_index & k_hs_global_index_mask].type;
			}
			*result = hs_cast_primitive_value(thread_index, type, expression->type, hs_global_get_value(global_index));
		}
		else
		{
			*result = hs_cast_primitive_value(thread_index, expression->constant_type, expression->type, expression->value);
		}
	}
	else
	{
		thread->frame->result = result;
		hs_thread_frame_push(thread_index);
		thread->flags |= (long)_hs_thread_flag_initialize;
		thread->frame->expression_node_index = expression_index;
	}
}

// Converts a constant or global from value_type to the expected type. A passthrough value has no
// type of its own. Object and object name targets keep the value unless a name must become an
// object index or NONE. Other conversions use the same cast table as hs_thread_return_value.
// Nothing here uses thread_index.
// @retail 0x20a290
long hs_cast_primitive_value(long thread_index, short value_type, short type, long value)
{
	if (value_type != type && value_type != _hs_type_passthrough)
	{
		if (type < _hs_type_object_name || type > _hs_type_scenery_name)
		{
			if (type >= _hs_type_object && type <= _hs_type_scenery)
			{
				if (value_type >= _hs_type_object_name && value_type <= _hs_type_scenery_name)
				{
					return object_from_scenario_name((short)value);
				}
			}
			else
			{
				return g_hs_type_cast_table[type * k_hs_type_count + value_type](value);
			}
		}
	}
	return value;
}

/* The thread that hs_thread_run is running, or NONE between runs. It is zero until the first map starts.
   The game only writes it. */
long g_hs_running_thread_index;
bool g_hs_scheduler_active;

/* Reserves one 32-bit slot in the current frame and returns its address.
   Evaluators read each slot as the type of the value they store there. Each visit reserves
   the same slots in the same order. Resetting the frame size leaves the values in place,
   so a parent can read a child's result when it resumes. */
static inline long *hs_frame_allocate_value(long thread_index)
{
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	long *value = (long *)(frame->data + frame->size);

	frame->size += sizeof(long);
	return value;
}

// Evaluates a condition and then one of two branches. Only the selected branch runs.
// The first visit asks for the condition. The second returns zero for a false condition with no else
// branch. Otherwise it asks for the selected branch, and the third returns that branch's value.
// @retail 0x207ef0
void __stdcall hs_evaluate_select_conditional_branch(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	script_value *condition = (script_value *)hs_frame_allocate_value(thread_index);
	long *branch = hs_frame_allocate_value(thread_index);
	long *value = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		condition->long_integer = 0;
		*branch = NONE;
		s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, &condition->long_integer, name->next_node_index);
	}
	else if (*branch == NONE)
	{
		if (condition->boolean)
		{
			s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
			s_hs_expression_node *name = hs_expression_get(expression->value);
			s_hs_expression_node *test = hs_expression_get(name->next_node_index);
			*branch = test->next_node_index;
		}
		else
		{
			s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
			s_hs_expression_node *name = hs_expression_get(expression->value);
			s_hs_expression_node *test = hs_expression_get(name->next_node_index);
			s_hs_expression_node *then_expression = hs_expression_get(test->next_node_index);
			*branch = then_expression->next_node_index;
			if (*branch == NONE)
			{
				hs_thread_return_value(thread_index, 0);
				return;
			}
		}
		hs_thread_evaluate_expression(thread_index, value, *branch);
	}
	else
		hs_thread_return_value(thread_index, *value);
}

extern s_hs_builtin_signature const g_hs_conditional_branch_signature =
{
	_hs_type_passthrough, k_hs_signature_with_usage, hs_evaluate_select_conditional_branch, g_hs_usage_if_branches, 0, { 0 }
};

// Evaluates the four arithmetic functions, minimum and maximum, on real numbers. The first operand becomes the
// running result, which then takes in each further operand from left to right.
// @retail 0x208310
void __stdcall hs_evaluate_combine_numeric_operands(short function_index, long thread_index, bool initialize)
{
	// The frame keeps the running result across nested calls.
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	s_hs_frame *frame = *frame_reference;
	short *count = (short *)(frame->data + frame->size);
	frame->size += sizeof(short);
	long *next = hs_frame_allocate_value(thread_index);
	real *result;
	real *value = (real *)hs_frame_allocate_value(thread_index);
	result = (real *)hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		*count = 0;
		s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		*next = name->next_node_index;
	}
	else
	{
		real operand = *value;
		if (*count == 0)
			*result = operand;
		else
		{
			switch (function_index)
			{
			case _hs_function_add:
				*result += operand;
				break;
			case _hs_function_subtract:
				*result -= operand;
				break;
			case _hs_function_multiply:
				*result *= operand;
				break;
			case _hs_function_divide:
				*result /= operand;
				break;
			case _hs_function_minimum:
				*result = *result > operand ? operand : *result;
				break;
			case _hs_function_maximum:
				*result = *result > operand ? *result : operand;
				break;
			}
		}
		(*count)++;
	}
	// Even a constant enters the calculation on the next visit.
	if (*next != NONE)
	{
		hs_thread_evaluate_expression(thread_index, (long *)value, *next);
		*next = hs_expression_get(*next)->next_node_index;
	}
	else
	{
		script_value returned;
		returned.real_value = *result;
		hs_thread_return_value(thread_index, returned.bits);
	}
}

extern s_hs_builtin_signature const g_hs_addition_signature =
{
	_hs_type_real, k_hs_signature_with_usage, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_subtraction_signature =
{
	_hs_type_real, k_hs_signature_with_usage, hs_evaluate_combine_numeric_operands, g_hs_usage_two_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_multiplication_signature =
{
	_hs_type_real, k_hs_signature_with_usage, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_division_signature =
{
	_hs_type_real, k_hs_signature_with_usage, hs_evaluate_combine_numeric_operands, g_hs_usage_two_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_minimum_signature =
{
	_hs_type_real, k_hs_signature_with_usage, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_maximum_signature =
{
	_hs_type_real, k_hs_signature_with_usage, hs_evaluate_combine_numeric_operands, g_hs_usage_numbers, 0, { 0 }
};

// Evaluates the logical functions AND and OR. AND stops at the first false operand, OR at the first true one.
// @retail 0x2081e0
void __stdcall hs_evaluate_and_or(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	long *next = hs_frame_allocate_value(thread_index);
	script_value *value = (script_value *)hs_frame_allocate_value(thread_index);
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	bool *result = (bool *)(frame->data + frame->size);
	frame->size++;
	bool conjunction = function_index == _hs_function_and;
	if (initialize)
	{
		s_hs_expression_node *expression = hs_expression_get(thread->frame->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		*next = name->next_node_index;
		*result = conjunction;
	}
	else
	{
		bool operand = value->boolean;
		if (conjunction)
			*result = *result && operand;
		else
			*result = *result || operand;
	}
	if (*next != NONE && *result == conjunction)
	{
		hs_thread_evaluate_expression(thread_index, &value->long_integer, *next);
		*next = hs_expression_get(*next)->next_node_index;
	}
	else
	{
		script_value returned;
		PORT_SET(returned.bits, 0); // the unused bytes too
		returned.byte_value = *result;
		hs_thread_return_value(thread_index, returned.bits);
	}
}

extern s_hs_builtin_signature const g_hs_logical_and_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_and_or, g_hs_usage_booleans, 0, { 0 }
};
extern s_hs_builtin_signature const g_hs_logical_or_signature =
{
	_hs_type_boolean, k_hs_signature_with_usage, hs_evaluate_and_or, g_hs_usage_booleans, 0, { 0 }
};

// Delays the named script's first thread in thirtieths of a second. Omission or NONE selects the caller.
// Finished threads and delays shorter than one rounded tick have no effect.
// Only the first delay imposed on another thread saves its old wake time or sleep state for hs_thread_wake.
// @retail 0x2087e0
void __stdcall hs_evaluate_delay_script_thread(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	script_value *delay = (script_value *)hs_frame_allocate_value(thread_index);
	script_value *script = (script_value *)hs_frame_allocate_value(thread_index);
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	short *state = (short *)(frame->data + frame->size);
	frame->size += sizeof(short);
	long target_thread_index = thread_index;
	// The first visit starts the delay expression.
	if (initialize)
	{
		s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, &delay->long_integer, name->next_node_index);
		*state = _hs_delay_read_script;
	}
	else
	{
		// A named target takes one more visit.
		if (*state == _hs_delay_read_script)
		{
			s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
			s_hs_expression_node *name = hs_expression_get(expression->value);
			s_hs_expression_node *argument = hs_expression_get(name->next_node_index);
			long script_expression = argument->next_node_index;
			*state = _hs_delay_apply;
			if (script_expression != NONE)
			{
				hs_thread_evaluate_expression(thread_index, &script->long_integer, script_expression);
				return;
			}
			script->long_integer = NONE;
		}
		// The original tests the step again here, although it is always past reading the script.
		if (*state != _hs_delay_read_script)
		{
			if (script->short_integer != NONE)
				target_thread_index = hs_thread_for_script(script->short_integer);
			long delay_value;
			if (target_thread_index != NONE && (delay_value = delay->short_integer) >= 0)
			{
				// The delay is rounded to whole ticks. hs_delay_ticks below holds the same conversion.
				real seconds = (real)delay_value * k_hs_seconds_per_delay_unit;
				long ticks = real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
				if (ticks > 0)
				{
					s_hs_thread *thread = hs_thread_get(target_thread_index);
					long until = g_game_time_globals->game_time + ticks;
					// A delay cannot restart a finished script.
					if (thread->sleep_until != k_hs_thread_finished)
					{
						if (target_thread_index != thread_index && !(thread->flags & _hs_thread_flag_sleep_overridden))
						{
							thread->flags |= (long)_hs_thread_flag_sleep_overridden;
							thread->saved_sleep_until = thread->sleep_until;
						}
						hs_thread_get(target_thread_index)->sleep_until = until;
					}
				}
			}
			hs_thread_return_value(thread_index, 0);
		}
	}
}

extern s_hs_builtin_signature const g_hs_script_delay_signature =
{
	_hs_type_void, k_hs_signature_with_usage, hs_evaluate_delay_script_thread, g_hs_usage_short_optional_script, 0, { 0 }
};

// Converts a script delay in thirtieths of a second to game ticks.
PRIVATE inline long hs_delay_ticks(long delay)
{
	real seconds = (real)delay * k_hs_seconds_per_delay_unit;

	return real_to_long(seconds * (real)g_game_time_globals->ticks_per_second);
}

// Polls a condition until it becomes true or the timeout expires. Times are in thirtieths of a second.
// The default is one second between tests with no timeout. During a running game each poll waits before
// checking even an immediate result or running a pending call. A timeout can skip the first test
// but cannot interrupt a call.
// @retail 0x2089b0
void __stdcall hs_evaluate_wait_for_condition(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	script_value *condition = (script_value *)hs_frame_allocate_value(thread_index);
	script_value *interval = (script_value *)hs_frame_allocate_value(thread_index);
	long *timeout = hs_frame_allocate_value(thread_index);
	long *start = hs_frame_allocate_value(thread_index);
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	short *state = (short *)(frame->data + frame->size);
	frame->size += sizeof(short);
	s_hs_expression_node *expression = hs_expression_get(thread->frame->expression_node_index);
	s_hs_expression_node *name = hs_expression_get(expression->value);
	s_hs_expression_node *test = hs_expression_get(name->next_node_index);
	long interval_node_index = test->next_node_index;
	if (initialize)
	{
		// The timeout starts before either optional argument is evaluated.
		condition->boolean = false;
		*start = g_game_time_globals->game_time;
		*state = _hs_wait_read_timeout;
		interval->short_integer = k_hs_default_poll_interval_in_thirtieths;
		*timeout = NONE;
		if (interval_node_index != NONE)
		{
			hs_thread_evaluate_expression(thread_index, &interval->long_integer, interval_node_index);
			return;
		}
	}
	if (*state == _hs_wait_read_timeout)
	{
		*state = _hs_wait_test_condition;
		if (interval_node_index != NONE)
		{
			long timeout_node_index = hs_expression_get(interval_node_index)->next_node_index;
			if (timeout_node_index != NONE)
			{
				hs_thread_evaluate_expression(thread_index, timeout, timeout_node_index);
				return;
			}
		}
	}
	else if (*state != _hs_wait_test_condition)
		return;
	long duration = NONE;
	if (*timeout != NONE)
		duration = hs_delay_ticks(*timeout);
	if (condition->boolean || (duration != NONE && g_game_time_globals->game_time >= *start + duration))
		hs_thread_return_value(thread_index, 0);
	else
	{
		expression = hs_expression_get(thread->frame->expression_node_index);
		name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, &condition->long_integer, name->next_node_index);

		// Set the next poll at least one tick ahead, then cap the wake time at the deadline.
		long ticks = hs_delay_ticks(interval->short_integer);
		thread->sleep_until = g_game_time_globals->game_time + (ticks < 1 ? 1 : ticks);
		if (duration != NONE)
			thread->sleep_until = *start + duration > thread->sleep_until ? thread->sleep_until : *start + duration;
	}
}

extern s_hs_builtin_signature const g_hs_condition_wait_signature =
{
	_hs_type_void, k_hs_signature_with_usage, hs_evaluate_wait_for_condition, g_hs_usage_boolean_optional_short, 0, { 0 }
};

// Evaluates its arguments in random order. Each choice starts at a random argument and wraps around
// to the first unused one.
// With 1 to 32 arguments, each runs once and the sequence returns the last result.
// Without arguments it returns whatever the result slot last held.
// @retail 0x207cf0
void __stdcall hs_evaluate_random_sequence(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *const *frame_reference = &hs_thread_get(thread_index)->frame;
	s_hs_frame *frame = *frame_reference;
	short size = frame->size;
	short *count = (short *)(frame->data + size);
	frame->size = size + sizeof(short);
	// The mask has one 32-bit slot. Beyond 32 arguments it overlaps the result slot.
	dword *used = (dword *)hs_frame_allocate_value(thread_index);
	long *result = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		long next = name->next_node_index;
		*count = 0;
		while (next != NONE)
		{
			next = hs_expression_get(next)->next_node_index;
			(*count)++;
		}
		memset(used, 0, ((*count + (int)k_hs_word_bit_mask) >> (int)k_hs_word_shift) * sizeof(dword));
	}
	short choice_count = *count;
	g_random_seeds->deterministic_seed = g_random_seeds->deterministic_seed * (int)k_random_multiplier +
		(int)k_random_increment;
	// The high half of the product starts the search. Even the final visit advances the seed.
	short first = (short)(((g_random_seeds->deterministic_seed >> (int)k_random_result_shift) * choice_count)
		>> (int)k_random_result_shift);
	short offset = 0;
	for (; offset < *count; offset++)
	{
		short selected = (first + offset) % *count;
		if (!(used[selected >> k_hs_word_shift] & (1 << (selected & k_hs_word_bit_mask))))
		{
			s_hs_expression_node *expression = hs_expression_get((*frame_reference)->expression_node_index);
			s_hs_expression_node *name = hs_expression_get(expression->value);
			long next = name->next_node_index;
			for (short i = 0; i < selected; i++)
				next = hs_expression_get(next)->next_node_index;
			hs_thread_evaluate_expression(thread_index, result, next);
			used[selected >> k_hs_word_shift] |= 1 << (selected & k_hs_word_bit_mask);
			break;
		}
	}
	if (offset == *count)
		hs_thread_return_value(thread_index, *result);
}

extern s_hs_builtin_signature const g_hs_random_sequence_signature =
{
	_hs_type_passthrough, k_hs_signature_with_usage, hs_evaluate_random_sequence, g_hs_usage_expressions, 0, { 0 }
};

// Evaluates its arguments in order and passes the last result to the calling script.
// Without arguments it gives the script zero.
// @retail 0x207c20
void __stdcall hs_evaluate_sequence(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	long *next = hs_frame_allocate_value(thread_index);
	long *result = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		s_hs_expression_node *expression = hs_expression_get(thread->frame->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		*next = name->next_node_index;
		*result = 0;
	}
	if (*next != NONE)
	{
		hs_thread_evaluate_expression(thread_index, result, *next);
		*next = hs_expression_get(*next)->next_node_index;
	}
	else
		hs_thread_return_value(thread_index, *result);
}

extern s_hs_builtin_signature const g_hs_sequence_signature =
{
	_hs_type_passthrough, k_hs_signature_with_usage, hs_evaluate_sequence, g_hs_usage_expressions, 0, { 0 }
};

// The object types that each script object type accepts: objects, units, vehicles, weapons, devices and
// scenery, in e_hs_type order. Only the unit filter has a function that uses its entry.
extern short const g_hs_object_filter_mask_table[k_hs_filter_count] =
{
	k_hs_filter_all_objects, k_object_unit_mask, k_object_vehicle_flag,
	k_object_weapon_flag, k_object_device_mask, k_object_scenery_flag
};

// Evaluates a conversion from any object to one kind of object. The object index passes through only if the
// object's type matches the mask of the function. A mismatch returns NONE.
// @retail 0x208f10
void __stdcall hs_evaluate_object_filter_by_type(short function_index, long thread_index, bool initialize)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_frame **frame_field = &thread->frame;
	s_hs_frame *frame = *frame_field;
	long *value = (long *)(frame->data + frame->size);
	frame->size += sizeof(long);
	if (initialize)
	{
		s_hs_expression_node *expression = hs_expression_get((*frame_field)->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, value, name->next_node_index);
	}
	else
	{
		long object_index = *value;
		if (object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			long type_mask = 1 << object->object_type;
			if (g_hs_object_filter_mask_table[(short)(function_index - k_hs_filter_function_base)] & type_mask)
				hs_thread_return_value(thread_index, object_index);
			else
				hs_thread_return_value(thread_index, NONE);
		}
		else
			hs_thread_return_value(thread_index, NONE);
	}
}

extern s_hs_builtin_signature const g_hs_unit_filter_signature =
{
	_hs_type_unit, k_hs_signature_with_usage, hs_evaluate_object_filter_by_type, g_hs_usage_object, 0, { 0 }
};

/* Runs a scenario script on the caller's thread. The call frame saves the root expression's
   value and returns it to the caller on the next visit. */
// @retail 0x209bf0
void hs_evaluate_thread_invoke_script(long thread_index, short script_index, bool initialize)
{
	s_hs_script *script = hs_script_get(script_index);
	long *value = hs_frame_allocate_value(thread_index);

	if (initialize)
	{
		hs_thread_evaluate_expression(thread_index, value, script->root_node_index);
	}
	else
	{
		hs_thread_return_value(thread_index, *value);
	}
}

/* Runs the top call until the thread finishes its root expression, sleeps or the scheduler stops.
   Only script and command script threads can safely enter with an empty stack. All other threads need a pending call.
   Nested calls push frames and returns pop them. Each pass resets the top frame's size but preserves its slots.
   Entry clears sleep_until, even a negative sleep state, so hs_scheduler_update and hs_thread_run_if_due first
   check whether the thread is due. The functions that start an expression enter directly.
   Outside a running game, future wake ticks do not stop the loop, but negative sleep states do.
   A finished runtime expression frees its thread. */
// @retail 0x209850
void hs_thread_run(long thread_index)
{
	s_hs_thread *thread = hs_thread_get(thread_index);
	s_hs_script *script = NULL;

	g_hs_running_thread_index = thread_index;
	// Only script and command script threads can start a new root call.
	if (thread->type == _hs_thread_kind_script || thread->type == _hs_thread_kind_command_script)
	{
		script = hs_script_get(thread->script_index);
	}
	thread->sleep_until = k_hs_run_immediately;
	if (thread->frame == &thread->stack)
	{
		thread->frame->size = 0;
		hs_thread_evaluate_expression(thread_index, hs_frame_allocate_value(thread_index), script->root_node_index);
	}
	while (thread->frame != &thread->stack && thread->sleep_until >= 0 &&
		(!g_current_game || !g_current_game->is_running || thread->sleep_until <= g_game_time_globals->game_time) &&
		g_hs_scheduler_active)
	{
		s_hs_frame *frame = thread->frame;
		s_hs_expression_node *expression = hs_expression_get(frame->expression_node_index);
		bool initialize = (thread->flags & _hs_thread_flag_initialize) != 0;

		frame->size = 0;
		thread->flags &= ~(long)_hs_thread_flag_initialize;
		if (!(expression->flags & _hs_expression_node_flag_script_call))
		{
			short function_index = expression->function_index;

			// Function 3, the conditional pairs, has no evaluator. The console jumps to address 0. The port returns zero.
			PORT_ONLY(if (!g_hs_functions_table[function_index]->evaluate) { hs_thread_return_value(thread_index, 0); continue; })
			g_hs_functions_table[function_index]->evaluate(function_index, thread_index, initialize);
		}
		else
		{
			hs_evaluate_thread_invoke_script(thread_index, expression->script_index, initialize);
		}
	}
	if (thread->frame == &thread->stack)
	{
		if (thread->type == _hs_thread_kind_script)
		{
			// Continuous scripts start at the root again on their next turn.
			if (script->type == _hs_script_startup || script->type == _hs_script_dormant)
			{
				thread->sleep_until = k_hs_thread_finished;
				g_hs_running_thread_index = NONE;
				return;
			}
		}
		else if (thread->type == _hs_thread_kind_command_script)
		{
			thread->sleep_until = k_hs_thread_finished;
			g_hs_running_thread_index = NONE;
			return;
		}
		else if (thread->type == _hs_thread_kind_runtime_evaluate)
		{
			record_pool_release(g_hs_threads, thread_index);
		}
	}
	g_hs_running_thread_index = NONE;
}

// Evaluates an expression on a temporary thread and returns its value.
// Returns NONE if evaluation cannot start or zero if the expression sleeps before returning a value.
// Releases the thread without waiting for it to wake.
// @retail 0x209490
long hs_evaluate_expression_immediately(long expression_index)
{
	// The pointer keeps the expression index on the stack to match the original's code.
	long const *expression_reference = &expression_index;
	long result = NONE;
	if (g_hs_scheduler_active && *expression_reference != NONE)
	{
		long thread_index = hs_thread_allocate(NONE, _hs_thread_kind_expression_evaluate);
		if (thread_index != NONE)
		{
			s_hs_thread *thread = hs_thread_get(thread_index);
			long *value = &thread->result;
			hs_thread_evaluate_expression(thread_index, value, *expression_reference);
			if (thread->flags & _hs_thread_flag_initialize)
				hs_thread_run(thread_index);
			result = *value;
			record_pool_release(g_hs_threads, thread_index);
		}
	}
	return result;
}

// Evaluates an assignment to a global. The expression writes directly into the global's slot.
// For an object list, assignment drops the old reference before evaluation and counts the new one
// afterward. The result is the value read back from the global after the write.
// @retail 0x208070
void __stdcall hs_evaluate_set_variable_from_expression(short function_index, long thread_index, bool initialize)
{
	s_hs_frame *frame = hs_thread_get(thread_index)->frame;
	s_hs_expression_node *expression = hs_expression_get(frame->expression_node_index);
	s_hs_expression_node *name = hs_expression_get(expression->value);
	long variable_index = name->next_node_index;
	s_hs_expression_node *nodes = (s_hs_expression_node *)g_hs_expression_nodes->data;
	// The frame reserves a value slot that nothing here uses. The result goes to the global's own slot.
	frame->size += (long)sizeof(long);
	s_hs_expression_node *variable = &nodes[variable_index & k_record_pool_index_mask];
	long *global_index = &variable->value;
	word initial_index = (word)*global_index;
	short type = (initial_index & k_hs_external_global_flag) ?
		g_hs_builtin_global_lookup_table[initial_index & k_hs_global_index_mask]->type :
		g_scenario->globals[initial_index & k_hs_global_index_mask].type;
	if (initialize)
	{
		if (type == _hs_type_object_list)
		{
			long list_index = hs_global_get_value(*global_index);
			if (list_index != NONE)
			{
				s_script_object_list *list =
					&((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask];
				list->reference_count--;
			}
		}
		long index = variable->value;
		long slot = HS_GLOBAL_SLOT(index);
		long *value = &((s_hs_global_value *)g_hs_global_values->data)[slot].value.long_integer;
		// The extra reference preserves the original's code.
		long *const &destination = value;
		hs_thread_evaluate_expression(thread_index, destination, hs_expression_get(variable_index)->next_node_index);
	}
	else
	{
		hs_global_commit_value(*global_index);
		if (type == _hs_type_object_list)
		{
			long list_index = hs_global_get_value(*global_index);
			if (list_index != NONE)
			{
				s_script_object_list *list =
					&((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask];
				list->reference_count++;
			}
		}
		short index = *global_index;
		hs_global_refresh_external(index);
		long index_long = index;
		long slot = HS_GLOBAL_SLOT(index_long);
		hs_thread_return_value(thread_index, ((s_hs_global_value *)g_hs_global_values->data)[slot].value.bits);
	}
}

extern s_hs_builtin_signature const g_hs_assignment_signature =
{
	_hs_type_passthrough, k_hs_signature_with_usage, hs_evaluate_set_variable_from_expression, g_hs_usage_variable_expression, 0, { 0 }
};

extern long g_loaded_scenario_datum; /* NONE means no scenario is loaded. */

// Starts the map's script scheduler. It stays empty without a scenario or on a distributed client,
// a machine that leaves the scripts to the host. Otherwise one thread evaluates the scenario's globals
// in order. Startup, dormant and continuous scripts then get threads in scenario order until the pool fills.
// @retail 0x2090a0
void hs_scheduler_map_begin(void)
{
	g_hs_threads->valid = true;
	record_pool_release_all(g_hs_threads);
	g_hs_scheduler_active = true;
	g_hs_running_thread_index = NONE;
	if (g_loaded_scenario_datum != NONE && g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_loaded_scenario *scenario = g_scenario;
		long thread_index = hs_thread_allocate(NONE, _hs_thread_kind_global_initialize);
		s_hs_thread *thread = hs_thread_get(thread_index);
		for (long i = 0; i < scenario->global_count; i++)
		{
			s_hs_global *global = &g_scenario->globals[i];
			long slot = HS_GLOBAL_SLOT(i);
			long value_index = record_pool_allocate_at_index(g_hs_global_values, slot);
			s_hs_global_value *value =
				&((s_hs_global_value *)g_hs_global_values->data)[value_index & k_record_pool_index_mask];
			thread->script_index = NONE;
			thread->frame->size = 0;
			long *result = &value->value.long_integer;
			// The extra reference preserves the original's code.
			long *const &destination = result;
			hs_thread_evaluate_expression(thread_index, destination, global->initial_value_node_index);
			if (thread->flags & _hs_thread_flag_initialize)
			{
				// The initializer is a call that has yet to run. If an earlier initializer went to sleep during a
				// call, the flag can also be left over from it. Only this path counts the reference to an object list.
				hs_thread_run(thread_index);
				s_record_pool *values = g_hs_global_values;
				if (global->type == _hs_type_object_list)
				{
					hs_global_refresh_external((short)i);
					long index = (short)i;
					long value_slot = HS_GLOBAL_SLOT(index);
					long list_index = ((s_hs_global_value *)values->data)[value_slot].value.bits;
					if (list_index != NONE)
					{
						s_script_object_list *list =
							&((s_script_object_list *)g_object_list_headers->data)[list_index & k_record_pool_index_mask];
						list->reference_count++;
					}
				}
			}
			hs_global_commit_value((short)i);
		}
		record_pool_release(g_hs_threads, thread_index);

		// Command scripts wait for the AI to create their threads.
		for (long i = 0; i < scenario->script_count; i++)
		{
			s_hs_script const *script = &scenario->scripts[i];
			if (script->type == _hs_script_startup || script->type == _hs_script_dormant || script->type == _hs_script_continuous)
				hs_thread_allocate(i, _hs_thread_kind_script);
		}
	}
}

// Starts a thread to evaluate an expression and returns the value of a constant or global.
// Returns NONE on failure or for a call, even if the call finishes on its first run. An active scheduler
// can resume an unfinished call when due. A finished call frees its thread.
// If this function starts the scheduler, it also stops it before returning. Only verbose expressions format values.
// A constant or global skips hs_thread_run and leaves the thread allocated with an empty stack. If the
// scheduler later runs that thread, hs_thread_run tries to read a script's root expression through a null pointer.
// @retail 0x2093d0
long __stdcall hs_start_expression_thread(long expression_index, bool verbose)
{
	long result = NONE;
	if (expression_index != NONE)
	{
		bool initialized = false;
		if (!g_hs_scheduler_active)
		{
			hs_scheduler_map_begin();
			initialized = true;
		}
		if (g_hs_scheduler_active)
		{
			long thread_index = hs_thread_allocate(NONE, _hs_thread_kind_runtime_evaluate);
			if (thread_index != NONE)
			{
				s_hs_thread *thread = hs_thread_get(thread_index);
				if (verbose)
					thread->flags |= (long)_hs_thread_flag_verbose;
				else
					thread->flags &= ~(long)_hs_thread_flag_verbose;
				hs_thread_evaluate_expression(thread_index, &thread->result, expression_index);
				if (thread->flags & _hs_thread_flag_initialize)
					hs_thread_run(thread_index);
				else
					result = thread->result;
			}
		}
		if (initialized)
			hs_scheduler_map_end();
	}
	return result;
}

typedef void (__stdcall *t_script_value_formatter)(long, long, char *, long);

// The function that writes a value of each script type as text, in e_hs_type order.
// Verbose evaluation skips formatting for a type with a null entry.
extern t_script_value_formatter const g_hs_value_formatters_table[k_hs_type_count] =
{
	0, 0, 0, 0, 0,
	(t_script_value_formatter)hs_boolean_format,
	(t_script_value_formatter)hs_real_format,
	(t_script_value_formatter)hs_short_integer_format,
	(t_script_value_formatter)hs_long_integer_format,
	(t_script_value_formatter)hs_string_format,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0,
	(t_script_value_formatter)hs_enum_format,
	(t_script_value_formatter)hs_enum_format,
	(t_script_value_formatter)hs_enum_format,
	(t_script_value_formatter)hs_enum_format,
	(t_script_value_formatter)hs_enum_format,
	(t_script_value_formatter)hs_enum_format,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

// Evaluates the argument of a verbose expression and passes zero to the calling script. The argument
// runs even when verbose output is off. A verbose thread formats a supported value in a local buffer
// and discards the text.
// @retail 0x208e10
void __stdcall hs_evaluate_verbose_expression(short function_index, long thread_index, bool initialize)
{
	// This call passes the type as a short through a table shared by several formatter signatures.
	typedef void (__stdcall *t_local_formatter)(short, long, char *, long);
	char buffer[k_hs_verbose_buffer_size];
	s_hs_thread *thread = hs_thread_get(thread_index);
	long *value = hs_frame_allocate_value(thread_index);
	if (initialize)
	{
		s_hs_expression_node *expression = hs_expression_get(thread->frame->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		hs_thread_evaluate_expression(thread_index, value, name->next_node_index);
	}
	else
	{
		s_hs_expression_node *expression = hs_expression_get(thread->frame->expression_node_index);
		s_hs_expression_node *name = hs_expression_get(expression->value);
		s_hs_expression_node *argument = hs_expression_get(name->next_node_index);
		if ((thread->flags & _hs_thread_flag_verbose) && g_hs_value_formatters_table[argument->type])
			((t_local_formatter)g_hs_value_formatters_table[argument->type])(argument->type, *value, buffer, sizeof(buffer));
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_verbose_expression_signature =
{
	_hs_type_void, k_hs_signature_with_usage, hs_evaluate_verbose_expression, g_hs_usage_expression, 0, { 0 }
};

// Removes a deleted object from script globals if hs_global_commit_value marked it.
// Direct references become NONE. Each list drops its first match. A count of zero after
// removal frees the list and sets the global to NONE. The test for a global that holds no list
// comes only after the removal, which for NONE reads slot 65535, beyond the pool.
// @retail 0x2095e0
void __stdcall hs_on_object_deleted(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	if ((bool)((object->object_flags >> _hs_object_referenced_bit) & 1))
	{
		struct
		{
			s_hs_global_value *value;
			s_record_pool_iterator iterator;
		} globals;
		globals.iterator.data = g_hs_global_values;
		globals.iterator.index = NONE;
		while ((globals.value = (s_hs_global_value *)data_iterator_next_inlined(&globals.iterator)) != NULL)
		{
			// The pool slot gives the global index and its external bit.
			bool external = (short)globals.iterator.datum_index < k_hs_engine_global_count;
			long index = globals.iterator.datum_index;
			if (!external)
				index -= k_hs_engine_global_count;
			short global_index = (index & k_hs_global_index_mask) | (external ? k_hs_external_global_flag : 0);
			// The scenario branch reads g_scenario->globals[global_index & k_hs_global_index_mask].type.
			// Byte addressing keeps the scenario type load at two bytes to match the original's code.
			short type = (global_index & k_hs_external_global_flag) ?
				g_hs_builtin_global_lookup_table[global_index & k_hs_global_index_mask]->type :
				*(short *)(g_scenario->global_data + (global_index & k_hs_global_index_mask) * (long)sizeof(s_hs_global) +
					(long)offsetof(s_hs_global, type));
			if (type >= _hs_type_object && type <= _hs_type_scenery)
			{
				hs_global_refresh_external(global_index);
				long index_long = global_index;
				long slot = HS_GLOBAL_SLOT(index_long);
				if (((s_hs_global_value *)globals.iterator.data->data)[slot].value.bits == (dword)object_index)
				{
					globals.value->value.bits = NONE;
					hs_global_commit_value(global_index);
				}
			}
			else if (type == _hs_type_object_list)
			{
				hs_global_refresh_external(global_index);
				long index_long = global_index;
				long slot = HS_GLOBAL_SLOT(index_long);
				long list_index = ((s_hs_global_value *)globals.iterator.data->data)[slot].value.bits;
				if (object_list_erase_reference(list_index, object_index))
				{
					if (list_index != NONE)
					{
						// The two reads below are list->count and list->first_reference_index on s_script_object_list.
						// The list address uses byte arithmetic to match the original's code.
						byte *list = g_object_list_headers->data +
							(list_index & k_record_pool_index_mask) * (long)sizeof(s_script_object_list);

						// A failed prepend still raises the count, so even an empty list can stay in use.
						if (*(short *)(list + (long)offsetof(s_script_object_list, count)) != 0)
							continue;
						reference_list_free(g_object_list_references,
							*(long *)(list + (long)offsetof(s_script_object_list, first_reference_index)));
						record_pool_release(g_object_list_headers, list_index);
					}
					globals.value->value.bits = NONE;
					hs_global_commit_value(global_index);
				}
			}
		}
	}
}

/* Signatures for g_hs_functions_table in hs_evaluation.cpp. A number in a name is the function's index in that
   table. Functions that discard inputs evaluate arguments for side effects until the first type mismatch.
   No-operation functions skip all arguments. */
void __stdcall hs_definition_predict_resources(short function_index, long thread_index, bool initialize);
extern s_hs_builtin_signature const g_hs_conditional_pairs_signature =
{
	_hs_type_passthrough, k_hs_signature_with_usage, NULL, g_hs_usage_cond_clauses, 0
};
extern s_hs_builtin_signature const g_hs_discard_object_integer_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 2, { _hs_type_object, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_preload_definition_alias_signature = { _hs_type_void, 0, hs_definition_predict_resources, NULL, 1, { _hs_type_object_definition } };
extern s_hs_builtin_signature const g_hs_no_operation_116_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_120_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_121_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_122_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_130_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_131_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_132_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_133_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_134_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_135_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_147_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_148_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_149_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_150_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_boolean, _hs_type_boolean, _hs_type_boolean, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_151_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_152_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_153_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_154_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_string, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_155_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_156_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_string, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_157_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_158_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_real, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_159_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_160_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_real, _hs_type_string, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_161_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_162_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_163_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_164_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_165_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_166_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_167_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_168_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_169_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_170_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_171_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_172_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_173_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_174_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_175_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_176_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_177_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_178_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_179_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_180_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_181_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_182_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_183_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_191_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_246_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string_id } };
extern s_hs_builtin_signature const g_hs_no_operation_270_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_271_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_272_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_273_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_274_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_275_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_276_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_277_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_282_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_283_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_discard_inputs_300_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_ai } };
extern s_hs_builtin_signature const g_hs_no_operation_301_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_inputs_319_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 2, { _hs_type_ai, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_320_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_inputs_323_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 2, { _hs_type_ai, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_338_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_357_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_457_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_object } };
extern s_hs_builtin_signature const g_hs_no_operation_458_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_463_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_464_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_465_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_466_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_467_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_506_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_507_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_511_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_512_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_513_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_514_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_short_integer, _hs_type_long_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_515_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_short_integer, _hs_type_long_integer, _hs_type_short_integer, _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_516_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_517_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_518_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_519_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_520_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_521_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_522_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_523_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_524_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_525_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_game_difficulty } };
extern s_hs_builtin_signature const g_hs_no_operation_526_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_527_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_528_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_529_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_531_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_532_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_533_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_534_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_535_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_536_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_537_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_538_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_539_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_540_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_541_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_542_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_543_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_544_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_545_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_546_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_547_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_548_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_549_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_550_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_551_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string_id } };
extern s_hs_builtin_signature const g_hs_no_operation_564_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_565_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_572_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_573_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_574_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_575_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_578_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_inputs_579_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_580_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_581_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_582_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_583_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_584_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_594_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 8, { _hs_type_string, _hs_type_string, _hs_type_long_integer, _hs_type_long_integer, _hs_type_long_integer, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_611_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_612_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_613_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_614_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_618_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_644_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_645_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_646_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_647_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_648_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_649_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_650_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_656_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_657_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_658_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_659_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_660_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_661_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_662_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_663_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_673_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_674_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_675_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_676_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_677_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_678_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_679_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_680_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_681_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_682_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_683_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_684_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_685_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_long_integer, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_686_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_687_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_688_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_689_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_690_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_691_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_692_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 6, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_693_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_694_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_695_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_696_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_697_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_698_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_699_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_700_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_701_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_702_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_703_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_discard_three_reals_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_720_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 6, { _hs_type_string, _hs_type_short_integer, _hs_type_short_integer, _hs_type_boolean, _hs_type_boolean, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_721_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_discard_long_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_724_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_725_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_728_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_730_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_731_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_732_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_733_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_734_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_735_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_736_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_737_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_738_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_739_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_740_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_741_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_742_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_743_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_744_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_745_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_746_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_747_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_748_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_short_integer, _hs_type_string, _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_749_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_754_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_755_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_756_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_757_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_758_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_759_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_760_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_761_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_762_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_763_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_764_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_765_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_766_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_767_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_768_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_769_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_770_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_771_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_772_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_773_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_774_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_network_event } };
extern s_hs_builtin_signature const g_hs_no_operation_775_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_network_event } };
extern s_hs_builtin_signature const g_hs_no_operation_776_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_777_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_778_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_discard_real_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_783_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_real } };
extern s_hs_builtin_signature const g_hs_no_operation_784_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_785_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_786_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_787_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_788_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_789_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_790_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_791_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_792_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_793_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_794_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_795_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_796_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_797_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_798_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_799_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_800_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_801_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_802_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_803_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_804_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_805_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_806_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_807_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_808_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 5, { _hs_type_long_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_809_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 6, { _hs_type_long_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_short_integer, _hs_type_long_integer, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_810_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_811_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_812_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_813_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_814_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_815_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_816_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_817_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_818_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_819_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_820_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_821_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_822_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_823_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_824_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_825_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_826_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_827_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_828_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_829_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_830_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_831_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_832_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_string, _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_833_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_834_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_835_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_837_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_838_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_839_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_840_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_841_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_842_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_843_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_long_integer, _hs_type_long_integer, _hs_type_boolean } };
extern s_hs_builtin_signature const g_hs_no_operation_844_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_845_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 4, { _hs_type_long_integer, _hs_type_long_integer, _hs_type_long_integer, _hs_type_long_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_846_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_868_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_string } };
extern s_hs_builtin_signature const g_hs_no_operation_872_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };
extern s_hs_builtin_signature const g_hs_no_operation_903_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_904_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_905_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_no_operation_909_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };

/* The last function in the table stores just its three parameter types, keeping its
   definition at 20 bytes with the same field offsets as the other signatures. */
struct s_hs_three_parameter_function
{
	short return_type;
	word flags;
	hs_evaluate_proc evaluate;
	void const *usage_string;
	short parameter_count;
	short parameter_types[3];
};
CHECK_LAYOUT(sizeof(s_hs_three_parameter_function) == 20 &&
	 offsetof(s_hs_three_parameter_function, parameter_types) == offsetof(s_hs_builtin_signature, parameter_types));

extern s_hs_three_parameter_function const g_hs_no_operation_910_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 3, { _hs_type_long_integer, _hs_type_long_integer, _hs_type_string } };
