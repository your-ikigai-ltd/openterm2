"""Prompts and commands. They need shell integration."""
import enum

from .connection import Monitor
from .util import CoordRange


class PromptState(enum.Enum):
    UNKNOWN, EDITING, RUNNING, FINISHED = -1, 0, 1, 2


class Prompt:
    def __init__(self, it):
        self.unique_id, self.command, self.working_directory, self.status = it['id'], it['command'], it['folder'], it['status']
        self.state = PromptState[it['state'].upper()]
        self.prompt_range, self.command_range, self.output_range = (CoordRange.of(it[f'{name}_range']) for name in ('prompt', 'command', 'output'))


async def async_get_last_prompt(connection, session_id):
    return await async_get_prompt_by_id(connection, session_id, None)


async def async_get_prompt_by_id(connection, session_id, prompt_unique_id):
    it = (await connection.async_ask('prompt.get', session=session_id, id=prompt_unique_id))['prompt']
    return it and Prompt(it)


async def async_list_prompts(connection, session_id, first=None, last=None):
    """The IDs of all prompts, or of those between two, the oldest first."""
    return (await connection.async_ask('prompt.list', session=session_id, first=first, last=last))['prompts']


class PromptMonitor(Monitor):
    class Mode(enum.Enum):
        PROMPT, COMMAND_START, COMMAND_END = 1, 2, 3

    def __init__(self, connection, session_id, modes=None):
        kinds = {self.Mode.PROMPT: 'prompt', self.Mode.COMMAND_START: 'command', self.Mode.COMMAND_END: 'end'}
        super().__init__(connection, 'prompt', session=session_id, kinds=[kinds[it] for it in modes or [self.Mode.PROMPT]])

    async def async_get(self, include_id=False):
        """(PROMPT, Prompt), (COMMAND_START, command) or (COMMAND_END, status), with the ID of the prompt if that is wanted."""
        it = await self._async_next()
        if it['kind'] == 'prompt':
            value = self.Mode.PROMPT, Prompt(it['prompt'])
        else:
            value = (self.Mode.COMMAND_START, it['command']) if it['kind'] == 'command' else (self.Mode.COMMAND_END, it['status'])
        return value + (it['prompt']['id'] if it['kind'] == 'prompt' else it['id'],) if include_id else value
