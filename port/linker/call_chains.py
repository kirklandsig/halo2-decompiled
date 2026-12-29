"""The callers of a stopped thread, worked out from a copy of its stack."""

import bisect
import collections
import itertools
import struct
from pathlib import Path

from .names import demangle_all
from .objects import ELF_CODE_HEADER, PF_X, SYMBOL_DISTANCE_LIMIT, load_segments, segment_reader, text_symbols


# What a sample of a Windows thread says where a Linux sample has the system call: whether the thread was in the
# program's code. windows_samples.py writes these words and sample_report.py counts them.
WINDOWS_IN_IMAGE, WINDOWS_OUTSIDE = "in the image's code", "outside the image"

# Scores for a return address as the caller of the function inside it (callers_among). The best total wins.
# LINK_SURE: its call goes to that function.
# LINK_UNKNOWN: nobody can tell where its call goes.
# LINK_UNLIKELY: the same, while another call farther out on the stack is known to go to that function.
# LINK_BROKEN: its call goes elsewhere, or it is the same indirect call twice in a row.
LINK_SURE, LINK_UNKNOWN, LINK_UNLIKELY, LINK_BROKEN = 8, 1, -8, -16
OUTSIDE = 0                     # stands for a function's start where a place is in a library and in no function of the program

# A call found on a stack by the address it RETURNS_TO: the start of the function it goes to (OUTSIDE, or None where nobody can
# tell) and the start of its CALLER.
StackCall = collections.namedtuple("StackCall", "returns_to target caller")

SAMPLE_CHAIN_LINKS = 128          # the most links of a frame pointer chain that are followed
SAMPLE_STACK_SPAN = 0x400000      # how far above a frame its caller's frame may be


# The x86 ModR/M byte selects the register or memory operand. Some memory forms
# add a scale-index-base (SIB) byte before the displacement.
MOD_BASE, MOD_DISP8, MOD_DISP32, MOD_REGISTER = range(4)
RM_SIB = 4       # A SIB byte follows the ModR/M byte for this memory operand.
NO_BASE = 5      # In MOD_BASE, this base field requires a 32-bit displacement instead of a register.
CALL_OPERATION = 2  # The /2 operation of opcode FF is a near call.


