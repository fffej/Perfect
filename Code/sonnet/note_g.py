#!/usr/bin/env python3
"""Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine.

Bernoulli numbers are fractions that appear throughout mathematics, for example
in formulas for sums of powers. Adding up the fourth powers of 1 to 100 one at
a time gives the same result as a short formula whose last term is the number
Lovelace called B3, times n:

>>> n = 100
>>> _, b3 = note_g(2)
>>> shortcut = Fraction(n**5, 5) + Fraction(n**4, 2) + Fraction(n**3, 3) + b3*n
>>> sum(k**4 for k in range(1, n + 1)) == shortcut
True

Note G includes a table of operations showing how Charles Babbage's proposed
machine could compute one of these numbers from the earlier ones. This program
follows the same mathematical method, but not the table step by step.

The results are numbered as Lovelace numbered them: her B1, B3, B5, ... are
the numbers now usually called B2, B4, B6, ... Use --modern to label them the
modern way. The other modern Bernoulli numbers (B0, B1 and the odd-numbered
ones, which are zero from B3 onwards) are not printed.

Requires Python 3.8 or later.

    python3 <this file>               # print the first four numbers
    python3 <this file> --help        # list the options, with examples
    python3 -m doctest -v <this file> # run the examples in the docstrings
"""

from __future__ import annotations

import argparse
import os
import signal
import sys
from collections.abc import Iterator, Sequence
from contextlib import contextmanager
from fractions import Fraction
from itertools import count, islice

__all__ = ["note_g", "main"]

# Lovelace's table computes her B7 (modern B8), the fourth number printed.
_DEFAULT_COUNT = 4

_DESCRIPTION = """\
Print Bernoulli numbers as exact fractions, using the method of
Ada Lovelace's Note G (1843).

By default they are labelled B1, B3, B5, ... as Lovelace numbered them.
These are the numbers now usually called B2, B4, B6, ..."""


def note_g(how_many: int) -> list[Fraction]:
    """Return the first `how_many` Bernoulli numbers in Note G's sequence.

    These are Lovelace's B1, B3, B5, ..., or the modern B2, B4, B6, ...
    They are exact fractions, with no rounding.

    Raise ValueError if `how_many` is negative.

    >>> [str(b) for b in note_g(7)]
    ['1/6', '-1/30', '1/42', '-1/30', '5/66', '-691/2730', '7/6']
    >>> note_g(0)
    []
    >>> note_g(-1)
    Traceback (most recent call last):
        ...
    ValueError: how_many must be non-negative, not -1

    The results agree with the usual modern recurrence:

    >>> from math import factorial
    >>> def choose(n, k):
    ...     return factorial(n) // (factorial(k) * factorial(n - k))
    >>> modern = [Fraction(1)]
    >>> for m in range(1, 41):
    ...     total = sum(choose(m + 1, k) * modern[k] for k in range(m))
    ...     modern.append(-total / (m + 1))
    >>> note_g(20) == modern[2::2]
    True
    """
    if how_many < 0:
        raise ValueError(f"how_many must be non-negative, not {how_many}")
    return list(islice(_bernoulli_numbers(), how_many))


