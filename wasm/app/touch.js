// Fingers for the program in the page (fasthazard_app): GLFW knows a mouse, a wheel and keys, not touches, so the
// touches on the canvas become the mouse and wheel events the program already understands:
//   one finger      a press where it moves more than a few pixels or is let go (a drag, or a click)
//   hold            the right button (the menus of the map, of layers, ...)
//   two fingers     on the map (fhGesture, MapWidget::TouchGesture): a flat map pans and zooms with them at once; in
//                   3D they zoom, a twist turns the view, and dragging them turns and tilts it. Elsewhere (a panel, or
//                   a program without fhGesture) a drag of the point between them and steps of the wheel
// The touches are taken before GLFW sees them (capture on the window) and the page does not scroll or zoom itself.
// When a text field of the program has the keyboard (fhTextInput, called by app/fh/app.cpp), a hidden field of the
// page takes the focus, so that a phone shows its keyboard; what is typed goes to the program as keys.
'use strict';

(() => {
    const canvas = document.getElementById('canvas');
    if (!canvas) return;
    const MOVE = 8;            // pixels before a press becomes a drag
    const HOLD = 550;          // ms for the right button
    const PINCH_GAIN = 2;      // the wheel steps of a pinch: this power of the change of the distance of the fingers
    let start = null;          // {x, y, t, pressed, timer}
    let pinch = null;          // {d0, x, y, notches, d, a, gesture}

    const mouse = (type, x, y, button) => canvas.dispatchEvent(new MouseEvent(type, {
        bubbles: true, cancelable: true, clientX: x, clientY: y, screenX: x, screenY: y,
        button, buttons: type === 'mouseup' ? 0 : (button === 2 ? 2 : 1),
    }));
    const wheel = (x, y, dy) => canvas.dispatchEvent(new WheelEvent('wheel', {
        bubbles: true, cancelable: true, clientX: x, clientY: y, deltaY: dy, deltaMode: 0,
    }));
    const mid = (t) => ({ x: (t[0].clientX + t[1].clientX) / 2, y: (t[0].clientY + t[1].clientY) / 2,
        d: Math.hypot(t[0].clientX - t[1].clientX, t[0].clientY - t[1].clientY),
        a: Math.atan2(t[1].clientY - t[0].clientY, t[1].clientX - t[0].clientX) * 180 / Math.PI });
    // the point in the window of the program (pixels of CSS from the top left of the canvas)
    const local = (x, y) => { const r = canvas.getBoundingClientRect(); return { x: x - r.left, y: y - r.top }; };
    const gesture = () => window.Module && window.Module._fhGesture;
    const stop = (e) => { e.preventDefault(); e.stopImmediatePropagation(); };
    // (the first few pinches and taps on text fields in the console, so the start log of the Android app shows what the
    // fingers did)
    const seen = {};
    const note = (kind, text) => { seen[kind] = (seen[kind] || 0) + 1; if (seen[kind] <= 3) console.info('[touch] ' + text); };
    const onCanvas = (e) => e.target === canvas;

    function release() {
        if (start && start.timer) clearTimeout(start.timer);
        if (start && start.pressed) mouse('mouseup', start.lx, start.ly, 0);
        start = null;
    }

    window.addEventListener('touchstart', (e) => {
        if (!onCanvas(e)) return;
        stop(e);
        canvas.focus();
        if (e.touches.length === 1) {
            const t = e.touches[0];
            start = { x: t.clientX, y: t.clientY, lx: t.clientX, ly: t.clientY, pressed: false, timer: null };
            mouse('mousemove', t.clientX, t.clientY, 0);
            // (held without moving: the right button)
            start.timer = setTimeout(() => {
                if (start && !start.pressed) {
                    mouse('mousedown', start.x, start.y, 2);
                    mouse('mouseup', start.x, start.y, 2);
                    canvas.dispatchEvent(new MouseEvent('contextmenu', { bubbles: true, cancelable: true, clientX: start.x, clientY: start.y, button: 2 }));
                    if (navigator.vibrate) navigator.vibrate(15);
                    start = null;
                }
            }, HOLD);
        } else if (e.touches.length === 2) {
            // (a second finger: the drag of the first ends, the two together pan and zoom)
            release();
            const m = mid(e.touches);
            // (the program learns where the fingers are: on the map they move it themselves, else they are the mouse)
            mouse('mousemove', m.x, m.y, 0);
            pinch = { d0: m.d, x: m.x, y: m.y, notches: 0, d: m.d, a: m.a, gesture: !!gesture() };
            if (!pinch.gesture) mouse('mousedown', m.x, m.y, 0);
        }
    }, { capture: true, passive: false });

    window.addEventListener('touchmove', (e) => {
        if (!onCanvas(e) && !start && !pinch) return;
        stop(e);
        if (pinch && e.touches.length >= 2) {
            const m = mid(e.touches);
            mouse('mousemove', m.x, m.y, 0);
            if (pinch.gesture) {
                // (the change since the last move: the program adds them up until its next frame)
                let turn = m.a - pinch.a;
                if (turn > 180) turn -= 360; else if (turn < -180) turn += 360;
                const p = local(m.x, m.y);
                if (pinch.d > 0 && m.d > 0) {
                    gesture()(p.x, p.y, m.x - pinch.x, m.y - pinch.y, m.d / pinch.d, turn);
                    note('gesture', 'two fingers: ' + Math.round(m.x - pinch.x) + ',' + Math.round(m.y - pinch.y) + ' px, x' + (m.d / pinch.d).toFixed(3) + ', ' + turn.toFixed(1) + ' degrees');
                }
                pinch.x = m.x; pinch.y = m.y; pinch.d = m.d; pinch.a = m.a;
            } else if (pinch.d0 > 0 && m.d > 0) {
                // (the map zooms 1.25 times per step of the wheel: the steps that the distance of the fingers has
                // grown or shrunk since they came down, times PINCH_GAIN, one wheel event per step; zooming exactly
                // as much as the fingers moved felt slow on a phone, as the map also eases into each step)
                const target = Math.round(-PINCH_GAIN * Math.log(m.d / pinch.d0) / Math.log(1.25));
                while (pinch.notches !== target) {
                    const dir = Math.sign(target - pinch.notches);
                    wheel(m.x, m.y, 100 * dir);
                    pinch.notches += dir;
                    note('pinch', 'pinch: a step ' + (dir < 0 ? 'in' : 'out') + ' at ' + Math.round(m.x) + ',' + Math.round(m.y));
                }
            }
            pinch.x = m.x; pinch.y = m.y;
        } else if (start && e.touches.length === 1) {
            const t = e.touches[0];
            if (!start.pressed && Math.hypot(t.clientX - start.x, t.clientY - start.y) > MOVE) {
                clearTimeout(start.timer);
                mouse('mousedown', start.x, start.y, 0);
                start.pressed = true;
            }
            if (start.pressed) mouse('mousemove', t.clientX, t.clientY, 0);
            start.lx = t.clientX; start.ly = t.clientY;
        }
    }, { capture: true, passive: false });

    const end = (e) => {
        if (!onCanvas(e) && !start && !pinch) return;
        stop(e);
        if (pinch) {
            if (e.touches.length < 2) { if (!pinch.gesture) mouse('mouseup', pinch.x, pinch.y, 0); pinch = null; }
            return;
        }
        if (start) {
            clearTimeout(start.timer);
            // (let go without moving: a click; on a text field the keyboard opens now, during the touch: a phone opens
            // it for a page only then, not when the program asks a frame later)
            if (!start.pressed) {
                if (window.fhTextTap) window.fhTextTap();
                mouse('mousedown', start.x, start.y, 0); start.pressed = true;
            }
            release();
        }
    };
    window.addEventListener('touchend', end, { capture: true, passive: false });
    window.addEventListener('touchcancel', end, { capture: true, passive: false });

    // --- the keyboard of a phone -----------------------------------------------------------------------------------
    if (!matchMedia('(pointer: coarse)').matches) { window.fhTextInput = () => {}; window.fhTextTap = () => {}; return; }
    const field = document.createElement('input');
    field.type = 'text';
    field.autocomplete = 'off';
    field.setAttribute('autocapitalize', 'off');
    field.setAttribute('autocorrect', 'off');
    field.spellcheck = false;
    field.setAttribute('aria-hidden', 'true');
    field.style.cssText = 'position:fixed;left:0;bottom:0;width:1px;height:1px;opacity:0;border:0;padding:0;font-size:16px;';
    document.body.appendChild(field);
    const key = (type, code, name) => window.dispatchEvent(new KeyboardEvent(type, {
        bubbles: true, cancelable: true, key: name, keyCode: code, which: code, charCode: type === 'keypress' ? code : 0,
    }));
    const tap = (code, name) => { key('keydown', code, name); key('keyup', code, name); };
    // (in the Android app the WebView is also asked to open or close its keyboard: it does not always do so itself for a
    // field that a script focused, MainActivity.kt)
    const android = (show) => { try { if (window.FastHazardAndroid && FastHazardAndroid.keyboard) FastHazardAndroid.keyboard(show); } catch (e) { } };
    let typedByKey = false;
    field.addEventListener('keydown', (e) => {
        // (a key the keyboard names goes to the program as it is; the rest comes as input below)
        typedByKey = e.key && e.key.length === 1 && e.keyCode !== 229;
        if (e.keyCode === 229 || e.key === 'Unidentified') e.stopPropagation();
    });
    field.addEventListener('input', (e) => {
        // (the field always holds one space, so that the delete key of a phone has something to delete)
        const reset = () => { field.value = ' '; field.setSelectionRange(1, 1); };
        if (typedByKey) { typedByKey = false; reset(); return; }
        if (e.inputType === 'deleteContentBackward') tap(8, 'Backspace');
        else if (e.inputType === 'insertLineBreak') tap(13, 'Enter');
        else if (e.data) for (const ch of e.data) {
            const c = ch.codePointAt(0);
            key('keypress', c, ch);
        }
        reset();
    });
    // a tap on a text field of the program (it says so for the last frame, app/fh/app.cpp): the field gets the focus
    // during the touch, so the keyboard opens
    window.fhTextTap = () => {
        const m = window.Module;
        if (m && m._fhTextUnderPointer && m._fhTextUnderPointer()) {
            field.value = ' '; field.focus({ preventScroll: true }); field.setSelectionRange(1, 1);
            android(true);
            note('text', 'tap on a text field: the keyboard field ' + (document.activeElement === field ? 'has' : 'did not get') + ' the focus');
        }
    };
    // (a password field of the program, on === 2: the hidden field is a password field too, so that the keyboard shows
    // no suggestions of what is typed and keeps none of it; its manager of passwords may still offer to fill it in)
    const kind = (password) => {
        const type = password ? 'password' : 'text';
        if (field.type === type) return;
        field.type = type;
        field.autocomplete = password ? 'current-password' : 'off';
    };
    window.fhTextInput = (on) => {
        kind(on === 2);
        if (on) { field.value = ' '; field.focus({ preventScroll: true }); field.setSelectionRange(1, 1); android(true); }
        else { field.blur(); canvas.focus({ preventScroll: true }); android(false); }
    };
})();
