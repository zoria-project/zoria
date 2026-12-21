#!/bin/bash
#
# Copies things.
set -e

readonly LIMIT=3

#######################################
# Says it.
#######################################
say() {
  local text="$1"
  local when
  when="$(date "+%s" "$text")"
  if [[ -z "${text}" || $# -gt 2 ]]; then
    echo "no text" >&2
    return 1
  fi
  cat <<EOF
  $text and $when and `x`
EOF
  for f in ./*.txt; do
    printf '%s $x\n' "$f"
  done
  (( LIMIT > 2 )) && x=$when
}

main() {
  say "$@"
}

main "$@"
