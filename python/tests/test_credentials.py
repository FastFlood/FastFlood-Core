"""The credentials of fasthazard (fasthazard/credentials.py) without the compiled module or the network: a stand-in
for fasthazard._core records what it is given. Run: python python/tests/test_credentials.py (or pytest)."""

import importlib.util
import os
import sys
import types

HERE = os.path.dirname(os.path.abspath(__file__))


class FakeCore:
    def __init__(self):
        self.key = None
        self.remembered = False
        self.signed = None

    def login(self, key):
        self.key = key
        return True

    def sign_in(self, user, password, remember):
        if password != "right":
            raise RuntimeError("wrong user name or password")
        self.signed = (user, remember)
        return True

    def has_remembered(self):
        return self.remembered

    def restore(self):
        if self.remembered:
            self.signed = ("remembered", True)
        return self.remembered

    def sign_out(self, forget):
        self.key = None

    def session(self):
        return {"signed_in": self.key is not None or self.signed is not None, "kind": "key", "user": "", "plan": "",
                "has_key": True, "remembered_where": "the test"}


def load(core):
    pkg = types.ModuleType("fasthazard")
    pkg.__path__ = []
    pkg._core = core
    sys.modules["fasthazard"] = pkg
    sys.modules["fasthazard._core"] = core
    spec = importlib.util.spec_from_file_location("fasthazard.credentials", os.path.join(HERE, "..", "fasthazard", "credentials.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    mod._keyring = lambda: None          # (no keyring of the computer that runs the test)
    mod._interactive = lambda: False
    return mod


def clean_env():
    for n in ("FH_KEY", "FASTHAZARD_KEY"):
        os.environ.pop(n, None)


def test_key_and_status_never_show_it():
    clean_env()
    core = FakeCore()
    c = load(core)
    assert c.login("secret-key-123")
    assert core.key == "secret-key-123"
    s = c.status()
    assert s["signed_in"] and s["source"] == "key"
    assert "secret-key-123" not in repr(s)


def test_environment_first():
    clean_env()
    os.environ["FASTHAZARD_KEY"] = "from-env"
    core = FakeCore()
    c = load(core)
    assert c.login(ask=False)
    assert core.key == "from-env"
    assert c.status()["source"] == "environment (FASTHAZARD_KEY)"
    clean_env()


def test_remembered_session_and_nothing():
    clean_env()
    core = FakeCore()
    c = load(core)
    assert not c.login(ask=False)          # nothing: no key, no session, may not ask
    core.remembered = True
    assert c.login(ask=False)
    assert "remembered session" in c.status()["source"]


def test_account_errors_without_the_password():
    clean_env()
    core = FakeCore()
    c = load(core)
    try:
        c.login(user="me@example.com", password="wrong-pass")
        raise AssertionError("should fail")
    except PermissionError as e:
        assert "wrong-pass" not in str(e)
    try:
        c.login(user="me@example.com")     # no password, can not ask
        raise AssertionError("should fail")
    except ValueError:
        pass
    assert c.login(user="me@example.com", password="right", remember=True)
    assert core.signed == ("me@example.com", True)


def test_remember_a_key_needs_keyring():
    clean_env()
    c = load(FakeCore())
    try:
        c.login("k-123", remember=True)
        raise AssertionError("should fail")
    except RuntimeError as e:
        assert "keyring" in str(e) and "k-123" not in str(e)


def test_other_services_to_the_environment():
    c = load(FakeCore())
    c.copernicus(client_id="id", client_secret="s3cret")
    assert os.environ["FH_CDSE_CLIENT_ID"] == "id" and os.environ["FH_CDSE_CLIENT_SECRET"] == "s3cret"
    for n in ("FH_CDSE_CLIENT_ID", "FH_CDSE_CLIENT_SECRET"):
        os.environ.pop(n)


if __name__ == "__main__":
    for name, f in list(globals().items()):
        if name.startswith("test_"):
            f()
            print("ok", name)
