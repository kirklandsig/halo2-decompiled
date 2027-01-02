#!/usr/bin/env python3
"""Check the rounding pass on small LLVM functions without running a game binary.

A bare number in a test is an index into the function's lines. In direct, a pair gives the line that produces a value
and the line that uses it before rounding.

Basic blocks have numbers of their own, from 0 in the order of the text. labels, leads_past, loops, predecessors and
short_cuts use these. A phi instruction chooses a value according to which block control comes from. Each pair in
live_range(line)[2] gives the block control comes from and the block whose phi takes the value of that line."""

import unittest

from float_rules.compiling import ROOT, constant_roots_back, constant_roots_kept, free_to_inline, with_uses_named
from float_rules.divisions import divisions
from float_rules.forms import OF_A_DOUBLE
from float_rules.function import Function
from float_rules.on_the_unit import Beside, on_the_stack
from float_rules.source_form import (
    arms, bits_as_floats, branches, equal_results, in_floats, index_names, minus_signs, signs, widened_at_use)
from float_rules.waiting import in_memory, lasting, reaches, read_back


class FloatRules(unittest.TestCase):
    def test_intrinsic_operands(self):
        f = Function(["define float @mix(float %x) {",
                      "  %v = call float @llvm.fmuladd.f32(float noundef %x, float -1.0, float 0.0)",
                      "  ret float %v"])
        self.assertEqual(f.operands(1), ["%x", "-1.0", "0.0"])

    def test_replacing_whole_names(self):
        lines = ["define float @read(ptr %p, float %x1) {", "  %bits = load i32, ptr %p, align 4",
                 '  %"as float" = bitcast i32 %bits to float', '  %x = fadd contract float %"as float", %x1',
                 "  %field = getelementptr float, ptr %p, i32 1", "  store float %x, ptr %field, align 4",
                 "  ret float %x", "}"]
        loaded = bits_as_floats(lines)
        self.assertEqual(loaded[3], '  %x = fadd contract float %"bits.float", %x1')
        marked = with_uses_named("\n".join(loaded)).splitlines()
        self.assertEqual(marked[3], '  %x.field = fadd contract float %"bits.float", %x1')
        self.assertEqual(marked[6], "  ret float %x.field")

    def test_shared_load_exceptions(self):
        # A split record field and a local copy exclude a load under different rules.
        for value, result, in_memory, readable in (
                ("%x", "%product", True, True),
                ("%x.sroa.1", "%product", False, True),
                ("%x", "%product.copy", True, False)):
            f = Function(["define float @twice(ptr %p) {", f"  {value} = load float, ptr %p, align 4",
                          f"  {result} = fmul contract float {value}, {value}", f"  ret float {result}"], whole=False)
            beside = Beside(f, set())
            self.assertEqual(beside.lies_in_memory(1, 2), in_memory)
            self.assertEqual(beside.can_be_read(1, 2), readable)

    def test_single_use_across_a_call(self):
        lines = ["define float @wait(float %x) {", "  %a = fneg float %x", "  call void @other()", "  ret float %a"]
        self.assertTrue(reaches(Function(lines), 1, 3))
        lines.insert(3, "  store float %a, ptr @out, align 4")
        self.assertFalse(reaches(Function(lines), 1, 4))

    def test_reciprocal_overflows_the_result_type(self):
        # The smallest positive float and double, in LLVM's double-width notation.
        lines = ["  %a = fdiv contract float %x, 0x36A0000000000000",
                 "  %b = fdiv contract double %y, 0x0000000000000001"]
        self.assertEqual(divisions(lines.copy(), set(), set()), lines)

    def test_division_keeps_its_notes_on_the_final_product(self):
        lines = ["define void @divide(float %y, float %x, float %d) {",
                 "  %a = fdiv contract float %x, 2.0, !dbg !1",
                 "  %b = fdiv contract float %x, %d, !dbg !2",
                 "  %p = fmul contract float %x, %y",
                 "  %c = fdiv contract float %p, %d, !dbg !3",
                 "  %zero = fdiv contract float %x, 0.0", "  ret void"]
        self.assertEqual(divisions(lines.copy(), set(), set()), [
            lines[0], "  %a = fmul contract float %x, 0x3FE0000000000000, !dbg !1",
            '  %"b.inverse" = fdiv contract float 0x3FF0000000000000, %d',
            '  %b = fmul contract float %x, %"b.inverse", !dbg !2',
            '  %"c.0" = fmul contract float %"b.inverse", %y',
            '  %c = fmul contract float %"c.0", %x, !dbg !3', *lines[5:]])

    def test_call_reaches_only_single_use_steps_in_its_block(self):
        lines = ["define float @use(float %x) {", "  %v = call float @get()",
                 "  %a = fneg float %v", "  %b = fadd contract float %x, %a",
                 "  br label %next", "next:", "  %c = fneg float %v", "  ret float %c"]
        f = Function(lines)
        self.assertTrue(f.from_call(3))
        self.assertFalse(f.from_call(6))
        lines.insert(4, "  store float %a, ptr @copy, align 4")
        self.assertFalse(Function(lines).from_call(3))

    def test_expression_stops_at_shared_input(self):
        f = Function(["define float @tree(float %x) {", "  %a = fneg float %x",
                      "  %b = fneg float %a", "  %c = fneg float %b",
                      "  %d = fmul contract float %a, %x", "  %e = fadd contract float %c, %d",
                      "  ret float %e"], whole=False)
        beside = Beside(f, set())
        beside.held()
        self.assertEqual(beside.expression(5)[0], {2, 3, 4, 5})

    def test_bypass_and_loop_queries_with_the_same_key(self):
        f = Function(["define void @loop(i1 %c) {", "entry:", "  br i1 %c, label %again, label %end",
                      "again:", "  br label %again", "end:", "  ret void"])
        # Python considers the keys (0, 1) and (0, True) equal.
        self.assertTrue(f.leads_past(0, 1))
        self.assertEqual(f.loops(0, True), {1})
        self.assertIs(f.leads_past(0, 1), True)

    def test_repeated_call_records_the_float_before_widening(self):
        lines = ["define double @twice(float %x) {", "  %d = fpext float %x to double",
                 "  %a = call double @sqrt(double %d)", "  %b = call double @sqrt(double %d)",
                 "  ret double %b"]
        asked = set()
        self.assertEqual(equal_results(lines, set(), asked), [*lines[:3], "  ret double %a"])
        self.assertEqual(asked, {"%x"})

    def test_field_addresses_share_a_base_until_a_pointer_changes(self):
        lines = ["define float @add(ptr %other) {", "  %local = alloca [4 x float]",
                 "  %row = getelementptr float, ptr %local, i32 1",
                 "  %field = getelementptr float, ptr %row, i32 1",
                 "  %x = load float, ptr %field, align 4", "  %y = load float, ptr %row, align 4",
                 "  %sum = fadd contract float %x, %y", "  store float %sum, ptr %field, align 4",
                 "  ret float %sum"]
        f = Function(lines)
        self.assertTrue(on_the_stack(f, "%field"))
        self.assertFalse(on_the_stack(f, "%other"))
        self.assertEqual(read_back(f, {6}), {})
        lines[5] = lines[5].replace("%row", "%other")
        self.assertEqual(read_back(Function(lines), {6}), {"%sum": (7, 8)})
        lines.insert(2, '  call void asm "", "r"(ptr %local)')
        self.assertFalse(on_the_stack(Function(lines), "%field"))

    def test_sign_keeps_a_negation_only_if_still_read(self):
        lines = ["define float @sign(float %x) {", "  %c = fcmp olt float %x, 0.0", "  %neg = fneg float %x",
                 "  %mul = select i1 %c, float %x, float %neg", "  ret float %mul"]
        self.assertNotIn(lines[2], signs(lines))
        lines.insert(4, "  %again = fneg float %neg")
        self.assertIn(lines[2], signs(lines))

    def test_sign_that_a_parameter_chooses_is_a_whole_number(self):
        lines = ["define float @sign(float %x, i1 %minus) {", "  %neg = fneg float %x",
                 "  %mul = select i1 %minus, float %neg, float %x", "  ret float %mul"]
        self.assertEqual(signs(lines), [
            lines[0], '  %"mul.whole" = select i1 %minus, i32 -1, i32 1', '  %"mul.sign" = sitofp i32 %"mul.whole" to float',
            '  %mul = fmul contract float %x, %"mul.sign"', lines[3]])

    def test_only_roots_of_constants_are_kept(self):
        text = """  %a = call double @sqrt(double noundef 5.0) #1
  %b = call contract double @"?sqrt@@YANM@Z"(float noundef 1.5e+01) #2
"""
        kept = constant_roots_kept(text)
        self.assertEqual(kept.splitlines()[:2], ["  %%a = call double %s(double noundef 5.0) #1" % ROOT,
                                                 "  %%b = call contract double %s(double noundef 1.5e+01) #2" % ROOT])
        back = constant_roots_back(kept)
        self.assertEqual((back.count(ROOT), back.count("= call"), back.count("declare")), (0, 2, 1))
        self.assertEqual(constant_roots_back(kept + "declare double @llvm.sqrt.f64(double) #20\n").count("declare"), 1)
        of_a_variable = "  %a = call double @sqrt(double noundef %x) #1\n"
        self.assertEqual(constant_roots_kept(of_a_variable), of_a_variable)

    def test_minus_signs_of_the_source_alone(self):
        lines = ["  %fneg = fneg contract float %x", "  %.pre = fneg float %x, !dbg !1", "  %mul = fneg contract float %x",
                 "  %fneg.unrounded = fneg double %y"]
        self.assertEqual(minus_signs(lines), [
            "  %fneg = fsub contract float 0.000000e+00, %x", "  %.pre = fsub float 0.000000e+00, %x, !dbg !1", *lines[2:]])

    def test_parts_of_a_color_are_cut_on_the_unit(self):
        lines = ["define i32 @color(float %a, float %b) {", "  %conv = fptosi float %a to i32",
                 "  %conv1 = fptosi float %b to i32", "  %high = shl i32 %conv, 8", "  %both = or i32 %high, %conv1",
                 "  ret i32 %both"]
        cuts = lambda text: [Function(text).cut_on_the_unit(i) for i in (1, 2)]
        self.assertEqual(cuts(lines), [True, True])
        self.assertEqual(cuts([line.replace("%conv1", "%n1") for line in lines]), [True, False])
        self.assertEqual(cuts([line.replace(" or ", " add ") for line in lines]), [False, False])

    def test_widen_once_per_use_line_unless_a_phi_reads_it(self):
        lines = ["define double @wide(float %x) {", "entry:", "  %unused = fpext float %x to double",
                 "  %a = fpext float %x to double", "  %b = fpext float %x to double",
                 "  %twice = fadd double %a, %a", "  br label %next", "next:",
                 "  %p = phi double [ %b, %entry ]", "  %sum = fadd double %a, %p", "  ret double %sum"]
        self.assertEqual(widened_at_use(lines), [
            *lines[:2], lines[4], '  %"a.at5" = fpext float %x to double',
            '  %twice = fadd double %"a.at5", %"a.at5"', *lines[6:9],
            '  %"a.at9" = fpext float %x to double', '  %sum = fadd double %"a.at9", %p', lines[10]])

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

    def test_each_part_of_a_condition_is_a_branch(self):
        """From the first of two comparisons the console goes straight to the arm that it decides alone.
        Of (x > a || x < b) that is the arm for true, and of (x > a && x < b) the one for false."""
        for words, arm in (("or i1 %c, %d", "arm"), ("select i1 %c, i1 %d, i1 false", "rest")):
            lines = branches(["define float @limits(float %x, float %a, float %b) {", "entry:", "  %c = fcmp ogt float %x, %a",
                              "  %d = fcmp olt float %x, %b", "  %e = " + words, "  br i1 %e, label %arm, label %rest", "arm:",
                              "  ret float 0.000000e+00", "rest:", "  %s = fadd float %x, %a", "  ret float %s"])
            f = Function(lines)
            self.assertIn((f.labels["entry"], f.labels[arm]), list(f.short_cuts()))
            self.assertIn(f.labels["entry"], f.predecessors()[f.labels[arm]])
            other = {"arm": "rest", "rest": "arm"}[arm]
            self.assertNotIn(f.labels["entry"], f.predecessors()[f.labels[other]])

    def test_a_double_of_the_source_stays_one(self):
        """clang works out sqrt((a - b) * (a - b)) in doubles for the root alone, so floats are right there.
        In `double d = a - b; sqrt(d * d)` the source itself asks for a double: its name has the mark for that, and it stays."""
        for name, in_float in (("%d", True), ("%d" + OF_A_DOUBLE, False)):
            lines = ["define float @length(float %a, float %b) {", "entry:", "  %x = fpext float %a to double",
                     "  %y = fpext float %b to double", "  NAME = fsub contract double %x, %y",
                     "  %s = fmul contract double NAME, NAME", "  %r = call double @llvm.sqrt.f64(double %s)",
                     "  %f = fptrunc double %r to float", "  ret float %f"]
            got = in_floats([line.replace("NAME", name) for line in lines])
            self.assertEqual(any(" = fsub contract float " in line for line in got), in_float, name)
            self.assertEqual(any(" = fmul contract float " in line for line in got), in_float, name)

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
