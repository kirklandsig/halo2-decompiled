/* Replace reciprocal instructions in x86 assembly blocks. With
   HALO2_PORT_RECIPROCAL=table patch the saved result register from
   the table. Otherwise execute the instruction directly. */
int port_reciprocal_by_table;

__attribute__((constructor)) static void port_reciprocal_start(void)
{
	const char *wanted = getenv("HALO2_PORT_RECIPROCAL");

	port_reciprocal_by_table = wanted && !strcmp(wanted, "table");
}

/* The replacement must preserve all other registers and flags.
   jecxz tests the setting without changing flags. */
#if defined(__i386__)
#include "../reciprocal.h"

/* In the FXSAVE image the XMM registers start at byte 160. */
enum { port_xmm_offset = 160, port_xmm_lanes = 4 };
/* Emulates a reciprocal or reciprocal square root instruction with the tables and writes the result
   into the saved XMM registers. The instruction argument selects the instruction.
   Memory forms take the float bits from operand, register forms from xmm0. */
void port_reciprocal_block(unsigned char *state, int instruction, unsigned operand)
{
	float *xmm0 = (float *)(state + port_xmm_offset);
	float *xmm1 = xmm0 + port_xmm_lanes;
	int lane;

	switch (instruction)
	{
	case 0:
		for (lane = 0; lane < port_xmm_lanes; lane++)
			xmm0[lane] = port_reciprocal_root(xmm0[lane]);
		break;
	case 1:
		xmm0[0] = port_reciprocal_root(xmm0[0]);
		break;
	case 2:
		xmm0[0] = port_reciprocal_root(port_reciprocal_real(operand));
		break;
	case 3:
		xmm1[0] = port_reciprocal(xmm0[0]);
		break;
	case 4:
		xmm0[0] = port_reciprocal(port_reciprocal_real(operand));
		break;
	}
}

#define PORT_TEXT_(x) #x
#define PORT_TEXT(x) PORT_TEXT_(x)
#define PORT_NAME(name) PORT_TEXT(__USER_LABEL_PREFIX__) #name
/* Define a replacement routine for one x86 instruction.
   The direct path runs instruction. On the table path, which selects
   the operation in port_reciprocal_block. The routine calls C with
   an empty x87 stack and a 16-byte aligned stack, then restores the
   edited state. from is the number of argument bytes to pop on return.
   A pushed operand lies at 4(%esp) on entry and 40(%ebp) after
   pushfl and pushal. */
#define PORT_RECIPROCAL_ROUTINE(name, instruction, which, from) \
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
		"\tsubl $528, %esp\n" \
		"\tandl $-16, %esp\n" \
		"\tfxsave (%esp)\n" \
		"\tfninit\n" \
		"\tmovl %esp, %eax\n" \
		"\tsubl $4, %esp\n" \
		"\tpushl 40(%ebp)\n" \
		"\tpushl $" #which "\n" \
		"\tpushl %eax\n" \
		"\tcld\n" \
		"\tcall " PORT_NAME(port_reciprocal_block) "\n" \
		"\taddl $16, %esp\n" \
		"\tfxrstor (%esp)\n" \
		"\tmovl %ebp, %esp\n" \
		"\tpopal\n" \
		"\tpopfl\n" \
		"\tret $" #from "\n" \
		"2:\tpopl %ecx\n" \
		"\t" instruction "\n" \
		"\tret $" #from "\n")
PORT_RECIPROCAL_ROUTINE(port_rsqrtps_xmm0, "rsqrtps %xmm0, %xmm0", 0, 0);
PORT_RECIPROCAL_ROUTINE(port_rsqrtss_xmm0, "rsqrtss %xmm0, %xmm0", 1, 0);
PORT_RECIPROCAL_ROUTINE(port_rsqrtss_xmm0_from, "rsqrtss 4(%esp), %xmm0", 2, 4);
PORT_RECIPROCAL_ROUTINE(port_rcpss_xmm1_xmm0, "rcpss %xmm0, %xmm1", 3, 0);
PORT_RECIPROCAL_ROUTINE(port_rcpss_xmm0_from, "rcpss 4(%esp), %xmm0", 4, 4);
#endif
