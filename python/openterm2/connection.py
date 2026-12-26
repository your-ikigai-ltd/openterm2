"""The connection of a script to openTerm2. docs/api.md describes what goes over it."""
import asyncio, glob, json, os, sys, traceback


class RPCException(Exception):
    """openTerm2 could not do something. `code` is one of those in docs/api.md."""
    def __init__(self, text='', code='failed'):
        super().__init__(text)
        self.code = code


class DisconnectedException(RPCException):
    """openTerm2 is not running, or has ended."""


def socket_paths():
    """Where openTerm2 may listen, the newest first."""
    if os.environ.get('OPENTERM2_SOCKET'):
        yield os.environ['OPENTERM2_SOCKET']
    folder = os.environ.get('XDG_RUNTIME_DIR') or f'/run/user/{os.getuid()}'
    found = [it for it in glob.glob(glob.escape(folder) + '/openterm2/*.sock') if os.path.exists(it)]
    yield from sorted(found, key=os.path.getmtime, reverse=True)


class Connection:
    """Sends requests, and hands out events and calls. Get one from run_until_complete, run_forever or async_create."""

    def __init__(self):
        self.app = None
        self._writer = self._reading = self._error = None
        self._last, self._answers, self._handlers, self._early, self._functions, self._tasks = 0, {}, {}, {}, {}, set()

    @staticmethod
    async def async_create():
        """A new connection for a program that has its own event loop."""
        for it in socket_paths():
            try:
                reader, writer = await asyncio.open_unix_connection(it, limit=1 << 24)
            except OSError:
                continue
            new = Connection()
            new._writer, new._reading = writer, asyncio.ensure_future(new._read(reader))
            await new.async_ask('hello', client='python', version='0.1.0')
            return new
        raise DisconnectedException('openTerm2 is not running, or has its interface for programs turned off (Settings > General > Magic)')

    async def async_close(self):
        self._reading.cancel()
        self._writer.close()

    def _send(self, message):
        self._writer.write(json.dumps(message, ensure_ascii=False).encode() + b'\n')

    async def async_ask(self, method, **params):
        """Calls a method of docs/api.md. Parameters that are None are left out."""
        if self._error:
            raise self._error
        self._last += 1
        number = self._last
        answer = self._answers[number] = asyncio.get_running_loop().create_future()
        self._send({'id': number, 'method': method, 'params': {key: value for key, value in params.items() if value is not None}})
        try:
            return await answer
        finally:
            self._answers.pop(number, None)

    async def _read(self, reader):
        error = DisconnectedException('openTerm2 has closed the connection', 'failed')
        try:
            while line := await reader.readline():
                self._handle(json.loads(line))
        except (OSError, ValueError) as problem:
            error = DisconnectedException(f'the connection has broken: {problem}')
        self._error = error
        for answer in self._answers.values():
            if not answer.done():
                answer.set_exception(error)

    def _handle(self, message):
        if 'event' in message:
            handler = self._handlers.get(message['subscription'])
            if handler:
                handler(message['params'])
            else:
                # The answer to `subscribe` has come, but whoever waits for it hasn't seen it yet.
                self._early.setdefault(message['subscription'], []).append(message['params'])
        elif 'call' in message:
            self.create_task(self._call(message))
        elif message.get('id') in self._answers:
            answer = self._answers.pop(message['id'])
            if answer.done():
                pass
            elif 'error' in message:
                answer.set_exception(RPCException(message['error'], message.get('code', 'failed')))
            else:
                answer.set_result(message['result'])

    async def _call(self, message):
        try:
            result = await self._functions[message['name']](**message['params'])
            json.dumps(result)
            self._send({'call': message['call'], 'result': result})
        except Exception as problem:
            traceback.print_exc()
            self._send({'call': message['call'], 'error': f'{type(problem).__name__}: {problem}'})

    def create_task(self, coroutine):
        """A task that isn't thrown away before it ends."""
        task = asyncio.ensure_future(coroutine)
        self._tasks.add(task)
        task.add_done_callback(self._tasks.discard)
        return task

    async def async_subscribe(self, handler, event, **conditions):
        """Calls `handler` with the params of each such event, until async_unsubscribe with the number that this gives."""
        about = {'event': event, **{key: value for key, value in conditions.items() if value is not None}}
        number = (await self.async_ask('subscribe', events=[about]))['subscriptions'][0]
        self._handlers[number] = handler
        for params in self._early.pop(number, []):
            handler(params)
        return number

    async def async_unsubscribe(self, number):
        self._handlers.pop(number, None)
        if not self._error:
            await self.async_ask('unsubscribe', subscriptions=[number])

    async def async_register(self, name, function, **about):
        self._functions[name] = function
        await self.async_ask('register', name=name, **about)

    # ---- Running a script ----

    def run_until_complete(self, coro, retry=False, debug=False):
        return run_until_complete(coro, retry, debug)

    def run_forever(self, coro, retry=False, debug=False):
        return run_forever(coro, retry, debug)


async def async_wait_forever():
    await asyncio.get_running_loop().create_future()


def _run(coro, retry, debug, is_endless):
    async def main():
        while True:
            try:
                connection = await Connection.async_create()
                break
            except DisconnectedException:
                if not retry:
                    raise
            await asyncio.sleep(0.5)
        result = await coro(connection)
        if is_endless:
            # Until openTerm2 ends.
            await connection._reading
            raise connection._error
        await connection._writer.drain()
        return result
    try:
        return asyncio.run(main(), debug=debug)
    except DisconnectedException as problem:
        print(f'{os.path.basename(sys.argv[0])}: {problem}', file=sys.stderr)
        sys.exit(1)
    except KeyboardInterrupt:
        sys.exit(130)


def run_until_complete(coro, retry=False, debug=False):
    """Runs `async def main(connection)`, and ends when it does. With `retry` it waits until openTerm2 runs."""
    return _run(coro, retry, debug, False)


def run_forever(coro, retry=False, debug=False):
    """Runs `async def main(connection)`, and then goes on with its functions and tasks until openTerm2 ends."""
    return _run(coro, retry, debug, True)


class Monitor:
    """For the classes that watch something: async with Monitor(...) as monitor: await monitor.async_get()"""

    def __init__(self, connection, event, **conditions):
        self.connection, self._event, self._conditions = connection, event, conditions
        self._numbers, self._queue = [], None

    async def __aenter__(self):
        self._queue = asyncio.Queue()
        self._numbers.append(await self.connection.async_subscribe(self._queue.put_nowait, self._event, **self._conditions))
        return self

    async def __aexit__(self, *_):
        for it in self._numbers:
            await self.connection.async_unsubscribe(it)
        self._numbers = []

    async def _async_next(self):
        """The params of the next event, or the error that has ended the connection."""
        if self._queue.empty():
            waiting = asyncio.ensure_future(self._queue.get())
            await asyncio.wait([waiting, self.connection._reading], return_when=asyncio.FIRST_COMPLETED)
            if not waiting.done():
                waiting.cancel()
                raise self.connection._error or DisconnectedException('the connection is closed')
            return waiting.result()
        return self._queue.get_nowait()
