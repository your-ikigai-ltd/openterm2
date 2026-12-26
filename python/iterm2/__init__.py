"""openterm2 by the name that scripts for iTerm2 use."""
import sys
import types

import openterm2
from openterm2 import *

for _name, _it in vars(openterm2).items():
    if isinstance(_it, types.ModuleType) and _it.__name__.startswith('openterm2.'):
        sys.modules[f'iterm2.{_name}'] = _it
        globals()[_name] = _it
__version__ = openterm2.__version__
