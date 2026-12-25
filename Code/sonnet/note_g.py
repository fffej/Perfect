"""Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine."""

from __future__ import annotations

import argparse
import sys
from collections.abc import Sequence
from fractions import Fraction
from math import comb


def note_g(count: int) -> list[Fraction]:
    """Return the first `count` Bernoulli numbers in Lovelace's numbering.

    Her B1, B3, B5, ... are the modern B2, B4, B6, ...

    >>> [str(b) for b in note_g(7)]
    ['1/6', '-1/30', '1/42', '-1/30', '5/66', '-691/2730', '7/6']
    >>> note_g(0)
    []
    >>> note_g(-1)
    Traceback (most recent call last):
        ...
    ValueError: count must be non-negative
    """
    if count < 0:
        raise ValueError("count must be non-negative")

    bernoulli: list[Fraction] = []
    for n in range(1, count + 1):
        bernoulli.append(_next_bernoulli(n, bernoulli))
    return bernoulli


def _next_bernoulli(n: int, earlier: Sequence[Fraction]) -> Fraction:
    """Return B(2n-1), given B1, B3, ..., B(2n-3).

    Note G uses the relation

        0 = A0 + A1*B1 + A3*B3 + ... + A(2n-3)*B(2n-3) + B(2n-1)

    where
        A0 = -1/2 * (2n-1)/(2n+1)
        A1 = 2n/2
        A3 = 2n(2n-1)(2n-2) / (2*3*4), and so on.

    In general, for k = 1, 3, 5, ..., A(k) = C(2n, k) / (k+1), where C is the
    binomial coefficient.

    Fractions keep the results exact, with no floating-point rounding.
    """
    # The published table inverts the division used to build A0 (operation 4),
    # often called the first computer bug. This is the corrected order.
    a0 = Fraction(-(2 * n - 1), 2 * (2 * n + 1))

    known_terms = sum(
        Fraction(comb(2 * n, 2 * j - 1), 2 * j) * previous
        for j, previous in enumerate(earlier, start=1)
    )

    # B(2n-1) has a coefficient of 1, so it is what balances the sum.
    return -(a0 + known_terms)


def _non_negative_int(text: str) -> int:
    """Parse a command-line argument as an integer that is zero or more."""
    try:
        value = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not an integer: {text!r}") from None
    if value < 0:
        raise argparse.ArgumentTypeError("count must be non-negative")
    return value


def main(argv: Sequence[str] | None = None) -> None:
    """Print Bernoulli numbers, taking arguments from `argv` or the command line.

    >>> main(["2"])
    B1 = 1/6
    B3 = -1/30
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "count",
        nargs="?",
        type=_non_negative_int,
        default=4,
        help="how many Bernoulli numbers to print (default: %(default)s, "
        "which ends at B7, the one Lovelace's program targets)",
    )
    args = parser.parse_args(argv)

    for n, value in enumerate(note_g(args.count), start=1):
        print(f"B{2 * n - 1} = {value}")


if __name__ == "__main__":
    # Large Bernoulli numbers can exceed Python's default limit on the number
    # of digits when converting an integer to text, so lift it for this script.
    if hasattr(sys, "set_int_max_str_digits"):
        sys.set_int_max_str_digits(0)
    main()
