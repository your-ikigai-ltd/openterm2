"""Colours."""
import enum


class ColorSpace(enum.Enum):
    SRGB = 'sRGB'
    CALIBRATED = 'Calibrated'
    P3 = 'P3'


class Color:
    """A colour with parts from 0 to 255."""

    def __init__(self, r=0, g=0, b=0, a=255, color_space=ColorSpace.SRGB):
        self.red, self.green, self.blue, self.alpha, self.color_space = r, g, b, a, color_space

    @staticmethod
    def of(it):
        """From what openTerm2 sends: "#rrggbb", "#rrggbbaa", or iTerm2's object with the four parts."""
        if it is None or isinstance(it, Color):
            return it
        if isinstance(it, str):
            digits = it.lstrip('#')
            return Color(*(int(digits[at:at + 2], 16) for at in range(0, len(digits), 2)))
        part = lambda name, usual=0: round(float(it.get(f'{name} Component', usual)) * 255)
        spaces = {space.value: space for space in ColorSpace}
        return Color(part('Red'), part('Green'), part('Blue'), part('Alpha', 1), spaces.get(it.get('Color Space'), ColorSpace.SRGB))

    @property
    def hex(self):
        parts = [self.red, self.green, self.blue] + ([self.alpha] if self.alpha < 255 else [])
        return '#' + ''.join(f'{max(0, min(255, round(it))):02x}' for it in parts)

    def get_dict(self):
        """As in iTerm2's profiles."""
        return {'Red Component': self.red / 255, 'Green Component': self.green / 255, 'Blue Component': self.blue / 255,
                'Alpha Component': self.alpha / 255, 'Color Space': self.color_space.value}

    def __eq__(self, other):
        return isinstance(other, Color) and (self.hex, self.color_space) == (other.hex, other.color_space)

    def __hash__(self):
        return hash(self.hex)

    def __repr__(self):
        return f'({round(self.red)},{round(self.green)},{round(self.blue)},{round(self.alpha)} {self.color_space.value})'
