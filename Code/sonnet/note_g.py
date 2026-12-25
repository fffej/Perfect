#!/usr/bin/env python3
"""Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine.

Bernoulli numbers are fractions that turn up throughout mathematics, for
example in formulas for sums of powers. In Note G, Lovelace set out a table
showing how Charles Babbage's Analytical Engine, which was designed but never
finished, could compute one of them from the earlier ones. This program uses
the same mathematical method, without following her table step by step, and
prints the results as exact fractions. It also corrects a well-known misprint
in the table, in which one division is written the wrong way round.

Lovelace numbered these differently from the way we do today:

    Lovelace's label    B1     B3     B5     B7
    Modern label        B2     B4     B6     B8
    Value              1/6  -1/30   1/42  -1/30

Her table computes the last of these, B7. This program uses her labels unless
you ask for modern ones with --modern. Her sequence leaves out today's B0 and
B1, and also B3, B5, B7, ..., which are all zero.

Usage (requires Python 3.8 or later, and only the standard library):

    python3 <this file>               # print the first four numbers
    python3 <this file> 10            # print the first ten
    python3 <this file> --modern      # label them B2, B4, B6, B8
    python3 <this file> --working     # show how each one is found
    python3 <this file> --help        # list the options, with examples
    python3 -m doctest -v <this file> # check the examples in the docstrings

Running the program with no arguments does the same as this:

>>> main([])
B1 = 1/6
B3 = -1/30
B5 = 1/42
B7 = -1/30

Running `python3 <this file> --working 2` does the same as this:

>>> main(["--working", "2"])
    0 = -1/6 + B1
B1 = 1/6
<BLANKLINE>
    0 = -3/10 + 2*B1 + B3
    0 = -3/10 + 2*(1/6) + B3
    0 = -3/10 + 1/3 + B3
    0 = 1/30 + B3
B3 = -1/30

To see one of these numbers at work, add up the fourth powers of the whole
numbers from 1 to n. This can be done one term at a time, or all at once with
the formula

    n**5/5 + n**4/2 + n**3/3 + B3*n

Here B3 is -1/30, the second number in Lovelace's sequence. Both ways give the
same total for every n from 0 to 100:

>>> _, b3 = note_g(2)
>>> def shortcut(n):
...     return (Fraction(n**5, 5) + Fraction(n**4, 2) + Fraction(n**3, 3)
...             + b3 * n)
>>> all(sum(k**4 for k in range(1, n + 1)) == shortcut(n) for n in range(101))
True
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
    """Return the first `how_many` numbers in Note G's sequence, exactly.

    The list holds Lovelace's B1, B3, B5, ... in that order, so the item at
    index i is her B(2i+1), or B(2i+2) in modern numbering.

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

    >>> from math import comb, prod
    >>> modern = [Fraction(1)]
    >>> for m in range(1, 41):
    ...     total = sum(comb(m + 1, k) * modern[k] for k in range(m))
    ...     modern.append(-total / (m + 1))
    >>> note_g(20) == modern[2::2]
    True

    Their denominators also obey the von Staudt-Clausen theorem. The one for
    modern B(m), with m even, is the product of the primes p for which p-1
    divides m:

    >>> primes = [p for p in range(2, 42) if all(p % d for d in range(2, p))]
    >>> all(
    ...     b.denominator == prod(p for p in primes if m % (p - 1) == 0)
    ...     for m, b in zip(range(2, 41, 2), note_g(20))
    ... )
    True
    """
    if how_many < 0:
        raise ValueError(f"how_many must be non-negative, not {how_many}")
    return list(islice(_bernoulli_numbers(), how_many))


def _bernoulli_numbers() -> Iterator[Fraction]:
    """Yield B1, B3, B5, ... without end, each built from those before it.

    Note G finds B(2n-1) from the relation

        0 = A0 + A1*B1 + A3*B3 + ... + A(2n-3)*B(2n-3) + B(2n-1)

    where the A's are fractions that depend only on n. Every term but the
    last is therefore already known.

    For n = 1 to 4, the relation reads:

    >>> names = ["B1", "B3", "B5", "B7"]
    >>> for n in range(1, 5):
    ...     print(_equation(names[:n]))
    0 = -1/6 + B1
    0 = -3/10 + 2*B1 + B3
    0 = -5/14 + 3*B1 + 5*B3 + B5
    0 = -7/18 + 4*B1 + 14*B3 + (28/3)*B5 + B7

    Solving these in turn gives B1 = 1/6, B3 = -1/30, B5 = 1/42 and
    B7 = -1/30. The last is the calculation set out in Lovelace's table.

    As published, operation 4 of the table divides the wrong way round,
    giving (2n+1)/(2n-1) instead of (2n-1)/(2n+1). This error is often
    called the first published computer bug. It is corrected here. Left in
    place, it would turn A0 into -9/14 and spoil the result for B7:

    >>> b1, b3, b5 = note_g(3)
    >>> known_terms = 4 * b1 + 14 * b3 + Fraction(28, 3) * b5
    >>> correct_a0, misprinted_a0 = Fraction(-7, 18), Fraction(-9, 14)
    >>> str(-(correct_a0 + known_terms))
    '-1/30'
    >>> str(-(misprinted_a0 + known_terms))
    '139/630'
    """
    earlier: list[Fraction] = []  # B1, B3, ..., B(2n-3)
    for n in count(1):
        # B(2n-1) has a coefficient of 1, so it is what balances the sum.
        value = -_sum_of_known_terms(n, earlier)
        earlier.append(value)
        yield value


def _sum_of_known_terms(n: int, earlier: Sequence[Fraction]) -> Fraction:
    """Return A0 + A1*B1 + ... + A(2n-3)*B(2n-3).

    `earlier` must hold exactly B1, B3, ..., B(2n-3).

    >>> str(_sum_of_known_terms(4, note_g(3)))
    '1/30'
    """
    # zip would silently drop terms if the lengths did not match.
    assert len(earlier) == n - 1, "need every earlier number"
    terms = (a * b for a, b in zip(_coefficients(n), earlier))
    return sum(terms, _constant_term(n))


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

    In modern notation, A(k) is the binomial coefficient C(2n, k) divided
    by k+1:

    >>> from math import comb
    >>> all(
    ...     list(_coefficients(n))
    ...     == [Fraction(comb(2 * n, k), k + 1)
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


def _equation(
    labels: Sequence[str],
    known: Sequence[Fraction] = (),
    *,
    multiplied: bool = False,
) -> str:
    """Write out the relation that determines the last number in `labels`.

    `labels` must name every number up to and including that one. If the
    values of all the earlier numbers are given in `known`, write them in
    place of their names. If `multiplied` is also true, write each product
    of a coefficient and a value as a single fraction.

    >>> _equation(["B1", "B3", "B5", "B7"])
    '0 = -7/18 + 4*B1 + 14*B3 + (28/3)*B5 + B7'
    >>> _equation(["B1", "B3", "B5"], note_g(2))
    '0 = -5/14 + 3*(1/6) + 5*(-1/30) + B5'
    >>> _equation(["B1", "B3", "B5"], note_g(2), multiplied=True)
    '0 = -5/14 + 1/2 + (-1/6) + B5'
    """
    n = len(labels)
    assert not known or len(known) == n - 1, "need every earlier value or none"
    terms = [str(_constant_term(n))]
    for i, a in enumerate(_coefficients(n)):
        factor = str(a) if a.denominator == 1 else f"({a})"
        if not known:
            terms.append(f"{factor}*{labels[i]}")
        elif multiplied:
            product = a * known[i]
            terms.append(f"({product})" if product < 0 else str(product))
        else:
            terms.append(f"{factor}*({known[i]})")
    terms.append(labels[-1])
    return "0 = " + " + ".join(terms)


def _print_working(labels: Sequence[str], values: Sequence[Fraction]) -> None:
    """Show the steps that lead to the last number in `labels`.

    `values` holds the value of every number named in `labels`.

    The first step is the equation written with names. If there are earlier
    numbers, three more steps follow: their values are filled in, each
    product is worked out, and then the known terms are added up.

    >>> _print_working(["B1"], note_g(1))
        0 = -1/6 + B1
    >>> _print_working(["B1", "B3", "B5"], note_g(3))
        0 = -5/14 + 3*B1 + 5*B3 + B5
        0 = -5/14 + 3*(1/6) + 5*(-1/30) + B5
        0 = -5/14 + 1/2 + (-1/6) + B5
        0 = -1/42 + B5
    """
    *earlier, value = values
    steps = [_equation(labels)]
    if earlier:
        steps.append(_equation(labels, earlier))
        steps.append(_equation(labels, earlier, multiplied=True))
        # The known terms and the new number add up to zero.
        steps.append(f"0 = {-value} + {labels[-1]}")
    for step in steps:
        print(f"    {step}")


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
            f"  %(prog)s              print B1 through B{default_last}\n"
            "  %(prog)s 7            print B1 through B13\n"
            "  %(prog)s --modern 7   print the same values as B2 through B14\n"
            "  %(prog)s --working 3  show how the first three are found\n"
            "  %(prog)s -mw 2        show the working with modern labels\n"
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
        help="show the steps of the calculation before each result",
    )
    return parser


def main(argv: Sequence[str] | None = None) -> None:
    """Print Bernoulli numbers, taking arguments from `argv` or the command line.

    Each number is printed as soon as it has been computed.

    With the working shown, a blank line separates one number from the next.
    The short options can be combined:

    >>> main(["-mw", "2"])
        0 = -1/6 + B2
    B2 = 1/6
    <BLANKLINE>
        0 = -3/10 + 2*B2 + B4
        0 = -3/10 + 2*(1/6) + B4
        0 = -3/10 + 1/3 + B4
        0 = 1/30 + B4
    B4 = -1/30

    Asking for no numbers prints nothing:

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
    # The last label is the longest.
    width = len(f"B{indices[-1]}") if indices else 0
    labels: list[str] = []
    values: list[Fraction] = []
    with _unlimited_int_digits():
        # The finite range goes first so that zip stops without computing
        # one number too many.
        for index, value in zip(indices, _bernoulli_numbers()):
            label = f"B{index}"
            labels.append(label)
            values.append(value)
            if args.working:
                if index > first_index:
                    print()
                _print_working(labels, values)
            print(f"{label:<{width}} = {value}", flush=True)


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
        # The status that shells conventionally report for this signal.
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
