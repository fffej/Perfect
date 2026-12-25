import random

STARTS = ["Vel", "Or", "Ka", "Mun", "Ith", "Bo"]
ENDS = ["ara", "ix", "o", "une", "eth", "py"]
MOODS = ["shy", "loud", "sleepy", "suspicious", "hopeful"]
MAX_SIZE = 9


def make_moon():
    name = random.choice(STARTS) + random.choice(ENDS)
    mood = random.choice(MOODS)
    size = random.randint(1, MAX_SIZE)
    return name, mood, size


def print_moon(name, mood, size):
    print(f"{name} is a {mood} moon")
    print(" " * (MAX_SIZE - size) + "(" + "#" * size + ")")


def main(count=5):
    for _ in range(count):
        print_moon(*make_moon())


if __name__ == "__main__":
    main()
