# The start of stand-ins.s, which port/linker/missing_code.py writes for each program: what a stand-in for a missing function
# does, and the handler that reports a fault. It fills in the names between at signs and adds a stand-in a function.
#
# A stand-in prints the function's name, its group and the caller's address on the standard error and ends the program. The
# handler prints the faulting instruction's address, the address it touched, the processor's error code and trap number, the
# registers, the stack's top words and the callers. Both talk to the system's kernel directly (int 0x80; system calls 4,
# output to a file descriptor, 174, a signal's action, 252, end the process), so they name no library function and work
# before the C library is ready.
	.text
	.p2align 4
# %eax: a value, %edi: where the last of its eight hex digits goes
port_link_hex8:
	movl	$8, %ecx
1:	movl	%eax, %edx
	andl	$15, %edx
	movb	port_link_digits(%edx), %dl
	movb	%dl, (%edi)
	decl	%edi
	shrl	$4, %eax
	decl	%ecx
	jnz	1b
	ret
# a missing function was called: %ecx the message, %edx its length, (%esp) the caller
port_link_stop:
	movl	$4, %eax
	movl	$2, %ebx
	int	$0x80
	movl	(%esp), %eax
	movl	$port_link_from_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_from, %ecx
	movl	$port_link_from_end - port_link_from, %edx
	int	$0x80
	jmp	port_link_end
# a missing function's first call, in a run that goes through: %ecx the
# message, %edx its length, 12(%esp) after the two saves the caller
port_link_note:
	pushl	%ebx
	pushl	%edi
	movl	$4, %eax
	movl	$2, %ebx
	int	$0x80
	movl	12(%esp), %eax
	movl	$port_link_from_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_from, %ecx
	movl	$port_link_from_end - port_link_from, %edx
	int	$0x80
	popl	%edi
	popl	%ebx
	ret
# a fault: (signal, its information, the interrupted context), a C call;
# the time limit's signal caught by another thread goes on to the main one
port_link_fault:
	cmpl	$@TIMESIG@, 4(%esp)
	jne	port_link_fault_report
	pushl	%ebx
	movl	$224, %eax
	int	$0x80
	movl	%eax, %ecx
	movl	$20, %eax
	int	$0x80
	cmpl	%eax, %ecx
	je	1f
	movl	%eax, %ebx
	movl	%eax, %ecx
	movl	$@TIMESIG@, %edx
	movl	$270, %eax
	int	$0x80
	popl	%ebx
	ret
1:	popl	%ebx
port_link_fault_report:
	movl	4(%esp), %eax
	movl	$port_link_sig_n + 7, %edi
	call	port_link_hex8
	movl	12(%esp), %eax
	movl	76(%eax), %eax
	movl	$port_link_sig_ip + 7, %edi
	call	port_link_hex8
	movl	8(%esp), %eax
	movl	12(%eax), %eax
	movl	$port_link_sig_addr + 7, %edi
	call	port_link_hex8
# the processor's error code and trap number from the interrupted context
# (for a page fault, trap 14: whether the access was a read, a write or an
# instruction fetch)
	movl	12(%esp), %eax
	movl	72(%eax), %eax
	movl	$port_link_sig_err + 7, %edi
	call	port_link_hex8
	movl	12(%esp), %eax
	movl	68(%eax), %eax
	movl	$port_link_sig_trap + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_sig, %ecx
	movl	$port_link_sig_end - port_link_sig, %edx
	int	$0x80
# the interrupted context's general registers (an SSE fault with no address
# is named from them: the memory operand's address)
@REGS@	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_regs, %ecx
	movl	$port_link_regs_end - port_link_regs, %edx
	int	$0x80
# then the interrupted stack's top words, for the code addresses among them. In a stack overflow (a page fault at a page that
# is not there, trap 14 with error bit 0 clear, whose address lies in the stack pointer's page or above it, within @SPAN@
# bytes) that page is missing, and reading it would fault again in here: the words begin at the page past the fault's
	movl	12(%esp), %eax
	movl	48(%eax), %esi
	cmpl	$11, 4(%esp)
	je	5f
	cmpl	$7, 4(%esp)
	jne	4f
