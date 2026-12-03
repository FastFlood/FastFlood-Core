#ifndef FHSPLASH_H
#define FHSPLASH_H

// The splash screen of the application: a small window without borders with the logo and a moving bar, shown while
// the interface starts (FHSplashShow before anything else, FHSplashClose when the main window is ready).

// shows the splash (makes no context current afterwards)
void FHSplashShow();
// draws it again (between long steps of the start)
void FHSplashUpdate();
// closes it, after at least min_seconds on the screen; the context that was current stays current
void FHSplashClose(double min_seconds = 0.8);

#endif // FHSPLASH_H
