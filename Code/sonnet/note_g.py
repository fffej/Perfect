"""Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine."""

from fractions import Fraction


def note_g(n):
    """Return the first n Bernoulli numbers in Lovelace's numbering.

    Her B1, B3, B5, ... are the modern B2, B4, B6, ...

    Each new number comes from the earlier ones using the relation

        0 = A0 + A1*B1 + A3*B3 + ... + B(2k-1)

    where
        A0 = -1/2 * (2k-1)/(2k+1)
        A1 = 2k/2
        A3 = 2k(2k-1)(2k-2) / (2*3*4), and so on.

    Fractions keep the results exact, with no floating-point rounding.
    """
    bernoulli = []
    for k in range(1, n + 1):
        total = Fraction(-(2 * k - 1), 2 * (2 * k + 1))  # A0
        coefficient = Fraction(2 * k, 2)  # A1

        for j, previous in enumerate(bernoulli, start=1):
            total += coefficient * previous

            # Turn A(2j-1) into A(2j+1) for the next term.
            top = 2 * k - 2 * j
            coefficient *= Fraction(
                top * (top + 1),
                (2 * j + 1) * (2 * j + 2),
            )

        bernoulli.append(-total)
    return bernoulli


def main():
    for k, value in enumerate(note_g(4), start=1):
        print(f"B{2 * k - 1} = {value}  ({float(value):.6f})")


if __name__ == "__main__":
    main()
