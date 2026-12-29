"""Generate integer and double test cases for msvc_runtime_test.py.
Compute the expected text for doubles independently of runtime/print_float.h.

Round half up twice, first to 17 significant digits and then to the requested precision.
The second round treats even the characters in infinity and NaN strings as digits."""

import decimal
import random
import re
import struct

FORMATS = ("%f", "%e", "%g", "%E", "%G", "%#g", "%5.3f", "%.1f", "%.2f", "%.3f",
           "%.0f", "%.3e", "%.0e", "%.10g", "%.17g", "%.20f", "%.1g", "%+08.2f",
           "%-10.3e", "% g", "%#.0e", "%.25e", "%#.0f", "%012.4f")
MANTISSA = (1 << 52) - 1
QUIET = 1 << 51   # the bit that tells a quiet NaN from a signalling one


def bits_of(value):
    return struct.unpack("<Q", struct.pack("<d", value))[0]


def first_digits(bits):
    """Round a double to at most 17 significant digits, the first of the two roundings.
    Return the unsigned digits without trailing zeros and the decimal point's offset from their start.
    Infinity and NaN give Microsoft's texts, such as 1#INF, with the offset 1.
    A negative offset counts zeros between the point and the first significant digit."""
    exponent, mantissa = (bits >> 52) & 0x7ff, bits & MANTISSA
    if exponent == 0x7ff:
        if not mantissa:
            return "1#INF", 1
        if bits >> 63 and mantissa == QUIET:
            return "1#IND", 1
        return "1#QNAN" if mantissa & QUIET else "1#SNAN", 1
    if not exponent and not mantissa:
        return "0", 1
    magnitude = abs(decimal.Decimal(struct.unpack("<d", struct.pack("<Q", bits))[0]))
    digits, point = "".join(map(str, magnitude.as_tuple().digits)).lstrip("0"), magnitude.adjusted() + 1
    if len(digits) > 17:
        digits, point = rounded(digits, point, 17)
    return digits.rstrip("0") or "0", point


def rounded(digits, point, count):
    """Round half up to count digits and return the digits and updated point.
    The extra leading zero takes the carry if every retained digit is a nine."""
    kept = max(count, 0)
    out = ["0"] + [digit_at(digits, i) for i in range(kept)]
    if 0 <= count < len(digits) and digits[count] >= "5":
        i = kept
        while out[i] == "9":
            out[i] = "0"
            i -= 1
        out[i] = chr(ord(out[i]) + 1)
    if out[0] == "1":
        return "".join(out), point + 1
    return "".join(out[1:]), point


def digit_at(digits, i):
    return digits[i] if 0 <= i < len(digits) else "0"


def fixed(digits, point, decimals, alternate):
    whole = "".join(digit_at(digits, i) for i in range(point)) if point > 0 else "0"
    return whole + ("." if decimals > 0 or alternate else "") + \
        "".join(digit_at(digits, point + i) for i in range(decimals))


def scientific(digits, exponent, decimals, alternate, letter):
    return digit_at(digits, 0) + ("." if decimals > 0 or alternate else "") + \
        "".join(digit_at(digits, 1 + i) for i in range(decimals)) + \
        letter + ("-" if exponent < 0 else "+") + "%03d" % abs(exponent)


def general(digits, point, precision, alternate, letter):
    """For %g and %G, choose the layout by the rounded exponent.
    Strip trailing fractional zeros unless the format includes #."""
    precision = precision or 1
    digits, point = rounded(digits, point, precision)
    exponent = point - 1
    if exponent < -4 or exponent >= precision:
        body = scientific(digits, exponent, precision - 1, alternate, letter)
    else:
        body = fixed(digits, point, precision - 1 - exponent, alternate)
    if alternate or "." not in body:
        return body
    head, fraction, rest = re.fullmatch(r"([^.]*)\.([^eE]*)(.*)", body).groups()
    fraction = fraction.rstrip("0")
    return head + ("." + fraction if fraction else "") + rest


