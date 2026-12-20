// The secrets and the saved sign-ins of the program, kept by the device (util/platform/fhsecretstore.h and
// fhpasswordmanager.h ask these):
//
//  window.fhSecrets     the remembered session of the account. In the Android app it is kept by the app, encrypted
//                       with a key of the Android Keystore (MainActivity.kt); the page has a copy while it runs. In a
//                       browser there is none: the program keeps its own file.
//  window.fhPasswords   the user name and password of the account in the password manager of the device: in the
//                       Android app the Credential Manager of Android (the manager the user chose: Google, Samsung,
//                       Microsoft, Bitwarden, ...), in a browser its own (Chrome, Edge: the Credential Management API).
//  window.fhSecretsReady  the secrets have come from the app (the program starts after it, index.html).
//
// The app answers only this page: FastHazardSecure is a message channel of the WebView for the origin of the page
// alone (addWebMessageListener), not an interface that any page could call.
(() => {
    const bridge = window.FastHazardSecure;
    if (bridge) {
        let seq = 0;
        const waiting = new Map();
        bridge.onmessage = (e) => {
            let m = null;
            try { m = JSON.parse(e.data); } catch (x) { return; }
            const w = waiting.get(m.seq);
            if (w) { waiting.delete(m.seq); w(m); }
        };
        const send = (m) => bridge.postMessage(JSON.stringify(m));
        const ask = (m) => new Promise((resolve) => { m.seq = ++seq; waiting.set(m.seq, resolve); send(m); });
        const values = Object.create(null);
        window.fhSecrets = {
            store(name, value) { values[name] = value; send({ op: 'secret-store', name, value }); return true; },
            load(name) { return values[name]; },
            erase(name) { delete values[name]; send({ op: 'secret-erase', name }); },
        };
        // (the program waits for them at most 3 s: an app that does not answer is no reason not to start)
        window.fhSecretsReady = Promise.race([
            ask({ op: 'secrets' }).then((m) => { Object.assign(values, m.secrets || {}); }),
            new Promise((resolve) => setTimeout(resolve, 3000)),
        ]);
        window.fhPasswords = {
            available: true,
            name: 'the password manager of this device',
            get: () => ask({ op: 'password-get' }).then((m) => {
                if (m.error) throw new Error(m.error);
                return m.id ? { id: m.id, password: m.password } : null;
            }),
            save: (id, password) => ask({ op: 'password-save', id, password }).then((m) => { if (m.error) throw new Error(m.error); }),
        };
        return;
    }
    window.fhSecretsReady = Promise.resolve();
    // a browser with a password manager it lets pages use (Chrome, Edge, Opera, Samsung Internet; not Firefox, Safari)
    if (window.PasswordCredential && navigator.credentials) {
        window.fhPasswords = {
            available: true,
            name: 'the password manager of this browser',
            get: () => navigator.credentials.get({ password: true, mediation: 'optional' })
                .then((c) => (c && c.type === 'password') ? { id: c.id, password: c.password } : null),
            save: (id, password) => navigator.credentials.store(new PasswordCredential({ id, password, name: id })),
        };
    }
})();
