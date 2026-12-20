// Links to scenarios of fastflood.org for the program (app/fh/app.cpp fhOpenLink, which shows them as any link and
// checks them there): the Android app gives the fasthazard:// links it is opened with (MainActivity), also when it is
// open already. They wait until the program has started.
'use strict';
(() => {
    const pending = [];
    const ready = () => typeof Module !== 'undefined' && Module.calledRun && typeof Module._fhOpenLink === 'function';
    const give = (link) => Module.ccall('fhOpenLink', null, ['string'], [link]);
    let timer = 0;
    window.fhOpenLink = (link) => {
        if (typeof link !== 'string' || !link || link.length > 100000) return;
        if (ready()) { give(link); return; }
        pending.push(link);
        if (!timer) {
            timer = setInterval(() => {
                if (!ready()) return;
                clearInterval(timer);
                timer = 0;
                while (pending.length) give(pending.shift());
            }, 300);
        }
    };
})();
