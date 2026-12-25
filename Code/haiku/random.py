"""Generate random moons and print them as small text descriptions."""

from __future__ import annotations

import argparse
import random
from collections.abc import Sequence
from dataclasses import dataclass
from typing import Final, Literal, get_args

__all__ = ["Moon", "make_moon", "make_moons", "format_moons", "main"]

Mood = Literal["shy", "loud", "sleepy", "suspicious", "hopeful"]

STARTS: Final[tuple[str, ...]] = ("Vel", "Or", "Ka", "Mun", "Ith", "Bo")
ENDS: Final[tuple[str, ...]] = ("ara", "ix", "o", "une", "eth", "py")
MOODS: Final[tuple[Mood, ...]] = get_args(Mood)
MIN_SIZE: Final[int] = 1
MAX_SIZE: Final[int] = 9
DEFAULT_COUNT: Final[int] = 5

_DEFAULT_RNG: Final = random.Random()


@dataclass(frozen=True, slots=True)
class Moon:
    name: str
    mood: Mood
    size: int

    def __post_init__(self) -> None:
        if not isinstance(self.name, str) or not self.name:
            raise ValueError(f"name must be a non-empty string, got {self.name!r}")
        if self.mood not in MOODS:
            raise ValueError(f"mood must be one of {MOODS}, got {self.mood!r}")
        if isinstance(self.size, bool) or not isinstance(self.size, int):
            raise TypeError(f"size must be an int, got {type(self.size).__name__}")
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
    if rng is None:
        rng = _DEFAULT_RNG
    return [make_moon(rng) for _ in range(count)]


def format_moons(moons: Sequence[Moon]) -> str:
    """Return the moons rendered as text, separated by blank lines."""
    return "\n\n".join(moon.render() for moon in moons)


def main(count: int = DEFAULT_COUNT, rng: random.Random | None = None) -> None:
    """Print `count` random moons, separated by blank lines."""
    print(format_moons(make_moons(count, rng)))


def _non_negative_int(value: str) -> int:
    try:
        number = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid int value: {value!r}") from None
    if number < 0:
        raise argparse.ArgumentTypeError(f"must be non-negative, got {number}")
    return number


def _cli(argv: list[str] | None = None) -> None:
    parser = argparse.ArgumentParser(description="Print random moons.")
    parser.add_argument(
        "-n",
        "--count",
        type=_non_negative_int,
        default=DEFAULT_COUNT,
        help="number of moons to print (default: %(default)s)",
    )
    parser.add_argument(
        "--seed",
        type=int,
        default=None,
        help="seed for reproducible output",
    )
    args = parser.parse_args(argv)
    rng = random.Random(args.seed) if args.seed is not None else None
    main(args.count, rng)


if __name__ == "__main__":
    _cli()
