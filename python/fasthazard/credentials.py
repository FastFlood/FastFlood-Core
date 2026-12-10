"""Credentials: the FastHazard account (the data of FastHazard and the hazard models) and other services.

    fh.login()                              # the first of: FH_KEY (or FASTHAZARD_KEY) in the environment, the key kept
                                            # with keyring, the session remembered on this computer (signed in in the
                                            # program, or fh.login(..., remember=True)); else it asks (terminal, notebook)
    fh.login("my-key")                      # a key (Account > Key in the program, or on fastflood.org): this session
    fh.login("my-key", remember=True)       # ... kept in the credential store of the system (pip install keyring)
    fh.login(user="me@example.com")         # the account: the password is asked, never shown; remember=True keeps the
                                            # session in the credential store of the system, shared with the program
    fh.credentials.status()                 # signed in? as who, from where (never the key itself)
    fh.logout()                             # this session; fh.logout(forget=True) also forgets what was kept

    fh.credentials.copernicus(client_id=..., client_secret=...)   # Copernicus Data Space (Sentinel Hub processing)
    fh.credentials.cdse_account(user=...)                          # its account, for downloads of whole scenes

Secrets are never printed, put in a repr, written to a file by this module or put in the error of an exception. In
scripts and notebooks that others read, use the environment (FH_KEY) or fh.login() without a key, not the key itself.
The other services take their credentials from the environment of this process only (FH_CDSE_*), as the program does.
"""

import getpass
import os
import sys

from . import _core

_SERVICE = "fasthazard"
_KEY_ENTRY = "api-key"
_ENV_KEYS = ("FH_KEY", "FASTHAZARD_KEY")

# where the key or session of this process came from (status())
_source = None


def _keyring():
    """The keyring package, when it is installed and has a usable backend (else None)."""
    try:
        import keyring  # noqa: PLC0415
        from keyring.backends import fail  # noqa: PLC0415
    except Exception:
        return None
    try:
        if isinstance(keyring.get_keyring(), fail.Keyring):
            return None
    except Exception:
        return None
    return keyring


def _interactive():
    """Can we ask (a terminal, or a notebook)?"""
    if "ipykernel" in sys.modules:
        return True
    try:
        return sys.stdin is not None and sys.stdin.isatty()
    except Exception:
        return False


def _use_key(key, source):
    global _source
    key = (key or "").strip()
    if not key:
        raise ValueError("The key is empty")
    ok = _core.login(key)
    _source = source
    return ok


def login(key=None, *, user=None, password=None, remember=False, ask=True):
    """Signs in for the data of FastHazard and the hazard models.

    key: a key of your account. user (and password, asked when not given): the account itself. remember: keep it on
    this computer (a key with keyring, an account session in the credential store of the system, as the program
    does). Without key or user: the environment (FH_KEY), the kept key, the remembered session; otherwise, when ask,
    the key is asked for. Returns True when signed in. The key or password is never shown.
    """
    global _source
    if user is not None:
        if password is None:
            if not ask or not _interactive():
                raise ValueError("login(user=...) needs the password, or a terminal or notebook to ask for it")
            password = getpass.getpass(f"FastHazard password of {user}: ")
        try:
            _core.sign_in(user, password, bool(remember))
        except RuntimeError as e:
            # (the message of the service, never the password)
            raise PermissionError(f"Could not sign in as {user}: {e}") from None
        _source = "account (remembered)" if remember else "account"
        return True

    if key is not None:
        ok = _use_key(key, "key")
        if remember:
            kr = _keyring()
            if kr is None:
                raise RuntimeError("remember=True needs the keyring package (pip install keyring) and a credential store")
            kr.set_password(_SERVICE, _KEY_ENTRY, key.strip())
            _source = "key (kept with keyring)"
        return ok

    for name in _ENV_KEYS:
        if os.environ.get(name):
            return _use_key(os.environ[name], f"environment ({name})")
    kr = _keyring()
    if kr is not None:
        try:
            kept = kr.get_password(_SERVICE, _KEY_ENTRY)
        except Exception:
            kept = None
        if kept:
            return _use_key(kept, "key kept with keyring")
    if _core.has_remembered() and _core.restore():
        _source = "remembered session (" + (_core.session().get("remembered_where") or "this computer") + ")"
        return True
    if ask and _interactive():
        entered = getpass.getpass("FastHazard key (Account > Key in the program, or on fastflood.org): ")
        if entered.strip():
            return _use_key(entered, "key (entered)")
    return False


def logout(forget=False):
    """Signs out of this session; forget also removes what was kept on this computer (the key kept with keyring and
    the remembered session, which the program shares)."""
    global _source
    _core.sign_out(bool(forget))
    _source = None
    if forget:
        kr = _keyring()
        if kr is not None:
            try:
                kr.delete_password(_SERVICE, _KEY_ENTRY)
            except Exception:
                pass


def status():
    """The session as a dict: signed_in, kind (none, key, account), user, plan, source. Never the key."""
    s = dict(_core.session())
    s["source"] = _source if s.get("signed_in") else None
    s.pop("has_key", None)
    return s


def _set_env(values):
    for name, value in values.items():
        if value is None:
            continue
        os.environ[name] = str(value)


def copernicus(client_id=None, client_secret=None):
    """The OAuth client of the Copernicus Data Space (Sentinel Hub processing: CopernicusLoad, ...), for this process.
    The secret is asked for when not given."""
    if client_id is None:
        raise ValueError("copernicus() needs the client_id")
    if client_secret is None:
        if not _interactive():
            raise ValueError("copernicus() needs the client_secret, or a terminal or notebook to ask for it")
        client_secret = getpass.getpass("Client secret of the Copernicus Data Space: ")
    _set_env({"FH_CDSE_CLIENT_ID": client_id, "FH_CDSE_CLIENT_SECRET": client_secret})


def cdse_account(user=None, password=None):
    """The account of the Copernicus Data Space (downloads of whole scenes from its catalog), for this process. The
    password is asked for when not given."""
    if user is None:
        raise ValueError("cdse_account() needs the user")
    if password is None:
        if not _interactive():
            raise ValueError("cdse_account() needs the password, or a terminal or notebook to ask for it")
        password = getpass.getpass(f"Copernicus Data Space password of {user}: ")
    _set_env({"FH_CDSE_USER": user, "FH_CDSE_PASSWORD": password})
