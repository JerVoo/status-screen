#!/usr/bin/python3
"""Start the Bliep bridge: /usr/bin/python3 bridge/run.py [-v]"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from bliep.__main__ import main  # noqa: E402

main()
