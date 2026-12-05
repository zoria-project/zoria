# tests/shim

The Python modules the tests used to import (scripts/*.py, scripts/adapters/*.py, now in .work/removed-python), as thin
stand-ins that call bin/revish-helper: `revish-helper testcall NAME` (tools/helper/testhooks.cpp) or one of its commands.
The tests keep their names and their assertions; what they check is the C++.
