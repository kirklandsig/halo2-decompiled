/* Routines that replace the approximate reciprocal instructions in the
   game's x86 assembly blocks. The macros in msvc.h that begin with PORT_RSQRT
   and PORT_RCP call them. With HALO2_PORT_RECIPROCAL=table a routine takes the
   result from the tables in reciprocal.h, which is the same on every PC.
   Otherwise it executes the instruction directly. On x86 the vector
   calls in xmmintrin.h use the same setting. On other processors they
   always use the table. Start at PORT_RECIPROCAL_ROUTINE.
   Part of msvc_runtime.c. */
int port_reciprocal_by_table;

__attribute__((constructor)) static void port_reciprocal_start(void)
{
	const char *wanted = getenv("HALO2_PORT_RECIPROCAL");

	port_reciprocal_by_table = wanted && !strcmp(wanted, "table");
}

/* The x86 routines, and the C function that gives them the tables' results. */
#if defined(__i386__)
#include "../reciprocal.h"

/* In the FXSAVE image the XMM registers start at byte 160. */
enum { port_xmm_offset = 160, port_xmm_lanes = 4 };

/* The assembler needs the same instruction numbers as the C switch. */
#define PORT_FORM_RSQRTPS_XMM0 0
#define PORT_FORM_RSQRTSS_XMM0 1
#define PORT_FORM_RSQRTSS_MEMORY 2
#define PORT_FORM_RCPSS_XMM1 3
#define PORT_FORM_RCPSS_MEMORY 4

/* Emulates a reciprocal or reciprocal square root instruction with the tables and writes the result
   into the saved XMM registers.
   Memory forms take the float bits from operand, register forms from xmm0. */
void port_reciprocal_block(unsigned char *state, int instruction, unsigned operand)
{
	float *xmm0 = (float *)(state + port_xmm_offset);
	float *xmm1 = xmm0 + port_xmm_lanes;
	int lane;

	switch (instruction)
	{
	case PORT_FORM_RSQRTPS_XMM0:
		for (lane = 0; lane < port_xmm_lanes; lane++)
			xmm0[lane] = port_reciprocal_root(xmm0[lane]);
		break;
	case PORT_FORM_RSQRTSS_XMM0:
		xmm0[0] = port_reciprocal_root(xmm0[0]);
		break;
	case PORT_FORM_RSQRTSS_MEMORY:
		xmm0[0] = port_reciprocal_root(port_reciprocal_real(operand));
		break;
	case PORT_FORM_RCPSS_XMM1:
		xmm1[0] = port_reciprocal(xmm0[0]);
		break;
	case PORT_FORM_RCPSS_MEMORY:
		xmm0[0] = port_reciprocal(port_reciprocal_real(operand));
		break;
	}
}

#define PORT_FXSAVE_BYTES 512
#define PORT_STACK_ALIGNMENT 16
#define PORT_TEXT_(x) #x
#define PORT_TEXT(x) PORT_TEXT_(x)
#define PORT_NAME(name) PORT_TEXT(__USER_LABEL_PREFIX__) #name
/* Define a replacement routine for one x86 instruction.
   The routine must preserve the flags and all registers except the result.
   jecxz tests the setting without changing flags.
   The direct path runs the instruction in the second argument.
   The table path passes the third argument to port_reciprocal_block
   to select the operation. It calls C with an empty x87 stack and
   a 16-byte aligned stack, then restores the edited state.
   The fourth argument gives the number of argument bytes to pop
   on return. A pushed operand lies at 4(%esp) on entry and
   40(%ebp) after pushfl and pushal. */
#define PORT_RECIPROCAL_ROUTINE(name, instruction, instruction_number, argument_bytes) \
	__asm__( \
		".text\n" \
		".globl " PORT_NAME(name) "\n" \
		PORT_NAME(name) ":\n" \
		"\tpushl %ecx\n" \
		"\tmovl " PORT_NAME(port_reciprocal_by_table) ", %ecx\n" \
		"\tjecxz 2f\n" \
		"\tpopl %ecx\n" \
		"\tpushfl\n" \
		"\tpushal\n" \
		"\tmovl %esp, %ebp\n" \
		"\tsubl $" PORT_TEXT(PORT_FXSAVE_BYTES + PORT_STACK_ALIGNMENT) ", %esp\n" \
		"\tandl $-" PORT_TEXT(PORT_STACK_ALIGNMENT) ", %esp\n" \
		"\tfxsave (%esp)\n" \
		"\tfninit\n" \
		"\tmovl %esp, %eax\n" \
		"\tsubl $4, %esp\n" \
		"\tpushl 40(%ebp)\n" \
		"\tpushl $" PORT_TEXT(instruction_number) "\n" \
		"\tpushl %eax\n" \
		"\tcld\n" \
		"\tcall " PORT_NAME(port_reciprocal_block) "\n" \
		"\taddl $16, %esp\n" \
		"\tfxrstor (%esp)\n" \
		"\tmovl %ebp, %esp\n" \
		"\tpopal\n" \
		"\tpopfl\n" \
		"\tret $" #argument_bytes "\n" \
		"2:\tpopl %ecx\n" \
		"\t" instruction "\n" \
		"\tret $" #argument_bytes "\n")
PORT_RECIPROCAL_ROUTINE(port_rsqrtps_xmm0, "rsqrtps %xmm0, %xmm0", PORT_FORM_RSQRTPS_XMM0, 0);
PORT_RECIPROCAL_ROUTINE(port_rsqrtss_xmm0, "rsqrtss %xmm0, %xmm0", PORT_FORM_RSQRTSS_XMM0, 0);
PORT_RECIPROCAL_ROUTINE(port_rsqrtss_xmm0_from, "rsqrtss 4(%esp), %xmm0", PORT_FORM_RSQRTSS_MEMORY, 4);
PORT_RECIPROCAL_ROUTINE(port_rcpss_xmm1_xmm0, "rcpss %xmm0, %xmm1", PORT_FORM_RCPSS_XMM1, 0);
PORT_RECIPROCAL_ROUTINE(port_rcpss_xmm0_from, "rcpss 4(%esp), %xmm0", PORT_FORM_RCPSS_MEMORY, 4);
#endif
