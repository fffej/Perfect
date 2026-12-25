"""Generate random moons and print them as small text descriptions."""

from __future__ import annotations

import argparse
import random
from collections.abc import Sequence
from dataclasses import dataclass
from typing import Final, Literal, cast, get_args

__all__ = [
    "BAR_CHAR",
    "DEFAULT_COUNT",
    "MAX_SIZE",
    "MIN_SIZE",
    "Moon",
    "Mood",
    "format_moons",
    "main",
    "make_moon",
    "make_moons",
]

Mood = Literal["shy", "loud", "sleepy", "suspicious", "hopeful"]

STARTS: Final[tuple[str, ...]] = ("Vel", "Or", "Ka", "Mun", "Ith", "Bo")
ENDS: Final[tuple[str, ...]] = ("ara", "ix", "o", "une", "eth", "py")
MOODS: Final[tuple[Mood, ...]] = cast(tuple[Mood, ...], get_args(Mood))
MIN_SIZE: Final[int] = 1
MAX_SIZE: Final[int] = 9
DEFAULT_COUNT: Final[int] = 5
BAR_CHAR: Final[str] = "#"

_MOOD_SET: Final[frozenset[str]] = frozenset(MOODS)
_SHARED_RNG: Final[random.Random] = random.Random()


def _resolve_rng(rng: random.Random | None) -> random.Random:
    """Return `rng`, or the shared module-level generator if it is None."""
    if rng is None:
        return _SHARED_RNG
    if not isinstance(rng, random.Random):
        raise TypeError(f"rng must be a random.Random, got {type(rng).__name__}")
    return rng


def _require_int(value: object, field: str) -> int:
    """Return `value` if it is an int (and not a bool), otherwise raise TypeError."""
    if isinstance(value, bool) or not isinstance(value, int):
        raise TypeError(f"{field} must be an int, got {type(value).__name__}")
    return value


def _require_in_range(value: object, field: str, low: int, high: int) -> int:
    """Return `value` if it is an int within [low, high], otherwise raise an error."""
    number = _require_int(value, field)
    if not low <= number <= high:
        raise ValueError(f"{field} must be between {low} and {high}, got {number}")
    return number


def _require_non_negative(value: object, field: str) -> int:
    """Return `value` if it is a non-negative int, otherwise raise an error."""
    number = _require_int(value, field)
    if number < 0:
        raise ValueError(f"{field} must be non-negative, got {number}")
    return number


def _require_non_empty_str(value: object, field: str) -> str:
    """Return `value` if it is a non-empty str, otherwise raise an error."""
    if not isinstance(value, str):
        raise TypeError(f"{field} must be a str, got {type(value).__name__}")
    if not value:
        raise ValueError(f"{field} must be a non-empty string")
    return value


def _require_mood(value: object) -> Mood:
    """Return `value` if it is one of MOODS, otherwise raise an error."""
    if not isinstance(value, str):
        raise TypeError(f"mood must be a str, got {type(value).__name__}")
    if value not in _MOOD_SET:
        raise ValueError(f"mood must be one of {MOODS}, got {value!r}")
    return cast(Mood, value)


@dataclass(frozen=True, slots=True)
class Moon:
    """A named moon with a mood and a size from MIN_SIZE to MAX_SIZE."""

    name: str
    mood: Mood
    size: int

    def __post_init__(self) -> None:
        _require_non_empty_str(self.name, "name")
        _require_mood(self.mood)
        _require_in_range(self.size, "size", MIN_SIZE, MAX_SIZE)

    @property
    def title(self) -> str:
        """Return the one-line title for this moon."""
        return f"{self.name} is a {self.mood} moon"

    def render(self) -> str:
        """Return a two-line description with the size bar centered under the title."""
        title = self.title
        bar = f"({BAR_CHAR * self.size})"
        indent = " " * max(0, (len(title) - len(bar)) // 2)
        return f"{title}\n{indent}{bar}"


def _make_name(rng: random.Random) -> str:
    """Return a random moon name built from the STARTS and ENDS syllables."""
    return rng.choice(STARTS) + rng.choice(ENDS)


def make_moon(rng: random.Random | None = None) -> Moon:
    """Return a randomly generated Moon."""
    rng = _resolve_rng(rng)
    # Draw order is fixed so that a given seed always yields the same moons.
    return Moon(
        name=_make_name(rng),
        mood=rng.choice(MOODS),
        size=rng.randint(MIN_SIZE, MAX_SIZE),
    )


def make_moons(count: int, rng: random.Random | None = None) -> list[Moon]:
    """Return a list of `count` randomly generated Moons."""
    number = _require_non_negative(count, "count")
    rng = _resolve_rng(rng)
    return [make_moon(rng) for _ in range(number)]


def format_moons(moons: Sequence[Moon]) -> str:
    """Return the moons rendered as text, separated by blank lines."""
    return "\n\n".join(moon.render() for moon in moons)


def main(count: int = DEFAULT_COUNT, rng: random.Random | None = None) -> None:
    """Print `count` random moons, separated by blank lines."""
    moons = make_moons(count, rng)
    if moons:
        print(format_moons(moons))


def _non_negative_int(value: str) -> int:
    """Parse a command-line argument as a non-negative integer."""
    try:
        number = int(value)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid int value: {value!r}") from None
    if number < 0:
        raise argparse.ArgumentTypeError(f"must be non-negative, got {number}")
    return number


def _build_parser() -> argparse.ArgumentParser:
    """Return the command-line argument parser."""
    parser = argparse.ArgumentParser(
        description="Print random moons, each with a mood and a size bar."
    )
    parser.add_argument(
        "-n",
        "--count",
        type=_non_negative_int,
        default=DEFAULT_COUNT,
        metavar="N",
        help="number of moons to print (default: %(default)s)",
    )
    parser.add_argument(
        "--seed",
        type=int,
        default=None,
        metavar="SEED",
        help="seed for reproducible output (default: random)",
    )
    return parser


def _cli(argv: Sequence[str] | None = None) -> int:
    """Parse arguments, print the requested moons, and return an exit status."""
    args = _build_parser().parse_args(argv)
    # random.Random(None) seeds from OS entropy, so no branch is needed.
    main(args.count, random.Random(args.seed))
    return 0


if __name__ == "__main__":
    raise SystemExit(_cli())
