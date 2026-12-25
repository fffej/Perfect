from __future__ import annotations

import argparse
import random

__all__ = ["Moon", "make_moon", "make_moons", "main"]

STARTS = ("Vel", "Or", "Ka", "Mun", "Ith", "Bo")
ENDS = ("ara", "ix", "o", "une", "eth", "py")
MOODS = ("shy", "loud", "sleepy", "suspicious", "hopeful")
MIN_SIZE = 1
MAX_SIZE = 9

_DEFAULT_RNG = random.Random()


@dataclass(frozen=True)
class Moon:
    name: str
    mood: str
    size: int

    def __post_init__(self) -> None:
        if self.mood not in MOODS:
            raise ValueError(f"mood must be one of {MOODS}, got {self.mood!r}")
        if not MIN_SIZE <= self.size <= MAX_SIZE:
            raise ValueError(
                f"size must be between {MIN_SIZE} and {MAX_SIZE}, got {self.size}"
            )

    def render(self) -> str:
        """Return a two-line description with the size bar centered."""
        indent = " " * ((MAX_SIZE - self.size) // 2)
        bar = "#" * self.size
        return f"{self.name} is a {self.mood} moon\n{indent}({bar})"


def make_moon(rng: random.Random | None = None) -> Moon:
    """Return a randomly generated Moon."""
    if rng is None:
        rng = _DEFAULT_RNG
    name = rng.choice(STARTS) + rng.choice(ENDS)
    mood = rng.choice(MOODS)
    size = rng.randint(MIN_SIZE, MAX_SIZE)
    return Moon(name, mood, size)


def make_moons(count: int, rng: random.Random | None = None) -> list[Moon]:
    """Return a list of `count` randomly generated Moons."""
    if count < 0:
        raise ValueError(f"count must be non-negative, got {count}")
    return [make_moon(rng) for _ in range(count)]


def main(count: int = 5, rng: random.Random | None = None) -> None:
    """Print `count` random moons."""
    for moon in make_moons(count, rng):
        print(moon.render())


def _cli(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description="Print random moons.")
    parser.add_argument(
        "-n", "--count", type=int, default=5,
        help="number of moons to print (default: %(default)s)",
    )
    parser.add_argument(
        "--seed", type=int, default=None,
        help="seed for reproducible output",
    )
    args = parser.parse_args(argv)
    if args.count < 0:
        parser.error(f"count must be non-negative, got {args.count}")
    rng = random.Random(args.seed) if args.seed is not None else None
    main(args.count, rng)


if __name__ == "__main__":
    _cli()
