"""Several requests with nothing in between."""


class Transaction:
    """async with Transaction(connection): nothing but these requests happens in openTerm2."""

    def __init__(self, connection):
        self.connection = connection

    async def __aenter__(self):
        await self.connection.async_ask('transaction.begin')
        return self

    async def __aexit__(self, *_):
        await self.connection.async_ask('transaction.end')
