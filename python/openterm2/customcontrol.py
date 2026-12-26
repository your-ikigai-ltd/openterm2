"""Control sequences that a script gives a meaning: OSC 1337 ; Custom=id=SECRET:TEXT ST"""
import re

from .connection import Monitor


class CustomControlSequenceMonitor(Monitor):
    def __init__(self, connection, identity, regex, session_id=None):
        super().__init__(connection, 'custom', id=identity, session=session_id)
        self._pattern = re.compile(regex)

    async def async_get(self):
        """The match of the pattern in the text of the next sequence that has one."""
        return (await self._async_next_match())[1]

    async def _async_next_match(self):
        while True:
            it = await self._async_next()
            match = self._pattern.search(it['text'])
            if match:
                return it['session'], match
