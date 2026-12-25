"""Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine."""

import argparse
from fractions import Fraction


def note_g(count: int) -> list[Fraction]:
    """Return the first `count` Bernoulli numbers in Lovelace's numbering.

    Her B1, B3, B5, ... are the modern B2, B4, B6, ...

    For n = 1, 2, 3, ..., each new number B(2n-1) comes from the earlier
    ones using the relation

        0 = A0 + A1*B1 + A3*B3 + ... + B(2n-1)

    where
        A0 = -1/2 * (2n-1)/(2n+1)
        A1 = 2n/2
        A3 = 2n(2n-1)(2n-2) / (2*3*4), and so on.

    Fractions keep the results exact, with no floating-point rounding.
    """
    if count < 0:
        raise ValueError("count must be non-negative")

    bernoulli: list[Fraction] = []
    for n in range(1, count + 1):
        total = Fraction(-(2 * n - 1), 2 * (2 * n + 1))  # A0
        coefficient = Fraction(n)  # A1 = 2n/2

        for j, previous in enumerate(bernoulli, start=1):
            total += coefficient * previous

            # Turn A(2j-1) into A(2j+1) for the next term.
            remaining = 2 * n - 2 * j
            coefficient *= Fraction(
                (remaining + 1) * remaining,
                (2 * j + 1) * (2 * j + 2),
            )

        # B(2n-1) has a coefficient of 1, so it is what balances the sum.
        bernoulli.append(-total)
    return bernoulli


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "count",
        nargs="?",
        type=int,
        default=4,
        help="how many Bernoulli numbers to print (default: %(default)s, "
        "which ends at B7, the one Lovelace's program targets)",
    )
    args = parser.parse_args()
    if args.count < 0:
        parser.error("count must be non-negative")

    for n, value in enumerate(note_g(args.count), start=1):
        print(f"B{2 * n - 1} = {value}")


if __name__ == "__main__":
    main()
