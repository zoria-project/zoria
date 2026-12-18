#!/usr/bin/env python3
"""Put README.md's table of ZORIA's tree in step with `bin/zoriafs nodes --markdown` (tools/fs/nodes.hpp)."""
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parents[1]
readme = root / "README.md"
text = readme.read_text()
table = subprocess.run([str(root / "bin/zoriafs"), "nodes", "--markdown"], capture_output=True, text=True, check=True).stdout
start = text.index("\n", text.index("<!-- zoria-nodes:")) + 1
end = text.index("<!-- /zoria-nodes -->")
if text[start:end] != table:
    readme.write_text(text[:start] + table + text[end:])
    print("README.md: the table of the tree is updated")
