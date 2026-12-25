import sys

f = open(sys.argv[1])
text = f.read()
words = text.split()
counts = {}
for w in words:
    w = w.lower()
    if w in counts:
        counts[w] = counts[w] + 1
    else:
        counts[w] = 1
l = []
for k in counts:
    l.append((counts[k], k))
l.sort()
l.reverse()
for i in range(10):
    print(l[i][1], l[i][0])
