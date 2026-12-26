"""Functions of a script that openTerm2 can call: @RPC, @TitleProviderRPC, @StatusBarRPC and @ContextMenuProviderRPC."""
import inspect, json


class Reference:
    """As the default value of a parameter: a variable of the place where the function is called, such as Reference("id")."""

    def __init__(self, name):
        self.name = name


def describe(function):
    """The parameters of a function, and where the values of those come from that nobody has to give."""
    parameters = inspect.signature(function).parameters.values()
    defaults = {it.name: it.default.name if isinstance(it.default, Reference) else json.dumps(it.default) for it in parameters if it.default is not inspect.Parameter.empty}
    return {'parameters': [it.name for it in parameters], 'defaults': defaults}


def RPC(func):
    """Afterwards: await FUNCTION.async_register(connection). Keys, triggers and badges can call it then."""
    async def async_register(connection, timeout=None):
        await connection.async_register(func.__name__, func, timeout=timeout, **describe(func))
    func.async_register = async_register
    return func


def _with_name(role):
    def decorate(func):
        async def async_register(connection, display_name, unique_identifier, timeout=None):
            await connection.async_register(func.__name__, func, timeout=timeout, role=role, title=display_name, id=unique_identifier, **describe(func))
        func.async_register = async_register
        return func
    return decorate


TitleProviderRPC = _with_name('title')
TitleProviderRPC.__doc__ = 'For titles of sessions. The settings of a profile show it: await FUNCTION.async_register(connection, display_name, unique_identifier)'
ContextMenuProviderRPC = _with_name('menu')
ContextMenuProviderRPC.__doc__ = 'For an item in the right-click menu: await FUNCTION.async_register(connection, display_name, unique_identifier)'


def StatusBarRPC(func):
    """For StatusBarComponent.async_register."""
    return func
