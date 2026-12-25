"""Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine."""

from __future__ import annotations

import argparse
import os
import sys
from collections.abc import Iterator, Sequence
from fractions import Fraction
from itertools import count, islice
from math import comb


def note_g(how_many: int) -> list[Fraction]:
    """Return the first `how_many` Bernoulli numbers in Lovelace's numbering.

    Her B1, B3, B5, ... are the modern B2, B4, B6, ...

    >>> [str(b) for b in note_g(7)]
    ['1/6', '-1/30', '1/42', '-1/30', '5/66', '-691/2730', '7/6']
    >>> note_g(0)
    []
    >>> note_g(-1)
    Traceback (most recent call last):
        ...
    ValueError: how_many must be non-negative
    """
    if how_many < 0:
        raise ValueError("how_many must be non-negative")
    return list(islice(_bernoulli_numbers(), how_many))


def _bernoulli_numbers() -> Iterator[Fraction]:
    """Yield B1, B3, B5, ... without end, each built from those before it."""
    earlier: list[Fraction] = []
    while True:
        value = _next_bernoulli(earlier)
        yield value
        earlier.append(value)


def _next_bernoulli(earlier: Sequence[Fraction]) -> Fraction:
    """Return B(2n-1), given all of B1, B3, ..., B(2n-3).

    Note G uses the relation

        0 = A0 + A1*B1 + A3*B3 + ... + A(2n-3)*B(2n-3) + B(2n-1)

    where

        A0 = -1/2 * (2n-1)/(2n+1)
        A(k) = C(2n, k) / (k+1)   for k = 1, 3, 5, ...

    and C is the binomial coefficient. For example, A1 = 2n/2 and
    A3 = 2n(2n-1)(2n-2) / (2*3*4).

    Fractions keep the results exact, with no floating-point rounding.

    >>> _next_bernoulli([])
    Fraction(1, 6)
    >>> _next_bernoulli([Fraction(1, 6)])
    Fraction(-1, 30)
    """
    n = len(earlier) + 1

    # The published table gives the division in operation 4 (used to build A0)
    # the wrong way round, often called the first published computer bug.
    # This is the corrected order.
    a0 = Fraction(-(2 * n - 1), 2 * (2 * n + 1))

    known_terms = (
        Fraction(comb(2 * n, k), k + 1) * b_k
        for k, b_k in zip(count(1, 2), earlier)
    )

    # B(2n-1) has a coefficient of 1, so it is what balances the sum.
    return -sum(known_terms, start=a0)


def _non_negative_int(text: str) -> int:
    """Parse a command-line argument as an integer that is zero or more."""
    try:
        value = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not an integer: {text!r}") from None
    if value < 0:
        raise argparse.ArgumentTypeError("must be non-negative")
    return value


def main(argv: Sequence[str] | None = None) -> None:
    """Print Bernoulli numbers, taking arguments from `argv` or the command line.

    Each number is printed as soon as it has been computed.

    >>> main(["4"])
    B1 = 1/6
    B3 = -1/30
    B5 = 1/42
    B7 = -1/30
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

    # Large Bernoulli numbers can exceed Python's default limit on the number
    # of digits when converting an integer to text, so lift it while printing.
    # The limit applies to the whole process, so restore it afterwards.
    old_limit = None
    if hasattr(sys, "set_int_max_str_digits"):
        old_limit = sys.get_int_max_str_digits()
        sys.set_int_max_str_digits(0)

    try:
        values = islice(_bernoulli_numbers(), args.count)
        for index, value in zip(count(1, 2), values):
            print(f"B{index} = {value}", flush=True)
    finally:
        if old_limit is not None:
            sys.set_int_max_str_digits(old_limit)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        sys.exit(130)  # Stop quietly if a long run is interrupted.
    except BrokenPipeError:
        # The reader (such as `head`) has closed the pipe. Point stdout at
        # devnull so that the final flush on exit doesn't fail as well.
        devnull = os.open(os.devnull, os.O_WRONLY)
        os.dup2(devnull, sys.stdout.fileno())
        sys.exit(1)
