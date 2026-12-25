"""Bernoulli numbers from Ada Lovelace's Note G (1843), computed exactly.

Note G is one of the notes Lovelace appended to her 1843 translation of Luigi
Menabrea's memoir on Charles Babbage's Analytical Engine. It gives a program
for computing Bernoulli numbers under a subscript convention shifted from the
modern one: Ada's B_k is the modern B_{2k}. So Ada's B_1 is the modern B_2,
Ada's B_2 is the modern B_4, and so on.

This module does not simulate the engine. It computes the values that Note G's
program is designed to produce, using the standard recurrence.

Internally the module uses the modern convention, with B_1 = -1/2. Under it,
every odd-indexed B_m with m >= 3 is zero, so those terms are skipped rather
than computed. The public functions return Note G values under Ada's
subscripts, except bernoulli_up_to, which returns the modern table.

All arithmetic uses exact rational numbers (fractions.Fraction), so results
have no floating-point error.

Usage:
    python note_g.py [N] [--digits D]

    N        number of Note G values to print (default: 4)
    --digits decimal places in the approximations (default: 6)

Run the doctests with:
    python -m doctest -v note_g.py

Example:
    >>> [str(b) for b in note_g(5)]
    ['1/6', '-1/30', '1/42', '-1/30', '5/66']
"""

from __future__ import annotations

import argparse
import threading
from collections.abc import Iterable, Sequence
from fractions import Fraction
from math import comb, floor
from typing import Final, TextIO

__all__ = [
    "DEFAULT_COUNT",
    "DEFAULT_DIGITS",
    "bernoulli_up_to",
    "format_row",
    "format_rows",
    "main",
    "non_negative_int",
    "note_g",
    "positive_int",
]

DEFAULT_COUNT: Final = 4
DEFAULT_DIGITS: Final = 6

_ZERO: Final = Fraction(0)
_HALF: Final = Fraction(1, 2)

# Modern B_0, B_1, ... computed so far. The list only grows, so each value is
# computed at most once per process, even when called from several threads.
# Callers never receive this list itself; they get copies.
_MODERN_VALUES: Final[list[Fraction]] = [Fraction(1)]
_CACHE_LOCK: Final = threading.Lock()


def _modern_index(k: int) -> int:
    """Return the modern subscript for Ada's subscript k.

    Ada's B_k is the modern B_{2k}.

    >>> [_modern_index(k) for k in range(1, 4)]
    [2, 4, 6]
    """
    return 2 * k


def _is_known_zero(m: int) -> bool:
    """Return True if the modern B_m is zero without computation.

    Every odd index m >= 3 has B_m = 0. B_1 is not zero: under the convention
    used here it is -1/2.

    >>> [_is_known_zero(m) for m in range(8)]
    [False, False, False, True, False, True, False, True]
    """
    return m >= 3 and m % 2 == 1


def _check_digits(digits: int) -> None:
    """Raise ValueError if digits cannot be used as a precision.

    >>> _check_digits(1)
    >>> _check_digits(0)
    Traceback (most recent call last):
    ...
    ValueError: digits must be at least 1
    """
    if digits < 1:
        raise ValueError("digits must be at least 1")


def _next_bernoulli(m: int, values: Sequence[Fraction]) -> Fraction:
    """Return the modern B_m from the previous values B_0, ..., B_{m-1}.

    Solves sum_{j=0}^{m} C(m+1, j) * B_j = 0 for B_m, using C(m+1, m) = m + 1.
    Known-zero terms contribute nothing to the sum, so they are skipped.

    >>> _next_bernoulli(1, [Fraction(1)])
    Fraction(-1, 2)
    >>> _next_bernoulli(2, [Fraction(1), Fraction(-1, 2)])
    Fraction(1, 6)
    >>> _next_bernoulli(3, [Fraction(1), Fraction(-1, 2), Fraction(1, 6)]) == 0
    True
    >>> _next_bernoulli(0, [Fraction(1)])
    Traceback (most recent call last):
    ...
    ValueError: m must be at least 1
    >>> _next_bernoulli(2, [Fraction(1)])
    Traceback (most recent call last):
    ...
    ValueError: values must hold B_0 through B_1
    """
    if m < 1:
        raise ValueError("m must be at least 1")
    if len(values) < m:
        raise ValueError(f"values must hold B_0 through B_{m - 1}")
    if _is_known_zero(m):
        return _ZERO

    total = sum(
        (comb(m + 1, j) * values[j] for j in range(m) if not _is_known_zero(j)),
        _ZERO,
    )
    return -total / (m + 1)


