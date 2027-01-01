"""How a run of the program is ended, and what the program says of it: signals, statuses, lines."""

import re


# A missing function's stand-in reports the function's name and caller, then exits with STOP_EXIT. The fault handler
# (missing_code.s) exits with it too after its report, so the status alone does not tell the two apart. With --run-through,
# a stand-in with a known pop count returns zero and reports once unless concurrent calls race.
# The stand-ins and the fault handler use direct system calls so they work before the C library is ready.
STOP_EXIT = 99
STACK_WORDS = 64                   # the interrupted stack's words a fault report lists by default
FRAME_LINKS = 64                   # the frame pointer chain's links a fault report follows at most
FRAME_SPAN = 0x100000              # how far above a frame the next link of that chain may lie
FAULT_SIGNALS = (11, 7, 4, 8, 6)   # segmentation, bus error, illegal instruction, arithmetic, abort
ABORT_SIGNAL = 6                   # the run stopped itself (abort): the port runtime's refusals, a
                                   # host library's own checks
TIME_SIGNAL = 15                   # sent at the run's time limit: the handler reports where it was

# At the time limit the handler asks a thread in port/link/time_limit.c to call exit so cleanup functions run.
# If the thread cannot take the request, the handler exits with STOP_EXIT unless a hang-up already requested shutdown.
# TIME_STATUS matches the Windows time limit.
# link.py kills a program still running TIME_GRACE seconds after the signal.
TIME_STATUS = 5
TIME_GRACE = 10
TIME_LINE_RE = re.compile(r"^port link: time limit: the run ends through exit, status (\d+)$", re.M)

# When a signal starts shutdown in port/link/time_limit.c, the run ends through exit and then by that signal.
# With the stand-ins installed, SIGTERM follows the time limit path even from outside.
SIGNAL_END_LINE_RE = re.compile(r"^port link: signal (\d+) \(([^)]*)\): the run ends through exit, then by the "
                                r"same signal$", re.M)

# At Ctrl+C link.py ends the run as the time limit does and exits with this, a shell's status for an interrupted program.
INTERRUPT_STATUS = 130
