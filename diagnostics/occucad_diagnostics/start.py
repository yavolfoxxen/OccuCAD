# SPDX-License-Identifier: LGPL-2.1-or-later
"""Start of the built program. A zip program ignores the value that its start function gives."""
import sys

from .__main__ import main


def start():
    sys.exit(main())
