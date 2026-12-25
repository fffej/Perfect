import random

STARTS = ["Vel", "Or", "Ka", "Mun", "Ith", "Bo"]
ENDS = ["ara", "ix", "o", "une", "eth", "py"]
MOODS = ["shy", "loud", "sleepy", "suspicious", "hopeful"]
MAX_SIZE = 9


def make_moon(rng=random):
    """Return a random (name, mood, size) tuple for a moon."""
    name = rng.choice(STARTS) + rng.choice(ENDS)
    mood = rng.choice(MOODS)
    size = rng.randint(1, MAX_SIZE)
    return name, mood, size


def render_moon(name, mood, size):
    """Return a multi-line string depicting a moon, centered on its bar."""
    if not 1 <= size <= MAX_SIZE:
        raise ValueError(f"size must be between 1 and {MAX_SIZE}, got {size}")
    padding = " " * (MAX_SIZE - size)
    return f"{name} is a {mood} moon\n{padding}({'#' * size})"


def print_moon(name, mood, size):
    print(render_moon(name, mood, size))


def main(count=5, rng=random):
    for _ in range(count):
        print_moon(*make_moon(rng))


if __name__ == "__main__":
    main()
