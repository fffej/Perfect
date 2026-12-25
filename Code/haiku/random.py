import random
from dataclasses import dataclass
from typing import Optional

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
        if not MIN_SIZE <= self.size <= MAX_SIZE:
            raise ValueError(
                f"size must be between {MIN_SIZE} and {MAX_SIZE}, got {self.size}"
            )

    def render(self) -> str:
        """Return a two-line string describing the moon, with its bar centered."""
        indent = " " * ((MAX_SIZE - self.size) // 2)
        bar = "#" * self.size
        return f"{self.name} is a {self.mood} moon\n{indent}({bar})"


def make_moon(rng: Optional[random.Random] = None) -> Moon:
    """Return a randomly generated Moon."""
    rng = rng or _DEFAULT_RNG
    name = rng.choice(STARTS) + rng.choice(ENDS)
    mood = rng.choice(MOODS)
    size = rng.randint(MIN_SIZE, MAX_SIZE)
    return Moon(name, mood, size)


def main(count: int = 5, rng: Optional[random.Random] = None) -> None:
    """Print `count` random moons."""
    if count < 0:
        raise ValueError(f"count must be non-negative, got {count}")
    for _ in range(count):
        print(make_moon(rng).render())


if __name__ == "__main__":
    main()