5:	cmpl	$14, 68(%eax)
	jne	4f
	testl	$1, 72(%eax)
	jnz	4f
	movl	8(%esp), %edx
	movl	12(%edx), %edx
	andl	$-4096, %edx
	movl	%esi, %ecx
	andl	$-4096, %ecx
	cmpl	%ecx, %edx
	jb	4f
	movl	%edx, %eax
	subl	%ecx, %eax
	cmpl	$@SPAN@, %eax
	ja	4f
	leal	4096(%edx), %esi
4:	movl	$@WORDS@, %ebp
2:	movl	(%esi), %eax
	movl	$port_link_word_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_word, %ecx
	movl	$port_link_word_end - port_link_word, %edx
	int	$0x80
	addl	$4, %esi
	decl	%ebp
	jnz	2b
# then the frame pointer chain: the game's code keeps a frame pointer in every function, so each link names a caller however
# large its frame. A link must be 4-byte aligned and lie above the one before it (the stack pointer first), at most @SPAN@
# bytes; the walk ends at the first that does not, or after @FRAMES@
	movl	12(%esp), %eax
	movl	44(%eax), %esi
	movl	48(%eax), %eax
	movl	$@FRAMES@, %ebp
3:	testl	$3, %esi
	jnz	port_link_report_end
	movl	%esi, %edx
	subl	%eax, %edx
	jb	port_link_report_end
	cmpl	$@SPAN@, %edx
	ja	port_link_report_end
	pushl	%esi
	movl	4(%esi), %eax
	movl	$port_link_frame_digits + 7, %edi
	call	port_link_hex8
	movl	$4, %eax
	movl	$2, %ebx
	movl	$port_link_frame, %ecx
	movl	$port_link_frame_end - port_link_frame, %edx
	int	$0x80
	popl	%eax
	movl	(%eax), %esi
	cmpl	%eax, %esi
	jbe	port_link_report_end
	decl	%ebp
	jnz	3b
# the report's end: at the time limit's signal port_link_time_end (port/link/time_limit.c; a weak name, zero in a program
# without that file) has a thread of its own end the run through exit. When it says so (nonzero) the handler returns, and the
# program goes on until then. Every other signal ends it here, after the runtime's last line in words
# (port/runtime/fault_report_linux.h; a weak name too)
port_link_report_end:
	cmpl	$@TIMESIG@, 4(%esp)
	jne	port_link_crash_end
	movl	$port_link_time_end, %eax
	testl	%eax, %eax
	jz	port_link_end
	subl	$12, %esp
	call	*%eax
	addl	$12, %esp
	testl	%eax, %eax
	jz	port_link_end
	ret
port_link_crash_end:
	movl	$port_fault_last_words, %eax
	testl	%eax, %eax
	jz	port_link_end
	call	*%eax
port_link_end:
	movl	$252, %eax
	movl	$@EXIT@, %ebx
	int	$0x80
	hlt
	.weak	port_link_time_end
	.weak	port_fault_last_words
# installs port_link_fault for the fault signals (run from the constructor list)
port_link_install:
	pushl	%ebx
	pushl	%esi
@INSTALL@	popl	%esi
	popl	%ebx
	ret
	.section .init_array,"aw",@init_array
	.p2align 2
	.long	port_link_install
	.data
# the faults' action: the handler with its information (4), on the thread's alternate signal stack where it has one
# (0x08000000), since a stack overflow leaves the handler no room on its own
port_link_action:
	.long	port_link_fault, 0x08000004, 0, 0, 0
# the time limit's: the same, and the interrupted system call goes on when the handler returns (0x10000000)
port_link_time_action:
	.long	port_link_fault, 0x10000004, 0, 0, 0
port_link_digits:
	.ascii	"0123456789abcdef"
port_link_from:
	.ascii	"port link: called from 0x"
port_link_from_digits:
	.ascii	"00000000\n"
port_link_from_end:
port_link_sig:
	.ascii	"port link: signal 0x"
port_link_sig_n:
	.ascii	"00000000 at 0x"
port_link_sig_ip:
	.ascii	"00000000, address 0x"
port_link_sig_addr:
	.ascii	"00000000, error 0x"
port_link_sig_err:
	.ascii	"00000000, trap 0x"
port_link_sig_trap:
	.ascii	"00000000\n"
port_link_sig_end:
@REGDATA@port_link_word:
	.ascii	"port link: stack 0x"
port_link_word_digits:
	.ascii	"00000000\n"
port_link_word_end:
port_link_frame:
	.ascii	"port link: frame 0x"
port_link_frame_digits:
	.ascii	"00000000\n"
port_link_frame_end:
