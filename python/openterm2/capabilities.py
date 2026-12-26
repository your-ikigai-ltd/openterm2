"""Questions about what openTerm2 can do. Scripts ask them of older versions of iTerm2, and here everything in docs/api.md is there."""


def __getattr__(name):
    if name.startswith('supports_'):
        return lambda *_: True
    if name.startswith('check_supports_'):
        return lambda *_: None
    raise AttributeError(name)
