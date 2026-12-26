#!/usr/bin/env bash
# Repeatedly ask a model (MODEL, default haiku) to "make it better", committing every answer.
# Usage: make-it-better.sh FILE [MAX_ITERATIONS]
# Needs: the claude CLI (logged in), jq, git. Run from inside the repo that holds FILE.
# Set COMMIT_TRAILER to append trailer lines to each commit message.
set -euo pipefail

file=${1:?usage: make-it-better.sh FILE [MAX_ITERATIONS]}
max=${2:-100}
system='Reply with only the complete new version of the file. No commentary and no code fences.'
empty=$(mktemp -d)   # run claude here, so it picks up no project context
trap 'rm -rf "$empty"' EXIT

ask() {
  local prompt reply
  prompt=$(printf 'make it better\n\n'; cat "$file")
  for attempt in 1 2 3; do
    if reply=$(cd "$empty" && printf '%s' "$prompt" | timeout 900 claude -p \
          --model "${MODEL:-haiku}" --system-prompt "$system" --tools "" --setting-sources "" \
          --strict-mcp-config --disable-slash-commands --no-session-persistence \
          --output-format json) &&
       jq -e '.is_error == false and .stop_reason == "end_turn"' >/dev/null <<<"$reply"; then
      # Drop a code fence wrapped around the whole answer, if there is one.
      jq -r .result <<<"$reply" |
        awk '{l[NR]=$0} END {s=1; e=NR; if (l[1] ~ /^```/ && l[NR] == "```") {s=2; e=NR-1}
              for (i=s; i<=e; i++) print l[i]}'
      return 0
    fi
    echo "attempt $attempt failed: $(jq -r '.stop_reason, .result' <<<"${reply:-null}" | head -c 300)" >&2
    sleep $((attempt * 10))
  done
  return 1
}

commit() {
  git commit -q --allow-empty -m "$1" ${COMMIT_TRAILER:+-m "$COMMIT_TRAILER"} -- "$file"
}

# Carry on numbering if an earlier run on this file was interrupted.
done_before=$(git log --oneline --grep="^make it better #[0-9]* (${file##*/})" -- "$file" | wc -l)
for ((i = done_before + 1; i <= max; i++)); do
  ask >"$empty/next" || { echo "stopped: no usable answer at iteration $i" >&2; exit 1; }

  # The CLI can put account details in the model's context; never commit an address.
  if grep -qE '[[:alnum:]._%+-]+@[[:alnum:]-]+\.[[:alpha:]]{2,}' "$empty/next"; then
    echo "stopped: email-like text in the answer at iteration $i" >&2
    exit 1
  fi

  if cmp -s "$empty/next" "$file"; then
    commit "make it better #$i (${file##*/}): no change (fixed point)"
    echo "fixed point at iteration $i"
    exit 0
  fi

  cp "$empty/next" "$file"
  commit "make it better #$i (${file##*/})"
  echo "iteration $i: $(wc -c <"$file") bytes"
done
echo "no fixed point after $max iterations"
