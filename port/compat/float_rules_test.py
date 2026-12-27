#!/usr/bin/env python3
"""Check the rounding pass on small LLVM functions without running a game binary."""

import unittest

from float_rules.compiling import free_to_inline
from float_rules.function import Function
from float_rules.source_form import arms, equal_results, index_names
from float_rules.waiting import in_memory, lasting


class FloatRules(unittest.TestCase):
    def test_shared_attributes(self):
        lines = ["define linkonce_odr void @kept() #7 {", "}", "define void @free() #7 {", "}",
                 "attributes #7 = { noinline nounwind }"]
        result = free_to_inline("\n".join(lines)).splitlines()
        self.assertEqual(result[0], lines[0])
        # Copies of shared groups occupy the range starting at 100000.
        copy_number = 100000 + 7
        self.assertEqual(result[2], "define void @free() #%d {" % copy_number)
        self.assertEqual(result[4:], [lines[4], "attributes #%d = { nounwind }" % copy_number])

    def test_repeated_operand(self):
        lines = ['define float @square(float %x) {', '  %"x squared" = fmul contract float %x, %x',
                 '  ret float %"x squared"']
        self.assertEqual(index_names(lines), {'%x': [1], '%"x squared"': [1, 2]})
        # The source transformations count lines. The stack rules count both reads of x.
        f = Function(lines)
        self.assertEqual(f.defined, {'%"x squared"': 1})
        self.assertEqual(f.uses['%x'], [1, 1])
        self.assertEqual(f.reads(1), [2])

    def test_no_math_calls(self):
        lines = ["define float @choose(float %x, float %y) {", "  %c = fcmp olt float %x, %y",
                 "  %v = select i1 %c, float %x, float %y", "  ret float %v"]
        f = Function(lines)
        self.assertEqual(f.operands(1), ["%x", "%y"])
        self.assertEqual(f.operands(2), ["%x", "%y"])
        self.assertEqual(equal_results(lines, set(), set()), lines)

    def test_a_step_goes_back_into_its_arm(self):
        """Check that each product gets its own choice between the original value and the product.
        For `if (c) { y *= k; z *= k; }`, clang chooses once between k and 1."""
        lines = ["define void @both(float %y, float %z, float %k, i1 %c) {",
                 "  %mul = select i1 %c, float %k, float 1.000000e+00", "  %a = fmul contract float %y, %mul",
                 "  %b = fmul contract float %mul, %z", "  call void @keep(float %a, float %b)", "  ret void", "}"]
        self.assertEqual(arms(lines), [
            lines[0], '  %"mul.of.a" = fmul contract float %y, %k', '  %a = select i1 %c, float %"mul.of.a", float %y',
            '  %"mul.of.b" = fmul contract float %k, %z', '  %b = select i1 %c, float %"mul.of.b", float %z', *lines[4:]])

    def test_a_step_between_two_choices_leaves_both(self):
        """Check that a multiplication keeps the choices that supply both operands.
        When %s multiplies %mul by itself, the choice of %mul1 can still move into %b.
        When %s multiplies %mul by %mul1, both choices must stay because the product
        has no independent operand."""
        for last in ("%mul, %mul", "%mul, %mul1"):
            lines = ["define void @two(float %y, float %z, float %k, float %l, i1 %c, i1 %d) {",
                     "  %mul = select i1 %c, float %k, float 1.000000e+00", "  %mul1 = select i1 %d, float %l, float 1.000000e+00",
                     "  %a = fmul contract float %y, %mul", "  %b = fmul contract float %z, %mul1",
                     "  %s = fmul contract float " + last, "  call void @keep(float %a, float %b, float %s)", "  ret void", "}"]
            got = arms(lines)
            defined = {line.split(" = ")[0].strip() for line in got if " = " in line}
            self.assertLessEqual(set(index_names(got)),
                                 defined | {"%y", "%z", "%k", "%l", "%c", "%d"}, last)
            self.assertIn(lines[5], got)
            self.assertEqual(lines[2] in got, last == "%mul, %mul1", last)

    def test_phi_uses_only_the_supplying_edges(self):
        lines = ['define float @pick(float %x, i1 %c) {', 'entry:', '  %v = fneg float %x',
                 '  br i1 %c, label %"first arm", label %second', '"first arm":', '  br label %join',
                 'second:', '  call void @clear()', '  br label %join', 'join:',
                 '  %p = phi float [ %v, %"first arm" ], [ %x, %second ]', '  ret float %p']
        on = {2, 10}
        f = Function(lines)
        self.assertEqual(f.live_range(2)[2], {(1, 3)})
        memory, direct = in_memory(f, on, None, lasting(f, on))
        self.assertNotIn(2, memory)
        self.assertIn((2, 10), direct)
        # Now the arm with a call must supply v too. Its entry still has v, its exit does not.
        lines[10] = lines[10].replace("%x", "%v")
        f = Function(lines)
        self.assertEqual(f.live_range(2)[2], {(1, 3), (2, 3)})
        memory, direct = in_memory(f, on, None, lasting(f, on))
        self.assertIn(2, memory)
        self.assertNotIn((2, 10), direct)

    def test_store_leaves_first_use_unrounded(self):
        f = Function(["define float @twice(float %x) {", "  %v = fneg float %x",
                      "  %a = fadd contract float %v, %x", "  %b = fsub contract float %v, %a",
                      "  ret float %b"], whole=False)
        on = {1, 2, 3}
        memory, direct = in_memory(f, on, {1}, lasting(f, on))
        self.assertEqual(memory, {1})
        self.assertIn((1, 2), direct)
        self.assertNotIn((1, 3), direct)

    def test_three_values_on_the_stack(self):
        def find_stores(order):
            """Return the lines whose values must wait in memory for the given order of reads."""
            lines = ["define void @stack(float %x, float %y, float %z) {", "  %a = fneg float %x",
                     "  %b = fneg float %y", "  %c = fneg float %z"]
            lines += [f"  store float %{name}, ptr @out{i}" for i, name in enumerate(order)]
            f = Function(lines + ["  ret void"])
            on = {1, 2, 3}
            memory, _ = in_memory(f, on, None, lasting(f, on))
            return memory

        # When the values take turns, c must wait in memory. Using c up first frees the top of the stack.
        self.assertEqual(find_stores("abcabc"), {3})
        self.assertEqual(find_stores("ccabab"), set())


if __name__ == "__main__":
    unittest.main()
