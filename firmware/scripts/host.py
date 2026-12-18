"""Select the harness sources before PlatformIO constructs its program."""

import sys
from pathlib import Path

Import("env")

sys.dont_write_bytecode = True
firmware = Path(env.subst("$PROJECT_TEST_DIR")).parent
sys.path.insert(0, str(firmware / "test"))

from integration.build import SOURCES

env.Replace(PROJECT_SRC_DIR=str(firmware), PROGNAME="integration",
            SRC_FILTER=[f"+<{source}>" for source in SOURCES])