def _modern_table(m_max: int) -> list[Fraction]:
    """Return a fresh list [B_0, ..., B_m_max] in the modern convention.

    The shared cache is extended only when m_max exceeds what it already
    holds. Slicing returns a new list, so callers may modify the result
    without affecting later calls.
    """
    with _CACHE_LOCK:
        while len(_MODERN_VALUES) <= m_max:
            m = len(_MODERN_VALUES)
            _MODERN_VALUES.append(_next_bernoulli(m, _MODERN_VALUES))
        return _MODERN_VALUES[: m_max + 1]


def bernoulli_up_to(m_max: int) -> list[Fraction]:
    """Return the modern [B_0, B_1, ..., B_m_max] as exact Fractions.

    Each value comes from the identity

        sum_{j=0}^{m} C(m+1, j) * B_j = 0     (m >= 1, with B_0 = 1)

    Since C(m+1, m) = m + 1, this gives the recurrence

        B_m = -(sum_{j<m} C(m+1, j) * B_j) / (m + 1).

    At m = 1 the identity reads 1 + 2*B_1 = 0, which forces B_1 = -1/2.

    >>> [str(b) for b in bernoulli_up_to(4)]
    ['1', '-1/2', '1/6', '0', '-1/30']
    >>> [str(b) for b in bernoulli_up_to(2)]
    ['1', '-1/2', '1/6']
    >>> [str(b) for b in bernoulli_up_to(1)]
    ['1', '-1/2']
    >>> [str(b) for b in bernoulli_up_to(0)]
    ['1']
    >>> bernoulli_up_to(6)[6] == Fraction(1, 42)
    True
    >>> [str(b) for b in bernoulli_up_to(7)][3::2]
    ['0', '0', '0']
    >>> table = bernoulli_up_to(8)
    >>> all(
    ...     sum(comb(m + 1, j) * table[j] for j in range(m + 1)) == 0
    ...     for m in range(1, 9)
    ... )
    True
    >>> copy = bernoulli_up_to(4)
    >>> copy[0] = Fraction(9)
    >>> bernoulli_up_to(4)[0]
    Fraction(1, 1)
    >>> bernoulli_up_to(-1)
    Traceback (most recent call last):
    ...
    ValueError: m_max must be non-negative
    """
    if m_max < 0:
        raise ValueError("m_max must be non-negative")
    return _modern_table(m_max)


def note_g(n: int) -> list[Fraction]:
    """Return the first n Note G values: Ada's B_1, ..., B_n.

    These are the modern B_2, B_4, ..., B_{2n}. Each modern value depends on
    all lower-indexed values, so the whole modern table up to B_{2n} is built
    and cached. Cost and the size of the numerators and denominators grow
    quickly with n.

    >>> [str(b) for b in note_g(3)]
    ['1/6', '-1/30', '1/42']
    >>> [str(b) for b in note_g(4)]
    ['1/6', '-1/30', '1/42', '-1/30']
    >>> note_g(1)
    [Fraction(1, 6)]
    >>> note_g(2)[1] == Fraction(-1, 30)
    True
    >>> note_g(3) == [bernoulli_up_to(6)[i] for i in (2, 4, 6)]
    True
    >>> note_g(5)[-1] == Fraction(5, 66)
    True
    >>> note_g(6)[-1] == Fraction(-691, 2730)
    True
    >>> note_g(7)[-1] == Fraction(7, 6)
    True
    >>> len(note_g(10))
    10
    >>> note_g(0)
    []
    >>> note_g(-1)
    Traceback (most recent call last):
    ...
    ValueError: n must be non-negative
    """
    if n < 0:
        raise ValueError("n must be non-negative")

    table = _modern_table(_modern_index(n))
    return [table[_modern_index(k)] for k in range(1, n + 1)]


