"""Ada Lovelace's Note G (1843): Bernoulli numbers for the Analytical Engine.

Ada's Note G labels the numbers with odd subscripts: B_1 = 1/6, B_3 = -1/30,
B_5 = 1/42, and so on. These are the standard Bernoulli numbers B_2, B_4, B_6,
... under the modern convention. This script uses exact rational arithmetic
so the results carry no floating-point error.
"""

import sys
from fractions import Fraction
from math import comb


def note_g(n):
    """Return the first n even-index Bernoulli numbers B_2, B_4, ..., B_{2n}.

    Uses the recurrence sum_{j=0}^{m} C(m+1, j) * B_j = 0 for m >= 1, with B_0 = 1.
    """
    if n < 0:
        raise ValueError("n must be non-negative")
    B = [Fraction(1)]  # B_0
    for m in range(1, 2 * n + 1):
        s = sum(comb(m + 1, j) * B[j] for j in range(m))
        B.append(-s / (m + 1))
    return B[2::2]


def main(argv):
    n = int(argv[1]) if len(argv) > 1 else 4
    for i, value in enumerate(note_g(n)):
        # Ada's labelling: the i-th result is her B_{2i+1}, the standard B_{2i+2}.
        print(f"B_{2 * i + 1} = {value}  (~{float(value):.6f})")


if __name__ == "__main__":
    main(sys.argv)
