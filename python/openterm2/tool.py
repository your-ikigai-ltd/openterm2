"""Pages of a script in the toolbelt."""


async def async_register_web_view_tool(connection, display_name, identifier, reveal_if_already_registered, url):
    await connection.async_ask('tool.register', name=display_name, id=identifier, url=url, reveal=reveal_if_already_registered)