class ImageCode:
    """A program's code: the bytes of its executable segments, its code symbols and their source files
    (symbol_sources), to name an address and to tell a return address, just before which a call ends, from any other
    on a stack."""

    def __init__(self, image, unlink=None, symbol_sources=None):
        data = Path(image).read_bytes()
        segments = []
        for _, offset, address, _, size, _, flags in load_segments(data, ELF_CODE_HEADER):
            if flags & PF_X:
                # Keep only the code and limit lookups to the bytes actually present.
                code = data[offset:offset + size]
                segments.append((address, len(code), code, 0))
        self.read = segment_reader(segments)
        unlink = unlink or {}
        syms = [(a, unlink.get(n, n)) for a, n in text_symbols(image)]
        self.addrs = [a for a, _ in syms]
        self.names = [n for _, n in syms]
        self.dem = demangle_all(sorted(set(self.names)))
        self.symbol_sources = symbol_sources or {}

    def function(self, addr):
        """(start, name, its source) of the last code symbol at or below addr, or None outside the image's code
        or too far from a symbol."""
        i = bisect.bisect_right(self.addrs, addr) - 1
        if i < 0 or addr - self.addrs[i] >= SYMBOL_DISTANCE_LIMIT or self.read(addr, 1) is None:
            return None
        n = self.names[i]
        return self.addrs[i], self.dem.get(n, n), self.symbol_sources.get(n, "")

    def call_before(self, ret):
        """Identify the call ending at ret. Return ('direct', target) for a call by displacement
        whose target lies in the image's code. Return ('indirect', None) for a call through a register
        or memory. Its target is unknown. Return None if neither check succeeds.

        The longest call checked here occupies seven bytes. A direct call occupies five, so its opcode
        is at index 2. Indirect calls occupy 2, 3, 4, 6 or 7 bytes, so their opcodes are at indices
        5, 4, 3, 1 or 0. The addressing bytes must account for the rest of the instruction."""
        b = self.read(ret - 7, 7) if ret >= 7 else None
        if b is None:
            return None
        if b[2] == 0xe8:
            target = (ret + struct.unpack_from("<i", b, 3)[0]) & 0xffffffff
            return ("direct", target) if self.read(target, 1) is not None else None

        for opcode_at in (5, 4, 3, 1, 0):
            if b[opcode_at] != 0xff:
                continue
            modrm = b[opcode_at + 1]
            mod, reg, rm = modrm >> 6, (modrm >> 3) & 7, modrm & 7
            if reg != CALL_OPERATION:
                continue
            end = opcode_at + 2
            if mod != MOD_REGISTER:
                base = rm
                if rm == RM_SIB:
                    if end == len(b):
                        continue
                    base = b[end] & 7
                    end += 1
                if mod == MOD_DISP8:
                    end += 1
                elif mod == MOD_DISP32 or (mod == MOD_BASE and base == NO_BASE):
                    end += 4
            if end == len(b):
                return ("indirect", None)
        return None

    def leads_outside(self, address):
        """Whether the code there is a linker's stub for a library's function: a jump through the table of imports."""
        return self.read(address, 2) == b"\xff\x25"

    def frame_links(self, sp, data, read_mem):
        """The frame pointer chain in a stack: [(a frame's slot, its return address)], from the lowest slot that starts
        at least three links. Each but the last points to a higher slot."""
        def pair(slot):
            """The two words of a frame: the address of its caller's frame and the return address. None if unreadable."""
            off = slot - sp
            words = data[off:off + 8] if 0 <= off and off + 8 <= len(data) else read_mem(slot, 8)
            return struct.unpack("<II", words) if words and len(words) == 8 else None

        def goes_on(slot, above):
            return slot < above < slot + SAMPLE_STACK_SPAN and not above & 3
        for slot in range(sp, sp + len(data) - 7, 4):
            links, found = [], pair(slot)
            if not goes_on(slot, found[0]):
                continue
            at = slot
            while found and len(links) < SAMPLE_CHAIN_LINKS and self.call_before(found[1]) is not None:
                links.append((at, found[1]))
                if not goes_on(at, found[0]):
                    break
                at, found = found[0], pair(found[0])
            if len(links) >= 3:
                return links
        return []

    def recognized_calls(self, words):
        """Yield each possible return address, the call ending there and the function containing that call."""
        for word in words:
            call = self.call_before(word)
            if call is None:
                continue
            caller = self.function(word - 1)
            if caller is not None:
                yield word, call, caller

    def calls_among(self, words, inner, indirect):
        """The return addresses among a stack's words that lead to the function inner, innermost first: [(address, how)], and
        the function the last of them is in. A call by displacement must lead to the preceding function if known,
        otherwise it counts as "indirect". Calls through registers or memory count only when requested and may be stale."""
        found = []
        for word, call, caller in self.recognized_calls(words):
            if call[0] == "direct":
                target = self.function(call[1])
                if inner is not None and (target is None or target[0] != inner[0]):
                    continue
                found.append((word, "call" if inner is not None else "indirect"))
            elif indirect:
                found.append((word, "indirect"))
            else:
                continue
            inner = caller
        return found, inner

    def callers_among(self, words, pc):
        """Return the callers of pc as (return address, sure) pairs, innermost first.
        Use only the stack words available in a player's report. They can include return addresses
        from calls that already ended, so choose the chain with the highest total score.

        A link is sure when a direct call targets the function immediately inside it.
        A different target counts as a broken link even if that function jumps to the inner one.
        A call to a linker stub counts as a call outside the program, into a library.
        A call through a register or memory has an unknown target. It scores lower when a direct
        call to the inner function is available. Two successive copies of the same indirect
        return address count as a broken link."""
        calls = []
        for word, call, caller in self.recognized_calls(words):
            target = None
            if call[1] is not None:
                called = None if self.leads_outside(call[1]) else self.function(call[1])
                target = called[0] if called else OUTSIDE
            calls.append(StackCall(word, target, caller[0]))
        here = self.function(pc)
        last = {call.target: n for n, call in enumerate(calls)}     # {a function: the outermost call that goes to it}

        def fits(n, first, inside, before):
            """Scores how well a return address fits as the caller of the function inside it."""
            call = calls[n]
            if call.target is not None:
                return LINK_SURE if call.target == inside else LINK_BROKEN
            if call.returns_to == before:                                  # the same indirect call twice: treat one as over
                return LINK_BROKEN
            return LINK_UNLIKELY if inside and last.get(inside, -1) >= first else LINK_UNKNOWN
        ways = {}                       # {a call: (how well the best way outwards from it fits, the next call or None)}

        def outwards(first, inside, before):
            """Return (total score, index) of the best caller among calls[first:], or (0, None) if there is none left.
            inside is the start of the function whose caller is wanted. before is the return address chosen just
            before, or None. On equal scores the innermost call wins."""
            return max(((ways[n][0] + fits(n, first, inside, before), n) for n in range(first, len(calls))),
                       key=lambda way: (way[0], -way[1]), default=(0, None))
        for n in reversed(range(len(calls))):
            fit, following = outwards(n + 1, calls[n].caller, calls[n].returns_to)
            ways[n] = (fit, following) if fit > 0 else (0, None)
        found, inside = [], here[0] if here else OUTSIDE
        fit, n = outwards(0, inside, None)
        while fit > 0 and n is not None:
            call = calls[n]
            found.append((call.returns_to, call.target is not None and call.target == inside))
            inside, (fit, n) = call.caller, ways[n]
        return found

    def callers_by_frames(self, words, frames, pc):
        """Return the callers of pc in the same form as callers_among. Mark every address in frames as sure.
        Use callers_among to find inner callers that keep no frame pointer. With no frames, use it
        for the whole chain. If pc is outside the program's known functions and the first frame
        calls indirectly or through a library stub, return only the known frames."""
        if not frames:
            return self.callers_among(words, pc)
        call = self.call_before(frames[0])
        if self.function(pc) is None and call and (call[1] is None or self.leads_outside(call[1])):
            return [(frame, True) for frame in frames]
        below = words[:words.index(frames[0])] if frames[0] in words else words
        inner = itertools.takewhile(lambda caller: caller[0] not in frames, self.callers_among(below + frames, pc))
        return list(inner) + [(frame, True) for frame in frames]

    def call_chain(self, sp, pc, data, read_mem):
        """The calls that led to pc, innermost first: [(return address, how it was found)]. The game's code keeps a frame
        pointer, so its chain is followed ("frame"). The port's optimized C code may keep none: below the chain's
        first slot, and between two links where such a function saved the register, the stack's return addresses are taken
        that lead on ("call", or "indirect"). read_mem(address, n) gives a stack's bytes past data, or None."""
        words = struct.unpack_from("<%dI" % (len(data) // 4), data)
        links = self.frame_links(sp, data, read_mem)

        def between(low, high):
            return words[(low - sp) // 4:max(0, (high - sp) // 4)]
        inner = self.function(pc) if pc is not None else None
        found, _ = self.calls_among(between(sp, links[0][0] if links else sp + len(data)), inner, True)
        for (slot, ret), above in zip(links, links[1:] + [None]):
            found.append((ret, "frame"))
            inner = self.function(ret - 1)
            if above is not None and inner is not None:
                found += self.calls_among(between(slot + 8, above[0]), inner, False)[0]
        return found
