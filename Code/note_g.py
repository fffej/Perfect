"""Ada Lovelace's Note G (1843): Bernoulli numbers for the Analytical Engine.

Ada's Note G labels the numbers with odd subscripts: B_1 = 1/6, B_3 = -1/30,
B_5 = 1/42, and so on. These are the standard Bernoulli numbers B_2, B_4, B_6,
... under the modern convention. This script computes them with exact rational
arithmetic, so the results carry no floating-point error.
"""

import argparse
from fractions import Fraction
from math import comb


def bernoulli_up_to(m_max: int) -> list[Fraction]:
    """Return [B_0, B_1, ..., B_{m_max}] as exact Fractions.

    Uses sum_{j=0}^{m} C(m+1, j) * B_j = 0 for m >= 1, with B_0 = 1.
    This convention gives B_1 = -1/2. The even-indexed values, which are
    the ones Note G uses, are the same under every convention.
    """
    if m_max < 0:
        raise ValueError("m_max must be non-negative")
    B = [Fraction(1)]
    for m in range(1, m_max + 1):
        s = sum(comb(m + 1, j) * B[j] for j in range(m))
        B.append(-s / (m + 1))
    return B


def note_g(n: int) -> list[Fraction]:
    """Return the first n even-index Bernoulli numbers B_2, B_4, ..., B_{2n}."""
    if n < 0:
        raise ValueError("n must be non-negative")
    return bernoulli_up_to(2 * n)[2::2]


def main(argv=None) -> None:
    parser = argparse.ArgumentParser(
        description="Print the Bernoulli numbers from Ada Lovelace's Note G."
    )
    parser.add_argument(
        "n",
        nargs="?",
        type=int,
        default=4,
        help="how many values to print (default: 4)",
    )
    args = parser.parse_args(argv)
    if args.n < 0:
        parser.error("n must be non-negative")

    for i, value in enumerate(note_g(args.n)):
        ada_index = 2 * i + 1      # Ada's subscript in Note G
        std_index = 2 * i + 2      # standard modern subscript
        print(
            f"Ada B_{ada_index} = standard B_{std_index} = {value}"
            f"  (~{float(value):.6f})"
        )


if __name__ == "__main__":
    main()
