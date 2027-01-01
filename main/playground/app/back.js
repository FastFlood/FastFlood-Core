// The back of the device and of the browser for the program (app/fh/app.cpp fhBack): it closes what is open on top of the
// map (a map tool, a menu, a panel, the page it came from; FHShell::Back) and says whether it did. The Android app asks
// it first (MainActivity.kt) and closes the app itself when nothing was open. In a browser, on a small screen where the
// panels are pages, the program tells when one is open (fhBackState): an entry in the history of the page then takes the
// back button or gesture of the browser, which closes the page instead of leaving FastHazard.
'use strict';
(() => {
    const ready = () => typeof Module !== 'undefined' && Module.calledRun && typeof Module._fhBack === 'function';
    window.fhBack = () => (ready() ? Module._fhBack() : 0);
    if (window.fhAndroid) return;
    let held = false;      // an entry of the history is held for the open page
    let dropping = 0;      // entries taken back by the page itself (their popstate is not a back of the user)
    const hold = () => { if (!held) { history.pushState({ fhPage: true }, ''); held = true; } };
    window.fhBackState = (open) => {
        if (open) { hold(); return; }
        if (held) { held = false; dropping++; history.back(); }
    };
    window.addEventListener('popstate', () => {
        if (dropping > 0) { dropping--; return; }
        if (!held) return;
        held = false;
        window.fhBack();
        // (still more open, the page below it for example: the next back closes that too)
        if (ready() && typeof Module._fhCanGoBack === 'function' && Module._fhCanGoBack()) hold();
    });
})();
