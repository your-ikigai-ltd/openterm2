"""Typing in several sessions at once."""


class BroadcastDomain:
    """Sessions of which each gets what is typed in the others."""

    def __init__(self, sessions=()):
        self.sessions = list(sessions)

    def add_session(self, session):
        self.sessions.append(session)


async def async_set_broadcast_domains(connection, broadcast_domains):
    await connection.async_ask('broadcast.set', domains=[[it.session_id for it in domain.sessions] for domain in broadcast_domains])
