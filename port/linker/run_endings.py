"""How a run of the program is ended, and what the program says of it: signals, statuses, lines."""

import re


# The stand-ins' object (missing_code.s) has a routine for every function the program still lacks, which says its name and
# caller and ends the process with STOP_EXIT, and a handler for faults, whose report fault_report.py reads. Both make their
# system calls themselves, so they work before the C library is ready.
STOP_EXIT = 99
STACK_WORDS = 64                   # the interrupted stack's words a fault report lists
FRAME_LINKS = 64                   # the frame pointer chain's links a fault report follows at most
FRAME_SPAN = 0x100000              # how far above a frame the next link of that chain may lie
FAULT_SIGNALS = (11, 7, 4, 8, 6)   # segmentation, bus error, illegal instruction, arithmetic, abort
ABORT_SIGNAL = 6                   # the run stopped itself (abort): the port runtime's refusals, a
                                   # host library's own checks
TIME_SIGNAL = 15                   # sent at the run's time limit: the handler reports where it was

# At the time limit the handler has a thread of port/link/time_limit.c end the run through exit, so that what the program
# registered for its end is done (the sound's output, the gamepad's motors). The status is the Windows start-up's for its own
# time limit. A run still there TIME_GRACE seconds after the signal is killed.
TIME_STATUS = 5
TIME_GRACE = 10
TIME_LINE_RE = re.compile(r"^port link: time limit: the run ends through exit, status (\d+)$", re.M)

# A signal from outside, a terminal's hang-up for example, ends a run through exit too, and then by that signal
# (port/link/time_limit.c).
SIGNAL_END_LINE_RE = re.compile(r"^port link: signal (\d+) \(([^)]*)\): the run ends through exit, then by the "
                                r"same signal$", re.M)

# At Ctrl+C link.py ends the run as the time limit does and exits with this, a shell's status for an interrupted program.
INTERRUPT_STATUS = 130
