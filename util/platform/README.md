# The platform layer

What differs between Windows, macOS, Linux and the browser (WebAssembly) is in this folder, so that the rest of the
code asks instead of testing `_WIN32`, `__APPLE__` or `__EMSCRIPTEN__` itself. A new platform (or a change of one) is
this folder. Start with `fhplatform.h`: which system, what it can do (`fhplatform::Caps()`: run programs, native file
dialogs, real files, opening links, the link handler, a credential store, GPU compute, a memory limit), environment
variables as UTF-8, the folders of the user, calendar times, path keys, the suffix of programs, opening UTF-8 paths.

| Header | What |
|---|---|
| `fhplatform.h` | the system, its capabilities, environment, the folders of the user, times, paths |
| `executablepath.h` | the path and folder of the program itself, the home folder |
| `processrun.h` | starting other programs, their output, stopping them (not in the browser) |
| `filedialog.h` | the open and save dialogs (in the browser: upload and download) |
| `fhsecretstore.h` | the credential store of the system (Windows Credential Manager, macOS Keychain, Secret Service) |
| `fhclipboard.h/.cpp` | the clipboard, also files and images |
| `openexternal.h` | opening a link or a file in another program, safely |
| `fhlinkhandler.h` | `fasthazard://` links of the website opening this program |
| `fileutils.h`, `pathutils.h` | files and paths |
| `fhdpi.h` | the DPI awareness of Windows |
| `fhconsole.h` | the console of a window program on Windows |
| `crashhandler.h` | a report with the stack when the program crashes |
| `fhcurltls.h` | the certificates for curl |
| `generalsettingsmanager.h/.cpp` | the settings file of the program |

Code outside this folder that still tests the platform itself (`python3 tools/dev/platform_report.py` lists it) is to
move here when it is touched: the graphics (`visualization/gl`, see `documentation/rendering-and-gpu.md`), the
scheduler of tasks (`visualization/fhscheduler.h`), the local server (`visualization/fhserver.cpp`), finding Python
(`visualization/fhtorch.h`), and the third-party code in `external/` (left as it is).
