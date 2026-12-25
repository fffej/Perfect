# Ada Lovelace's Note G (1843): Bernoulli numbers on the Analytical Engine.
def note_g(n):
    b = []
    for k in range(1, n + 1):
        a = -0.5 * (2 * k - 1) / (2 * k + 1)
        term = 1.0
        for j in range(1, k):
            top = 2 * k - 2 * j + 2
            if j == 1:
                term = 2 * k / 2
            else:
                term = term * (top + 1) / (2 * j - 1) * top / (2 * j)
            a = a + term * b[j - 1]
        b.append(-a)
    return b

for i, value in enumerate(note_g(4)):
    print("B%d = %f" % (2 * i + 1, value))