def printed(fmt, bits):
    """One conversion of the double with these bits, as Microsoft's library printed it."""
    flags, width, precision, conversion = re.fullmatch(r"%([-+ #0]*)(\d*)(?:\.(\d+))?([eEfgG])", fmt).groups()
    precision, alternate = 6 if precision is None else int(precision), "#" in flags
    digits, point = first_digits(bits)
    if conversion == "f":
        body = fixed(*rounded(digits, point, precision + point), precision, alternate)
    elif conversion in "eE":
        is_zero = digits[0] == "0"
        digits, point = rounded(digits, point, precision + 1)
        body = scientific(digits, 0 if is_zero else point - 1, precision, alternate, conversion)
    else:
        body = general(digits, point, precision, alternate, "E" if conversion == "G" else "e")
    sign = "-" if bits >> 63 else "+" if "+" in flags else " " if " " in flags else ""
    missing = int(width or 0) - len(sign + body)
    if missing <= 0:
        return sign + body
    if "-" in flags:
        return sign + body + " " * missing
    if "0" in flags:
        return sign + "0" * missing + body
    return " " * missing + sign + body


def random_doubles(count, seed=254):
    """Return random doubles as (format, bits) pairs.
    Exclude signaling NaNs because a 32-bit PC may pass a double through its x87 unit,
    which turns a signaling NaN into a quiet one."""
    rng = random.Random(seed)
    special = (
        0, 1 << 63, 1,                             # Both zeros and the smallest positive subnormal
        0x7ff0000000000000, 0xfff0000000000000,    # Positive and negative infinity
        0x7ff8000000000000,                        # Positive quiet NaN
        0xfff8000000000000,                        # Microsoft's indefinite value (negative quiet NaN)
        0xfff8000000000001,                        # Negative quiet NaN with a payload (QNAN)
        0x7fefffffffffffff, 0x000fffffffffffff,    # Largest finite double and largest subnormal
        bits_of(0.995), bits_of(9.9999995), bits_of(0.5), bits_of(1.25), bits_of(2.5),  # Decimal rounding
    )
    cases = []
    for _ in range(count):
        kind = rng.random()
        if kind < 0.25:
            bits = rng.getrandbits(64)
            if (bits >> 52) & 0x7ff == 0x7ff and bits & MANTISSA:
                bits |= QUIET
        elif kind < 0.5:
            bits = bits_of(rng.randint(-10 ** 6, 10 ** 6) / rng.choice((1, 2, 4, 8, 16, 10, 100, 1000, 1024)))
        elif kind < 0.7:
            bits = bits_of(rng.uniform(-1, 1) * 10 ** rng.randint(-30, 30))
        elif kind < 0.8:
            bits = bits_of(float(rng.randint(0, 2 ** 63)))
        elif kind < 0.9:
            bits = rng.choice(special)
        else:
            bits = bits_of(round(rng.uniform(0, 100), rng.randint(0, 4)) + rng.choice((0, 0.5, 0.05, 0.005, 0.0005)))
        cases.append((rng.choice(FORMATS), bits))
    return cases


def random_integers(count, seed=258):
    """(format, bits) of random integers: flags, widths, precisions, Microsoft's sizes and C99's, and values near the
    edges of each size."""
    rng = random.Random(seed)
    edges = (0, 1, 7, 8, 9, 10, 15, 16, 0x7f, 0x80, 0xff, 0x7fff, 0x8000, 0xffff,
             0x7fffffff, 0x80000000, 0xffffffff, 0x100000000, 0x7fffffffffffffff,
             0x8000000000000000, 0xffffffffffffffff, 0xfffffffffffffffe)
    cases = []
    for _ in range(count):
        flags = "".join(rng.sample("-+ #0", rng.randint(0, 3)))
        width = "" if rng.random() < 0.4 else str(rng.randint(0, 30))
        kind = rng.random()
        precision = "" if kind < 0.4 else "." if kind < 0.5 else "." + str(rng.randint(0, 30))
        conversion = rng.choice("diouxXdxp")
        size = "" if conversion == "p" else rng.choice(("", "", "h", "l", "I", "I32", "I64", "ll"))
        kind = rng.random()
        if kind < 0.3:
            value = rng.choice(edges)
        elif kind < 0.5:
            value = rng.randint(-1000, 1000) & 0xffffffffffffffff
        elif kind < 0.75:
            value = rng.getrandbits(32)
        else:
            value = rng.getrandbits(64)
        cases.append(("%" + flags + width + precision + size + conversion, value))
    return cases