def _format_decimal(value: Fraction, digits: int = DEFAULT_DIGITS) -> str:
    """Return value as a decimal string rounded to `digits` places.

    Ties round away from zero. Rounding is exact, since it uses Fraction
    arithmetic and no floats. A value that rounds to zero is never printed
    with a minus sign.

    >>> _format_decimal(Fraction(0))
    '0.000000'
    >>> _format_decimal(Fraction(-1, 30))
    '-0.033333'
    >>> _format_decimal(Fraction(1, 6))
    '0.166667'
    >>> _format_decimal(Fraction(22, 7), 3)
    '3.143'
    >>> _format_decimal(Fraction(1, 4), 1)
    '0.3'
    >>> _format_decimal(Fraction(-1, 4), 1)
    '-0.3'
    >>> _format_decimal(Fraction(1, 20), 1)
    '0.1'
    >>> _format_decimal(Fraction(-1, 20), 1)
    '-0.1'
    >>> _format_decimal(Fraction(1, 2000), 3)
    '0.001'
    >>> _format_decimal(Fraction(9999995, 10**7))
    '1.000000'
    >>> _format_decimal(Fraction(-1, 10**9))
    '0.000000'
    >>> _format_decimal(Fraction(1, 6), 0)
    Traceback (most recent call last):
    ...
    ValueError: digits must be at least 1
    """
    _check_digits(digits)

    scale = 10**digits
    # Adding one half and taking the floor rounds the magnitude half-up,
    # which is the same as rounding half away from zero.
    scaled = floor(abs(value) * scale + _HALF)
    int_part, frac_part = divmod(scaled, scale)
    # The sign depends on the rounded magnitude, not on value, so a value
    # that rounds to zero is never printed as "-0.000000".
    sign = "-" if value < 0 and scaled else ""
    return f"{sign}{int_part}.{frac_part:0{digits}d}"


def format_row(k: int, value: Fraction, digits: int = DEFAULT_DIGITS) -> str:
    """Format the k-th Note G value with both Ada's and the modern subscript.

    k is 1-based and is also Ada's subscript. The decimal approximation is
    rounded to `digits` places.

    >>> print(format_row(1, Fraction(1, 6)))
    Ada B_1 = modern B_2 = 1/6  (~0.166667)
    >>> print(format_row(2, Fraction(-1, 30)))
    Ada B_2 = modern B_4 = -1/30  (~-0.033333)
    >>> print(format_row(2, Fraction(-1, 30), 3))
    Ada B_2 = modern B_4 = -1/30  (~-0.033)
    >>> print(format_row(1, Fraction(-1, 10**9)))
    Ada B_1 = modern B_2 = -1/1000000000  (~0.000000)
    >>> format_row(0, Fraction(1))
    Traceback (most recent call last):
    ...
    ValueError: k must be at least 1
    >>> format_row(1, Fraction(1), 0)
    Traceback (most recent call last):
    ...
    ValueError: digits must be at least 1
    """
    if k < 1:
        raise ValueError("k must be at least 1")
    _check_digits(digits)

    return (
        f"Ada B_{k} = modern B_{_modern_index(k)} = {value}"
        f"  (~{_format_decimal(value, digits)})"
    )