def _bernoulli_numbers() -> Iterator[Fraction]:
    """Yield B1, B3, B5, ... without end, each built from those before it.

    Note G finds B(2n-1) from the relation

        0 = A0 + A1*B1 + A3*B3 + ... + A(2n-3)*B(2n-3) + B(2n-1)

    where A0 comes from `_constant_term`, and the other coefficients come
    from `_coefficients`. For example:

        n = 1:  0 = -1/6 + B1                              so B1 = 1/6
        n = 2:  0 = -3/10 + 2*B1 + B3                      so B3 = -1/30
        n = 3:  0 = -5/14 + 3*B1 + 5*B3 + B5               so B5 = 1/42
        n = 4:  0 = -7/18 + 4*B1 + 14*B3 + (28/3)*B5 + B7  so B7 = -1/30

    The last of these is the calculation set out in Lovelace's table.

    As published, operation 4 of the table divides the wrong way round,
    giving (2n+1)/(2n-1) instead of (2n-1)/(2n+1). This is often called
    the first published computer bug. It is corrected here. Left in place,
    it would turn A0 into -9/14 and spoil the result for B7:

    >>> b1, b3, b5 = note_g(3)
    >>> misprinted_a0 = Fraction(-9, 14)
    >>> str(-(misprinted_a0 + 4 * b1 + 14 * b3 + Fraction(28, 3) * b5))
    '139/630'
    """
    earlier: list[Fraction] = []  # B1, B3, ..., B(2n-3)
    for n in count(1):
        # The products A1*B1, A3*B3, ..., A(2n-3)*B(2n-3).
        products = (a * b for a, b in zip(_coefficients(n), earlier))

        # B(2n-1) has a coefficient of 1, so it is what balances the sum.
        value = -sum(products, _constant_term(n))
        earlier.append(value)
        yield value


def _constant_term(n: int) -> Fraction:
    """Return A0 = -1/2 * (2n-1)/(2n+1).

    >>> str(_constant_term(4))
    '-7/18'
    """
    return Fraction(-(2 * n - 1), 2 * (2 * n + 1))


def _coefficients(n: int) -> Iterator[Fraction]:
    """Yield A1, A3, ..., A(2n-3), each built from the one before it.

    As in Note G, A1 = 2n/2 and, for odd k,

        A(k+2) = A(k) * (2n-k)(2n-k-1) / ((k+2)(k+3))

    >>> [str(a) for a in _coefficients(4)]
    ['4', '14', '28/3']
    >>> list(_coefficients(1))
    []

    In modern notation, A(k) is the binomial coefficient C(2n, k) divided
    by k+1:

    >>> from math import factorial
    >>> def choose(n, k):
    ...     return factorial(n) // (factorial(k) * factorial(n - k))
    >>> all(
    ...     list(_coefficients(n))
    ...     == [Fraction(choose(2 * n, k), k + 1)
    ...         for k in range(1, 2 * n - 1, 2)]
    ...     for n in range(1, 20)
    ... )
    True
    """
    coefficient = Fraction(n)  # A1 = 2n/2
    for k in range(1, 2 * n - 1, 2):
        yield coefficient
        coefficient *= Fraction(
            (2 * n - k) * (2 * n - k - 1),
            (k + 2) * (k + 3),
        )


def _equation(labels: Sequence[str]) -> str:
    """Write out the relation that determines the last number in `labels`.

    `labels` names every number up to and including that one, so it must
    not be empty.

    >>> _equation(["B1", "B3", "B5", "B7"])
    '0 = -7/18 + 4*B1 + 14*B3 + (28/3)*B5 + B7'
    """
    n = len(labels)
    terms = [str(_constant_term(n))]
    for a, label in zip(_coefficients(n), labels):
        factor = str(a) if a.denominator == 1 else f"({a})"
        terms.append(f"{factor}*{label}")
    terms.append(labels[-1])
    return "0 = " + " + ".join(terms)


def _non_negative_int(text: str) -> int:
    """Parse a command-line argument as an integer that is zero or more.

    >>> _non_negative_int("7")
    7
    >>> _non_negative_int("-1")
    Traceback (most recent call last):
        ...
    argparse.ArgumentTypeError: must be non-negative: '-1'
    >>> _non_negative_int("seven")
    Traceback (most recent call last):
        ...
    argparse.ArgumentTypeError: not an integer: 'seven'
    """
    try:
        value = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"not an integer: {text!r}") from None
    if value < 0:
        raise argparse.ArgumentTypeError(f"must be non-negative: {text!r}")
    return value


@contextmanager
def _unlimited_int_digits() -> Iterator[None]:
    """Temporarily lift Python's limit on converting large integers to text.

    Large Bernoulli numbers can exceed the default limit. The setting applies
    to the whole process, so the old value is restored afterwards.

    >>> with _unlimited_int_digits():
    ...     len(str(10**10000))
    10001
    """
    if not hasattr(sys, "set_int_max_str_digits"):
        yield  # This version of Python has no limit.
        return

    old_limit = sys.get_int_max_str_digits()
    sys.set_int_max_str_digits(0)
    try:
        yield
    finally:
        sys.set_int_max_str_digits(old_limit)


