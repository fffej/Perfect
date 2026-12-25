import random

starts = ["Vel", "Or", "Ka", "Mun", "Ith", "Bo"]
ends = ["ara", "ix", "o", "une", "eth", "py"]
moods = ["shy", "loud", "sleepy", "suspicious", "hopeful"]

for i in range(5):
    name = random.choice(starts) + random.choice(ends)
    size = random.randint(1, 9)
    print(name + " is a " + random.choice(moods) + " moon")
    print(" " * (9 - size) + "(" + "#" * size + ")")
