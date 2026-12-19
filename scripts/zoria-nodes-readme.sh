#!/bin/sh
# zoria-nodes-readme.sh — put docs/zoriafs.md's table of ZORIA's tree in step with `bin/zoriafs nodes --markdown`
# (tools/fs/nodes.hpp): everything between the line that opens with <!-- zoria-nodes: and <!-- /zoria-nodes -->.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
readme="$root/docs/zoriafs.md"                # README.md had it until 2026-12-19
table=$(mktemp)
trap 'rm -f "$table" "$table.readme"' EXIT
"$root/bin/zoriafs" nodes --markdown > "$table"
awk -v table="$table" '
    skip && index($0, "<!-- /zoria-nodes -->") == 1 { skip = 0 }
    skip { next }
    { print }
    !done && index($0, "<!-- zoria-nodes:") {
        while ((getline line < table) > 0) print line
        skip = 1; done = 1
    }
' "$readme" > "$table.readme"
if ! cmp -s "$table.readme" "$readme"; then
    cat "$table.readme" > "$readme"
    echo "docs/zoriafs.md: the table of the tree is updated"
fi
