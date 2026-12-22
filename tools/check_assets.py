#!/usr/bin/env python3
"""Run the same media integrity checks as CTest on a local build."""
from pathlib import Path
import sys
from media import validate
validate(Path(sys.argv[1] if len(sys.argv)>1 else 'build/desktop/assets'))
