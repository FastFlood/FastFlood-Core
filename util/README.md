# util

Small helpers without a subject of their own: colors, intervals, images, dates, base64, JSON helpers, OpenCL
(`cl/`), and:

- `platform/`: paths, the executable folder, file dialogs, settings, opening files in the system, the crash handler,
  the console of the window program (`fhconsole.h`), the clipboard and dragging files out (`fhclipboard.*`)
- `keytoken.h`, `auth.h`, `authsecrets.h`: the data token of a key (made with the salt of an official build, or
  given by the authentication service); `session.h`: signing in to the account in the application