def _build_parser() -> argparse.ArgumentParser:
    """Describe the command-line interface."""
    # The label of the last number printed by default, in Lovelace's numbering.
    default_last = 2 * _DEFAULT_COUNT - 1
    parser = argparse.ArgumentParser(
        description=_DESCRIPTION,
        epilog=(
            "examples:\n"
            f"  %(prog)s             print B1 through B{default_last}\n"
            "  %(prog)s 7           print B1 through B13\n"
            "  %(prog)s --modern 7  print the same values as B2 through B14\n"
            "  %(prog)s --working   also show the equation behind each one\n"
            "\n"
            "Each number takes more work than the one before. Press Ctrl-C\n"
            "to stop a long run."
        ),
        # Keep the line breaks of the description and the examples.
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument(
        "how_many",
        metavar="COUNT",
        nargs="?",
        type=_non_negative_int,
        default=_DEFAULT_COUNT,
        help="how many Bernoulli numbers to print (default: %(default)s)",
    )
    parser.add_argument(
        "-m",
        "--modern",
        action="store_true",
        help="label the results B2, B4, B6, ... as is usual today",
    )
    parser.add_argument(
        "-w",
        "--working",
        action="store_true",
        help="before each result, show the equation that determines it",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> None:
    """Print Bernoulli numbers, taking arguments from `argv` or the command line.

    Each number is printed as soon as it has been computed.

    >>> main([])
    B1 = 1/6
    B3 = -1/30
    B5 = 1/42
    B7 = -1/30
    >>> main(["--modern", "2"])
    B2 = 1/6
    B4 = -1/30
    >>> main(["--working", "2"])
        0 = -1/6 + B1
    B1 = 1/6
        0 = -3/10 + 2*B1 + B3
    B3 = -1/30

    The equations use the same labels as the results:

    >>> main(["--modern", "--working", "2"])
        0 = -1/6 + B2
    B2 = 1/6
        0 = -3/10 + 2*B2 + B4
    B4 = -1/30

    Both options have short forms, which can be combined:

    >>> main(["-mw", "1"])
        0 = -1/6 + B2
    B2 = 1/6
    >>> main(["0"])

    The equals signs line up when the labels differ in length:

    >>> main(["--modern", "5"])
    B2  = 1/6
    B4  = -1/30
    B6  = 1/42
    B8  = -1/30
    B10 = 5/66
    """
    args = _build_parser().parse_args(argv)

    first_index = 2 if args.modern else 1
    indices = range(first_index, first_index + 2 * args.how_many, 2)
    width = len(str(indices[-1])) if indices else 0  # Widest index.
    labels: list[str] = []
    with _unlimited_int_digits():
        # The finite range goes first so that zip stops without computing
        # one number too many.
        for index, value in zip(indices, _bernoulli_numbers()):
            labels.append(f"B{index}")
            if args.working:
                print(f"    {_equation(labels)}")
            print(f"B{index:<{width}} = {value}", flush=True)


def _run() -> int:
    """Run `main` as a script and return the process exit status."""
    try:
        try:
            main()
        finally:
            # --help exits from inside argparse with its text still buffered.
            # Flush here so that a closed pipe is handled below.
            if sys.stdout is not None:
                sys.stdout.flush()
    except KeyboardInterrupt:
        # Stop quietly if a long run is interrupted, returning the status
        # that shells conventionally report for this signal.
        return 128 + signal.SIGINT
    except BrokenPipeError:
        # The reader (such as `head`) has closed the pipe. Point stdout at
        # devnull so that the final flush on exit doesn't fail as well.
        devnull = os.open(os.devnull, os.O_WRONLY)
        os.dup2(devnull, sys.stdout.fileno())
        os.close(devnull)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(_run())
