# This file supplies the code that reports calls to missing functions and faults.
# port/linker/missing_code.py uses it to start stand-ins.s for each program.
# It fills in the names between at signs and adds a stand-in for each missing function.
#
# Start at port_link_stop for a missing function. It prints the function's name,
# its group and the caller's address to standard error and ends the program.
# With --run-through, a stand-in that knows how many bytes to pop from the stack
# calls port_link_note on its first call and can return. Concurrent calls can
# print the message more than once.
#
# Start at port_link_fault for a fault. It reports the faulting instruction's
# address, the address it touched, the processor's error code and trap number,
# the registers, the top words of the stack and the callers.
#
# Both paths use int 0x80 to call the kernel directly. They need no library
# functions and work before the C library is ready. The system calls are
# 4 (write), 20 (getpid), 174 (rt_sigaction), 224 (gettid), 252 (exit_group)
# and 270 (tgkill).
	.text
	.p2align 4
# Writes %eax as eight hex digits. %edi says where the last of them goes. Changes %eax, %ecx, %edx and %edi.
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

# Write one line to standard error. A stand-in supplies the text in %ecx and
# its length in %edx. For a fixed line, take both from its labels.
	.macro	port_link_write line
	movl	$4, %eax
	movl	$2, %ebx
	.ifnb	\line
	movl	$\line, %ecx
	movl	$\line\()_end - \line, %edx
	.endif
	int	$0x80
	.endm

# Print the stand-in's message and the return address at caller_offset bytes above %esp.
	.macro	port_link_report_missing caller_offset
	port_link_write
	movl	\caller_offset(%esp), %eax
	movl	$port_link_from_digits + 7, %edi
	call	port_link_hex8
	port_link_write port_link_from
	.endm

# Report the missing function and stop the program. The stand-in jumps here
# with its caller's return address on top of the stack.
port_link_stop:
	port_link_report_missing 0
	jmp	port_link_end

# Report the missing function and return to the stand-in, preserving %ebx and %edi.
# With --run-through the stand-in calls here on its first call. Its own return
# address and the two saved registers put the caller's address 12 bytes up.
port_link_note:
	pushl	%ebx
	pushl	%edi
	port_link_report_missing 12
	popl	%edi
	popl	%ebx
	ret

# The signal handler: reports a fault, or where the program is at the time limit, and then ends the program. At the time
# limit it can return instead (port_link_report_end). The kernel calls it as a C function with three arguments: the signal,
# its information and the interrupted context. If another thread catches the time limit's signal, the handler sends it on
# to the main thread and returns.
# In the information, the address touched is at 12. In the context, the frame pointer is at 44, the stack pointer at 48, the
# trap number at 68, the error code at 72 and the instruction's address at 76. FAULT_REGISTERS in
# port/linker/fault_report.py has the places of the general registers.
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
	port_link_write port_link_sig
# the interrupted context's general registers (an SSE fault with no address
# is named from them: the memory operand's address)
@REGS@	port_link_write port_link_regs
# Print the top stack words to help find code addresses. A stack overflow can
# leave the stack pointer in unmapped memory. Reading it would fault again.
# For signal 11 (segmentation fault) or 7 (bus error), trap 14 with error bit
# 0 clear means a missing page. If that page starts at or up to @SPAN@ bytes
# above the start of the stack pointer's page, read from the next page instead.
	.equ	.Lpage_size, 4096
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
	andl	$-.Lpage_size, %edx
	movl	%esi, %ecx
	andl	$-.Lpage_size, %ecx
	cmpl	%ecx, %edx
	jb	4f
	movl	%edx, %eax
	subl	%ecx, %eax
	cmpl	$@SPAN@, %eax
	ja	4f
	leal	.Lpage_size(%edx), %esi
4:	movl	$@WORDS@, %ebp
2:	movl	(%esi), %eax
	movl	$port_link_word_digits + 7, %edi
	call	port_link_hex8
	port_link_write port_link_word
	addl	$4, %esi
	decl	%ebp
	jnz	2b
# Follow the frame pointers to print the callers. Every game function keeps
# a frame pointer, so each link names a caller regardless of the frame size.
# The first frame pointer must be at or above the stack pointer. Each later
# one must be above the previous one. Each pointer must be 4-byte aligned
# and the distance from the previous address must be at most @SPAN@ bytes.
# Stop at the first failed check or after @FRAMES@ frames.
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
	port_link_write port_link_frame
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
# Installs port_link_fault for the fault signals and for the time limit's signal. It runs from the constructor list.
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
# The time limit requests signal information (4) and asks the kernel to
# restart interrupted system calls where possible (0x10000000).
# It does not request the alternate signal stack.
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
