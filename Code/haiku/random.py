"""Generate random moons and print them as small text descriptions."""

from __future__ import annotations

import argparse
import random
import sys
from collections.abc import Sequence
from dataclasses import dataclass
from typing import Final, Literal, TextIO, TypeVar, cast, get_args

__all__ = [
    "BAR_CHAR",
    "DEFAULT_COUNT",
    "MAX_SIZE",
    "MIN_SIZE",
    "MOODS",
    "Mood",
    "Moon",
    "format_moons",
    "main",
    "make_moon",
    "make_moons",
]

T = TypeVar("T")

Mood = Literal["shy", "loud", "sleepy", "suspicious", "hopeful"]

STARTS: Final[tuple[str, ...]] = ("Vel", "Or", "Ka", "Mun", "Ith", "Bo")
ENDS: Final[tuple[str, ...]] = ("ara", "ix", "o", "une", "eth", "py")
MOODS: Final[tuple[Mood, ...]] = get_args(Mood)
MIN_SIZE: Final[int] = 1
MAX_SIZE: Final[int] = 9
DEFAULT_COUNT: Final[int] = 5
BAR_CHAR: Final[str] = "#"

_MOOD_SET: Final[frozenset[str]] = frozenset(MOODS)
_SHARED_RNG: Final[random.Random] = random.Random()


def _require_type(value: object, kind: type[T], field: str) -> T:
    """Return `value` narrowed to `kind`, or raise TypeError."""
    if not isinstance(value, kind):
        raise TypeError(f"{field} must be {kind.__name__}, got {type(value).__name__}")
    return value


def _require_int(
    value: object,
    field: str,
    low: int | None = None,
    high: int | None = None,
) -> int:
    """Return `value` if it is an int (not a bool) within the optional bounds."""
    # bool is a subclass of int, so it must be rejected explicitly.
    if isinstance(value, bool) or not isinstance(value, int):
        raise TypeError(f"{field} must be int, got {type(value).__name__}")
    if low is not None and value < low:
        raise ValueError(f"{field} must be at least {low}, got {value}")
    if high is not None and value > high:
        raise ValueError(f"{field} must be at most {high}, got {value}")
    return value


def _require_name(value: object) -> str:
    """Return `value` if it is a non-blank str."""
    name = _require_type(value, str, "name")
    if not name.strip():
        raise ValueError("name must be a non-empty string")
    return name


def _require_mood(value: object) -> Mood:
    """Return `value` if it is one of MOODS."""
    mood = _require_type(value, str, "mood")
    if mood not in _MOOD_SET:
        raise ValueError(f"mood must be one of {MOODS}, got {mood!r}")
    return cast(Mood, mood)


def _resolve_rng(rng: random.Random | None) -> random.Random:
    """Return `rng`, or the shared module-level generator if it is None."""
    if rng is None:
        return _SHARED_RNG
    return _require_type(rng, random.Random, "rng")


@dataclass(frozen=True, slots=True)
class Moon:
    """An immutable moon with a name, a mood, and a size from MIN_SIZE to MAX_SIZE."""

    name: str
    mood: Mood
    size: int

    def __post_init__(self) -> None:
        _require_name(self.name)
        _require_mood(self.mood)
        _require_int(self.size, "size", MIN_SIZE, MAX_SIZE)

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
    """Return a random moon name built from one start and one end syllable."""
    return rng.choice(STARTS) + rng.choice(ENDS)


def make_moon(rng: random.Random | None = None) -> Moon:
    """Return a randomly generated Moon.

    Values are drawn in a fixed order (name, mood, size), so a seeded
    generator always produces the same moon. Without `rng`, the shared
    module-level generator is used and results are not reproducible.
    """
    rng = _resolve_rng(rng)
    return Moon(
        name=_make_name(rng),
        mood=rng.choice(MOODS),
        size=rng.randint(MIN_SIZE, MAX_SIZE),
    )


def make_moons(
    count: int = DEFAULT_COUNT,
    rng: random.Random | None = None,
) -> list[Moon]:
    """Return a list of `count` randomly generated Moons."""
    number = _require_int(count, "count", low=0)
    rng = _resolve_rng(rng)
    return [make_moon(rng) for _ in range(number)]


def format_moons(moons: Sequence[Moon]) -> str:
    """Return the moons rendered as text, separated by blank lines."""
    return "\n\n".join(moon.render() for moon in moons)


def main(
    count: int = DEFAULT_COUNT,
    rng: random.Random | None = None,
    out: TextIO | None = None,
) -> None:
    """Write `count` random moons to `out` (default: stdout), separated by blank lines.

    Writes nothing when `count` is 0.
    """
    text = format_moons(make_moons(count, rng))
    if text:
        # Compare against None rather than relying on truthiness of the stream.
        print(text, file=out if out is not None else sys.stdout)


def _non_negative_int(text: str) -> int:
    """Parse a command-line argument as a non-negative integer."""
    try:
        number = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError(f"invalid int value: {text!r}") from None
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
    # random.Random(None) seeds from OS entropy, so no special case is needed.
    main(count=args.count, rng=random.Random(args.seed))
    return 0


if __name__ == "__main__":
    raise SystemExit(_cli())
