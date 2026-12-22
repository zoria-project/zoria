"""The stand-in for llama-server and Ollama that NOX's own tests use (vendor/nox/tests/mock_server.py), under the name the
session tests and tests/bin know."""
import runpy
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parents[1] / "vendor/nox/tests"
if __name__ == "__main__":
    runpy.run_path(str(HERE / "mock_server.py"), run_name="__main__")
else:
    sys.path.insert(0, str(HERE))
    from mock_server import *  # noqa: E402,F401,F403
