"""Sessions that come and go, and windows that change."""
import asyncio

from .connection import Monitor


class SessionTerminationMonitor(Monitor):
    def __init__(self, connection):
        super().__init__(connection, 'session.end')

    async def async_get(self):
        return (await self._async_next())['session']


class NewSessionMonitor(Monitor):
    def __init__(self, connection):
        super().__init__(connection, 'session.new')

    async def async_get(self):
        return (await self._async_next())['session']


class LayoutChangeMonitor(Monitor):
    def __init__(self, connection):
        super().__init__(connection, 'layout')

    async def async_get(self):
        await self._async_next()


class EachSessionOnceMonitor:
    """Gives every session once: those that are there, and those that come."""

    def __init__(self, app):
        self._app, self._new, self._seen, self._first = app, NewSessionMonitor(app.connection), set(), []

    async def __aenter__(self):
        await self._new.__aenter__()
        await self._app.async_refresh()
        self._first = [it.session_id for window in self._app.windows for tab in window.tabs for it in tab.sessions] + [it.session_id for it in self._app.buried_sessions]
        return self

    async def __aexit__(self, *_):
        await self._new.__aexit__()

    async def async_get(self):
        while True:
            name = self._first.pop(0) if self._first else await self._new.async_get()
            if name not in self._seen:
                self._seen.add(name)
                return name

    @staticmethod
    async def async_foreach_session_create_task(app, task):
        """Runs `async def task(session_id)` for each session, and cancels it when the session ends."""
        async def watch():
            tasks = {}
            async with SessionTerminationMonitor(app.connection) as ended:
                async def clean():
                    while True:
                        it = tasks.pop(await ended.async_get(), None)
                        if it:
                            it.cancel()
                cleaner = app.connection.create_task(clean())
                try:
                    async with EachSessionOnceMonitor(app) as each:
                        while True:
                            name = await each.async_get()
                            tasks[name] = app.connection.create_task(task(name))
                finally:
                    for it in (cleaner, *tasks.values()):
                        it.cancel()
        return app.connection.create_task(watch())