def format_rows(
    values: Iterable[Fraction], digits: int = DEFAULT_DIGITS
) -> list[str]:
    """Format Note G values, numbering them from k = 1.

    >>> format_rows([Fraction(1, 6)])
    ['Ada B_1 = modern B_2 = 1/6  (~0.166667)']
    >>> for line in format_rows([Fraction(1, 6), Fraction(-1, 30)]):
    ...     print(line)
    Ada B_1 = modern B_2 = 1/6  (~0.166667)
    Ada B_2 = modern B_4 = -1/30  (~-0.033333)
    >>> format_rows([Fraction(1, 6)], 2)
    ['Ada B_1 = modern B_2 = 1/6  (~0.17)']
    >>> format_rows([])
    []
    >>> format_rows([], 0)
    Traceback (most recent call last):
    ...
    ValueError: digits must be at least 1
    """
    _check_digits(digits)

    return [
        format_row(k, value, digits)
        for k, value in enumerate(values, start=1)
    ]


def _parse_bounded_int(text: str, minimum: int) -> int:
    """Parse an integer from text and require it to be at least minimum."""
    try:
        value = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not an integer: {text!r}") from None

    if value < minimum:
        raise argparse.ArgumentTypeError(
            f"must be at least {minimum}, got {value}"
        )
    return value


def non_negative_int(text: str) -> int:
    """Parse a non-negative integer for use as an argparse type.

    >>> non_negative_int("7")
    7
    >>> non_negative_int("0")
    0
    >>> non_negative_int("-2")
    Traceback (most recent call last):
    ...
    argparse.ArgumentTypeError: must be at least 0, got -2
    >>> non_negative_int("x")
    Traceback (most recent call last):
    ...
    argparse.ArgumentTypeError: not an integer: 'x'
    """
    return _parse_bounded_int(text, 0)


def positive_int(text: str) -> int:
    """Parse a positive integer for use as an argparse type.

    >>> positive_int("3")
    3
    >>> positive_int("0")
    Traceback (most recent call last):
    ...
    argparse.ArgumentTypeError: must be at least 1, got 0
    """
    return _parse_bounded_int(text, 1)


def _build_parser() -> argparse.ArgumentParser:
    """Return the command-line parser for this script.

    >>> args = _build_parser().parse_args([])
    >>> args.n, args.digits
    (4, 6)
    """
    parser = argparse.ArgumentParser(
        prog="note_g.py",
        description="Print the Bernoulli numbers from Ada Lovelace's Note G.",
        epilog="Ada's B_k is the modern B_{2k}.",
        formatter_class=argparse.ArgumentDefaultsHelpFormatter,
    )
    parser.add_argument(
        "n",
        nargs="?",
        type=non_negative_int,
        default=DEFAULT_COUNT,
        metavar="N",
        help="how many Note G values to print",
    )
    parser.add_argument(
        "--digits",
        type=positive_int,
        default=DEFAULT_DIGITS,
        metavar="D",
        help="decimal places in approximations",
    )
    return parser


def main(
    argv: Sequence[str] | None = None,
    stream: TextIO | None = None,
) -> None:
    """Print Note G values with Ada's subscript and the modern subscript.

    If argv is None, arguments are read from sys.argv. If stream is None,
    output goes to sys.stdout.

    >>> main(["3"])
    Ada B_1 = modern B_2 = 1/6  (~0.166667)
    Ada B_2 = modern B_4 = -1/30  (~-0.033333)
    Ada B_3 = modern B_6 = 1/42  (~0.023810)
    >>> main([])
    Ada B_1 = modern B_2 = 1/6  (~0.166667)
    Ada B_2 = modern B_4 = -1/30  (~-0.033333)
    Ada B_3 = modern B_6 = 1/42  (~0.023810)
    Ada B_4 = modern B_8 = -1/30  (~-0.033333)
    >>> main(["2", "--digits", "3"])
    Ada B_1 = modern B_2 = 1/6  (~0.167)
    Ada B_2 = modern B_4 = -1/30  (~-0.033)
    >>> main(["0"])  # prints nothing
    """
    args = _build_parser().parse_args(argv)

    for line in format_rows(note_g(args.n), args.digits):
        print(line, file=stream)


if __name__ == "__main__":
    main()
