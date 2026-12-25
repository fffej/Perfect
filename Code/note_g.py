"""Ada Lovelace's Note G (1843): Bernoulli numbers for the Analytical Engine.

Note G labels the numbers with odd subscripts: B_1 = 1/6, B_3 = -1/30,
B_5 = 1/42, and so on. Under the modern convention these are B_2, B_4, B_6,
and so on. This script computes them with exact rational arithmetic, so the
results carry no floating-point error.
"""

import argparse
from fractions import Fraction
from math import comb


def bernoulli_up_to(m_max: int) -> list[Fraction]:
    """Return [B_0, B_1, ..., B_{m_max}] as exact Fractions.

    Uses the recurrence sum_{j=0}^{m} C(m+1, j) * B_j = 0 for m >= 1, with
    B_0 = 1. This convention gives B_1 = -1/2. The even-indexed values, which
    Note G uses, are the same under every convention.
    """
    if m_max < 0:
        raise ValueError("m_max must be non-negative")
    b = [Fraction(1)]
    for m in range(1, m_max + 1):
        total = sum(comb(m + 1, j) * b[j] for j in range(m))
        b.append(-total / (m + 1))
    return b


def note_g(n: int) -> list[Fraction]:
    """Return the first n Note G values, i.e. B_2, B_4, ..., B_{2n}."""
    if n < 0:
        raise ValueError("n must be non-negative")
    return bernoulli_up_to(2 * n)[2::2]


def non_negative_int(text: str) -> int:
    value = int(text)
    if value < 0:
        raise argparse.ArgumentTypeError("must be non-negative")
    return value


def main(argv=None) -> None:
    parser = argparse.ArgumentParser(
        description="Print the Bernoulli numbers from Ada Lovelace's Note G."
    )
    parser.add_argument(
        "n",
        nargs="?",
        type=non_negative_int,
        default=4,
        help="how many values to print (default: 4)",
    )
    args = parser.parse_args(argv)

    for i, value in enumerate(note_g(args.n)):
        ada_index = 2 * i + 1  # Ada's subscript in Note G
        std_index = 2 * i + 2  # standard modern subscript
        print(
            f"Ada B_{ada_index} = standard B_{std_index} = {value}"
            f"  (~{float(value):.6f})"
        )


if __name__ == "__main__":
    main()
