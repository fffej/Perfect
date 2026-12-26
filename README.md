# Perfect

How long does Haiku take to converge when the only thing you ever say is "make it better"?

```sh
./make-it-better.sh path/to/file [max-iterations]
```

Each iteration is a fresh call with no history: the user message is `make it better`
followed by the file, and a one-line system prompt asks for just the new file back.
Each answer is one commit. The run stops at a fixed point (an answer identical to
the input) or after 100 iterations.
