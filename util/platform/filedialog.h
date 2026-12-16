#ifndef PORTABLE_FILE_DIALOG_H
#define PORTABLE_FILE_DIALOG_H

#include <string>
#include <vector>
#include <stdexcept>
#include <mutex>
#include <condition_variable>
#include <algorithm>
#include <sstream>

//
// This header provides two functions in the PortableDialog namespace:
//
//   • openFileDialog(filetypes, save, multiple)
//   • openFolderDialog(save, multiple)
//
// The “filetypes” parameter is a vector of (extension, description) pairs
// (e.g. { {"png", "PNG Files"}, {"jpg", "JPEG Files"} }).
//
// The file dialog supports both open– and save–modes (save mode shows an
// overwrite prompt and disallows multiple file selection).
//
// The folder dialog now supports a “save” option (default true) to indicate
// that the dialog is used to choose a destination folder (if the native API
// supports such a distinction). Note that on many platforms this flag is ignored,
// and multiple–folder selection is not supported.
//
// In all cases the “last used directory” is stored (thread–safely) so that subsequent
// dialogs can initialize in that folder.
//

/// Open a file–selection dialog.
/// @param filetypes a vector of (extension, description) pairs
/// @param save if true, a “save” dialog is shown (multiple must be false)
/// @param multiple if true, multiple files may be selected (only in open mode)
std::vector<std::string> openFileDialog(
    const std::vector<std::pair<std::string, std::string>>& filetypes,
    bool save = false,
    bool multiple = false);

/// Open a folder–selection dialog.
/// @param save if true (the default), indicates the dialog is used for saving;
///             note that on many platforms this flag is ignored.
/// @param multiple if true, multiple folders may be selected (not supported on most platforms)
std::vector<std::string> openFolderDialog(bool save = true, bool multiple = false);


// ─────────────────────────────────────────────────────────────────────────────
//  IMPLEMENTATION
// ─────────────────────────────────────────────────────────────────────────────

// A global (thread–safe) “last directory” is stored so that dialogs can start
// in the last–used location.
static std::mutex lastDirMutex;
static std::string lastDirectory; // e.g., "C:\\Users\\User\\Documents" or "/home/user"

static void updateLastDirectory(const std::string &path) {
    std::lock_guard<std::mutex> lock(lastDirMutex);
    // Extract the directory portion (works for both Windows and Unix paths)
    size_t pos = path.find_last_of("\\/");
    if (pos != std::string::npos)
        lastDirectory = path.substr(0, pos);
}

//
// ─── WINDOWS IMPLEMENTATION ─────────────────────────────────────────────────────
//
#ifdef _WIN32

#include <windows.h>
#include <commdlg.h>
#include <shlobj.h> // for folder selection

inline std::vector<std::string> openFileDialog(
    const std::vector<std::pair<std::string, std::string>>& filetypes,
    bool save,
    bool multiple)
{
    constexpr int FILE_DIALOG_MAX_BUFFER = 16384;
    if (save && multiple)
        throw std::invalid_argument("Cannot have both save and multiple=true.");

    std::vector<std::string> result;
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    wchar_t fileBuffer[FILE_DIALOG_MAX_BUFFER] = {0};
    ofn.lStructSize = sizeof(OPENFILENAMEW);
    ofn.lpstrFile = fileBuffer;
    ofn.nMaxFile = FILE_DIALOG_MAX_BUFFER;
    ofn.nFilterIndex = 1;

    // Build the filter string.
    std::string filter;
    if (!save && filetypes.size() > 1) {
        filter.append("Supported Files (");
        for (size_t i = 0; i < filetypes.size(); ++i) {
            filter.append("*.");
            filter.append(filetypes[i].first);
            if (i + 1 < filetypes.size())
                filter.append(";");
        }
        filter.append(")");
        filter.push_back('\0');
        for (size_t i = 0; i < filetypes.size(); ++i) {
            filter.append("*.");
            filter.append(filetypes[i].first);
            if (i + 1 < filetypes.size())
                filter.append(";");
        }
        filter.push_back('\0');
    }
    for (auto &pair : filetypes) {
        filter.append(pair.second);
        filter.append(" (*.");
        filter.append(pair.first);
        filter.append(")");
        filter.push_back('\0');
        filter.append("*.");
        filter.append(pair.first);
        filter.push_back('\0');
    }
    filter.push_back('\0');

    // Convert filter to a wide string.
    int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, filter.c_str(), -1, NULL, 0);
    std::wstring wfilter(sizeNeeded, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, filter.c_str(), -1, &wfilter[0], sizeNeeded);
    ofn.lpstrFilter = wfilter.c_str();

    // Set the initial directory from the global variable, if available.
    {
        std::lock_guard<std::mutex> lock(lastDirMutex);
        if (!lastDirectory.empty()) {
            std::wstring wdir(lastDirectory.begin(), lastDirectory.end());
            ofn.lpstrInitialDir = wdir.c_str();
        }
    }

    if (save) {
        ofn.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT;
        if (GetSaveFileNameW(&ofn) == FALSE)
            return {};
    } else {
        ofn.Flags = OFN_EXPLORER | OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST;
        if (multiple)
            ofn.Flags |= OFN_ALLOWMULTISELECT;
        if (GetOpenFileNameW(&ofn) == FALSE)
            return {};
    }

    // Parse the returned buffer.
    size_t i = 0;
    while (fileBuffer[i] != L'\0') {
        std::wstring wstr(&fileBuffer[i]);
        int utf8Size = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, NULL, 0, NULL, NULL);
        std::string filename(utf8Size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &filename[0], utf8Size, NULL, NULL);
        if (!filename.empty() && filename.back() == '\0')
            filename.pop_back();
        result.push_back(filename);
        i += wstr.size() + 1;
    }
    // When multiple files are selected, the first element is the folder.
    if (result.size() > 1) {
        std::string folder = result[0];
        for (size_t j = 1; j < result.size(); ++j)
            result[j] = folder + "\\" + result[j];
        result.erase(result.begin());
    }
    if (!result.empty())
        updateLastDirectory(result.front());
    return result;
}

inline std::vector<std::string> openFolderDialog(bool /*save*/, bool multiple)
{
    if (multiple)
        throw std::invalid_argument("Multiple folder selection is not supported on Windows.");
    // For folder selection on Windows, we use SHBrowseForFolderW.
    // The 'save' flag is ignored here.
    // The new style dialog needs COM (OLE) on this thread: without it the dialog crashes.
    HRESULT ole = OleInitialize(nullptr);
    struct OleGuard { HRESULT hr; ~OleGuard() { if (SUCCEEDED(hr)) OleUninitialize(); } } ole_guard{ole};
    BROWSEINFOW bi = {0};
    bi.hwndOwner = GetActiveWindow();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX;
    wchar_t path[MAX_PATH] = {0};
    bi.lpszTitle = L"Select Folder";
    bi.pszDisplayName = path;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (pidl != nullptr) {
        if (SHGetPathFromIDListW(pidl, path)) {
            CoTaskMemFree(pidl);
            int utf8Size = WideCharToMultiByte(CP_UTF8, 0, path, -1, NULL, 0, NULL, NULL);
            std::string folder(utf8Size, '\0');
            WideCharToMultiByte(CP_UTF8, 0, path, -1, &folder[0], utf8Size, NULL, NULL);
            if (!folder.empty() && folder.back() == '\0')
                folder.pop_back();
            updateLastDirectory(folder);
            return { folder };
        }
        CoTaskMemFree(pidl);
    }
    return {};
}

//
// ─── macOS IMPLEMENTATION ────────────────────────────────────────────────────────
//
#elif defined(__APPLE__)

#include <cstdio>
#include <array>
#include "processrun.h"

// a text as a string of AppleScript (in quotes, with its backslashes and quotes escaped)
inline std::string appleScriptString(const std::string & s)
{
    std::string r = "\"";
    for (char c : s) {
        if (c == '\\' || c == '"')
            r += '\\';
        r += c;
    }
    return r + "\"";
}

// runs a script of osascript (as one argument: no shell) and gives its output without line ends
inline std::string runAppleScript(const std::string & script)
{
    std::string output;
    ProcessCapture("osascript", {"-e", script}, output, false);
    output.erase(std::remove(output.begin(), output.end(), '\n'), output.end());
    return output;
}

inline std::vector<std::string> openFileDialog(
    const std::vector<std::pair<std::string, std::string>>& filetypes,
    bool save,
    bool multiple)
{
    std::string script;
    if (save) {
        // "Save As" file dialog.
        script = "tell application \"System Events\" to return POSIX path of (choose file name)";
    } else {
        script = "tell application \"System Events\" to return POSIX path of (choose file";
        if (multiple)
            script += " with multiple selections allowed";
        if (!filetypes.empty()) {
            script += " of type {";
            for (size_t i = 0; i < filetypes.size(); ++i) {
                script += appleScriptString(filetypes[i].first);
                if (i + 1 < filetypes.size())
                    script += ", ";
            }
            script += "}";
        }
        script += ")";
    }
    std::string output = runAppleScript(script);
    std::vector<std::string> result;
    if (!output.empty()) {
        result.push_back(output);
        updateLastDirectory(output);
    }
    return result;
}

inline std::vector<std::string> openFolderDialog(bool /*save*/, bool multiple)
{
    if (multiple)
        throw std::invalid_argument("Multiple folder selection is not supported on macOS.");
    // AppleScript does not differentiate between save and open for folder selection.
    std::string script = "tell application \"System Events\" to return POSIX path of (choose folder)";
    std::string output = runAppleScript(script);
    std::vector<std::string> result;
    if (!output.empty()) {
        result.push_back(output);
        updateLastDirectory(output);
    }
    return result;
}

//
// ─── EMSCRIPTEN (WebAssembly) IMPLEMENTATION ─────────────────────────────────────
//
#elif defined(__EMSCRIPTEN__)

#include <emscripten.h>
#include <emscripten/html5.h>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>

// A page can not wait for the file picker of the browser: it hands the files over later, when the person has chosen
// them (and the thread of the page, which draws the interface, may not block). So in a page:
// - openFileDialog opens the picker and returns no files at once;
// - the page copies the chosen files into the file system of the program, /uploads/<name> (a folder: its files with
//   their folders), and calls fhFileDialogChosen (wasm/glfw_web.cpp);
// - the program takes them in its next frame (FHFileDialogTake): to the function given to openFileDialogThen, else
//   opened as data (the shell, visualization/ui/fhshell.cpp).
// Saving: a page has no save dialog, so a save dialog returns a path in /downloads (a name of the time, with the first
// extension of the dialog) at once; when the program has written it, and it no longer changes for 2 seconds, the page
// hands it to the person (FHFileDialogDownloads, every frame): a download in a browser, the "save as" of Android in the
// app (window.fhDownload, wasm/app/index.html). A folder: every file written in it, each once.
struct FHFileDialogPick
{
    std::vector<std::string> files;
    std::function<void(const std::vector<std::string> &)> then;   // empty: opened as data
};

inline std::mutex emsMutex;
inline std::function<void(const std::vector<std::string> &)> emsThen;   // of the picker that is open
inline std::vector<FHFileDialogPick> emsReady;

// files and folders to hand over once written: per path its size and time of the last change seen, and when it was
// first watched (given up after 3 hours: a dialog whose file is never written)
struct FHDownloadWatch
{
    std::uintmax_t size = 0;
    long long mtime = 0;
    double changed = 0.0;   // seconds (steady clock) of the last change seen
    bool seen = false;
};
inline std::map<std::string, double> emsSaveTargets;                 // path, the time it was given (seconds)
inline std::map<std::string, FHDownloadWatch> emsWatch;              // a file to hand over, by path
inline std::map<std::string, bool> emsHanded;                        // files handed over (of a folder: once each)

inline double emsNow()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// a path in /downloads for a save dialog: "fasthazard-20261216-081902.tif" (the first extension of the dialog), or a
// folder of that name
inline std::string emsSavePath(const std::vector<std::pair<std::string, std::string>> & filetypes, bool folder)
{
    std::string ext;
    for (const auto & p : filetypes)
    {
        std::string e = p.first.substr(0, p.first.find(';'));
        if (!e.empty() && e != "*") { ext = e; break; }
    }
    std::time_t t = std::time(nullptr);
    char stamp[32];
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", std::localtime(&t));
    std::error_code ec;
    std::filesystem::create_directories("/downloads", ec);
    std::string path = std::string("/downloads/fasthazard-") + stamp + (folder || ext.empty() ? "" : "." + ext);
    // (two saves in one second: a number)
    for (int i = 2; std::filesystem::exists(path, ec) || emsSaveTargets.count(path); i++)
        path = std::string("/downloads/fasthazard-") + stamp + "-" + std::to_string(i) + (folder || ext.empty() ? "" : "." + ext);
    if (folder) std::filesystem::create_directories(path, ec);
    std::lock_guard<std::mutex> lock(emsMutex);
    emsSaveTargets[path] = emsNow();
    return path;
}

// the files written to the paths of the save dialogs, handed over when they no longer change (every frame; cheap: a
// few stats)
inline void FHFileDialogDownloads()
{
    std::vector<std::pair<std::string, std::string>> hand;   // path, name
    {
        std::lock_guard<std::mutex> lock(emsMutex);
        if (emsSaveTargets.empty()) return;
        const double now = emsNow();
        std::error_code ec;
        // the files of each target: the file itself (a caller may add an extension: the same name with any extension),
        // or the files in a folder
        std::vector<std::string> files;
        for (auto it = emsSaveTargets.begin(); it != emsSaveTargets.end();)
        {
            std::filesystem::path t(it->first);
            if (std::filesystem::is_directory(t, ec))
            {
                for (auto d = std::filesystem::recursive_directory_iterator(t, ec); !ec && d != std::filesystem::recursive_directory_iterator(); d.increment(ec))
                    if (d->is_regular_file(ec)) files.push_back(d->path().string());
            }
            else
            {
                for (auto d = std::filesystem::directory_iterator(t.parent_path(), ec); !ec && d != std::filesystem::directory_iterator(); d.increment(ec))
                {
                    std::filesystem::path f = d->path();
                    if (d->is_regular_file(ec) && (f == t || f.parent_path() / f.stem() == t || f.parent_path() / f.stem() == t.parent_path() / t.stem()))
                        files.push_back(f.string());
                }
            }
            // (3 hours without a file: the dialog was left)
            if (now - it->second > 3 * 3600.0) it = emsSaveTargets.erase(it); else ++it;
        }
        for (const std::string & f : files)
        {
            if (emsHanded.count(f)) continue;
            FHDownloadWatch & w = emsWatch[f];
            std::uintmax_t size = std::filesystem::file_size(f, ec);
            long long mt = (long long)std::filesystem::last_write_time(f, ec).time_since_epoch().count();
            if (!w.seen || size != w.size || mt != w.mtime) { w.seen = true; w.size = size; w.mtime = mt; w.changed = now; continue; }
            if (size > 0 && now - w.changed >= 2.0)
            {
                hand.push_back({f, std::filesystem::path(f).filename().string()});
                emsHanded[f] = true;
                emsWatch.erase(f);
                // (a file target is done; a folder keeps being watched for more files)
                if (emsSaveTargets.count(f)) emsSaveTargets.erase(f);
            }
        }
    }
    for (const auto & h : hand)
    {
        MAIN_THREAD_EM_ASM({
            if (window.fhDownload) window.fhDownload(UTF8ToString($0), UTF8ToString($1));
            else console.error('no window.fhDownload: ' + UTF8ToString($0) + ' is not handed over');
        }, h.first.c_str(), h.second.c_str());
    }
}

// the files the page wrote (/uploads/.chosen, one path a line): for the next frame (called by fhFileDialogChosen)
inline void FHFileDialogDeliver()
{
    FHFileDialogPick pick;
    std::ifstream in("/uploads/.chosen");
    std::string line;
    while(std::getline(in,line))
    {
        if(!line.empty()) pick.files.push_back(line);
    }
    std::lock_guard<std::mutex> lock(emsMutex);
    pick.then = std::move(emsThen);
    emsThen = nullptr;
    if(!pick.files.empty()) emsReady.push_back(std::move(pick));
}

// the files chosen since the last call (the shell takes them every frame)
inline std::vector<FHFileDialogPick> FHFileDialogTake()
{
    std::lock_guard<std::mutex> lock(emsMutex);
    std::vector<FHFileDialogPick> r;
    r.swap(emsReady);
    return r;
}

// opens the picker of the browser (an invisible file input): folder (webkitdirectory), several files, the extensions
// it offers (accept: ".tif,.gpkg")
inline void runEmscriptenFileDialog(bool folder, bool multiple, const std::string & accept,
                                    std::function<void(const std::vector<std::string> &)> then)
{
    {
        std::lock_guard<std::mutex> lock(emsMutex);
        emsThen = std::move(then);
    }
    MAIN_THREAD_EM_ASM({
        var multiple = $0;
        var folder = $1;
        var accept = UTF8ToString($2);
        var input = document.createElement('input');
        input.type = 'file';
        if (multiple) input.multiple = true;
        if (folder) input.webkitdirectory = true;
        if (accept.length > 0) input.accept = accept;
        input.style.display = 'none';
        document.body.appendChild(input);
        var done = function(paths) {
            if (input.parentNode) input.parentNode.removeChild(input);
            try { FS.mkdirTree('/uploads'); } catch (e) { }
            FS.writeFile('/uploads/.chosen', paths.join('\n'));
            _fhFileDialogChosen();
        };
        input.onchange = async function() {
            var paths = [];
            for (const f of Array.from(input.files)) {
                var p = '/uploads/' + (f.webkitRelativePath || f.name);
                try {
                    FS.mkdirTree(p.substring(0, p.lastIndexOf('/')));
                    FS.writeFile(p, new Uint8Array(await f.arrayBuffer()));
                    paths.push(p);
                } catch (e) { console.error('could not copy ' + f.name + ' into the program: ' + e); }
            }
            done(paths);
        };
        input.addEventListener('cancel', function() { done([]); });
        input.click();
    }, multiple ? 1 : 0, folder ? 1 : 0, accept.c_str());
}

inline std::string emsAccept(const std::vector<std::pair<std::string, std::string>> & filetypes)
{
    // ".tif,.tiff,.gpkg" (a type of several extensions has them as "tif;tiff"; "*" is any file: no filter)
    std::string accept;
    for (const auto & p : filetypes)
    {
        std::stringstream ss(p.first);
        std::string e;
        while (std::getline(ss, e, ';'))
        {
            if (e.empty() || e == "*") continue;
            if (!accept.empty()) accept += ",";
            accept += "." + e;
        }
    }
    return accept;
}

inline std::vector<std::string> openFileDialog(
    const std::vector<std::pair<std::string, std::string>>& filetypes,
    bool save,
    bool multiple)
{
    if (save)
    {
        return {emsSavePath(filetypes, false)};
    }
    runEmscriptenFileDialog(false, multiple, emsAccept(filetypes), nullptr);
    return {};
}

inline std::vector<std::string> openFolderDialog(bool save, bool /*multiple*/)
{
    if (save)
    {
        return {emsSavePath({}, true)};
    }
    runEmscriptenFileDialog(true, false, "", nullptr);
    return {};
}

// a folder to a function, when it is chosen: in a page its files are copied into /uploads/<folder>, and the function
// gets that folder
inline void openFolderDialogThen(std::function<void(const std::string &)> then)
{
    runEmscriptenFileDialog(true, false, "", [then](const std::vector<std::string> & files)
    {
        // (/uploads/<folder>/...: the first folder below /uploads)
        std::string f = files.empty() ? std::string() : files[0];
        size_t a = f.find('/', std::string("/uploads/").size());
        if (then && !f.empty()) then(a == std::string::npos ? f.substr(0, f.rfind('/')) : f.substr(0, a));
    });
}

// the files to a function, when they are chosen (in a page: in a later frame; elsewhere: at once)
inline void openFileDialogThen(const std::vector<std::pair<std::string, std::string>> & filetypes, bool multiple,
                               std::function<void(const std::vector<std::string> &)> then)
{
    runEmscriptenFileDialog(false, multiple, emsAccept(filetypes), std::move(then));
}

//
// ─── FALLBACK (Linux / Other using Zenity) ──────────────────────────────────────
//
#else

#include <cstdio>
#include <array>
#include "processrun.h"

// runs zenity with its arguments (no shell: a folder or a filter is one argument, nothing in it a command); its output
// without the last line end, empty when cancelled
inline std::string runZenity(const std::vector<std::string> & args)
{
    std::string output;
    if (ProcessCapture("zenity", args, output, false) < 0)
        throw std::runtime_error("zenity could not be started (install zenity for the file dialogs)");
    if (!output.empty() && output.back() == '\n')
        output.pop_back();
    return output;
}

inline std::vector<std::string> openFileDialog(
    const std::vector<std::pair<std::string, std::string>>& filetypes,
    bool save,
    bool multiple)
{
    std::vector<std::string> args = {"--file-selection"};
    if (multiple) {
        args.push_back("--multiple");
        args.push_back("--separator=\n");
    }
    if (save)
        args.push_back("--save");
    if (!filetypes.empty()) {
        std::string filter;
        for (size_t i = 0; i < filetypes.size(); ++i) {
            filter += "*." + filetypes[i].first;
            if (i + 1 < filetypes.size())
                filter += " ";
        }
        args.push_back("--file-filter=" + filter);
    }
    {
        std::lock_guard<std::mutex> lock(lastDirMutex);
        if (!lastDirectory.empty())
            args.push_back("--filename=" + lastDirectory + "/");
    }
    std::string output = runZenity(args);

    //cancelled
    if (output.empty())
        return {};

    std::vector<std::string> result;
    if (multiple) {
        size_t start = 0;
        size_t pos = 0;
        while ((pos = output.find('\n', start)) != std::string::npos) {
            result.push_back(output.substr(start, pos - start));
            start = pos + 1;
        }
        if (start < output.size())
            result.push_back(output.substr(start));
    } else {
        result.push_back(output);
    }
    if (!result.empty())
        updateLastDirectory(result.front());
    return result;
}

inline std::vector<std::string> openFolderDialog(bool save, bool multiple)
{
    if (multiple)
        throw std::invalid_argument("Multiple folder selection is not supported with zenity.");
    std::vector<std::string> args = {"--file-selection", "--directory"};
    if (save)
        args.push_back("--save");
    {
        std::lock_guard<std::mutex> lock(lastDirMutex);
        if (!lastDirectory.empty())
            args.push_back("--filename=" + lastDirectory + "/");
    }
    std::string output = runZenity(args);
    std::vector<std::string> result;
    if (!output.empty()) {
        result.push_back(output);
        updateLastDirectory(output);
    }
    return result;
}

#endif // OS-specific implementations

#if !defined(__EMSCRIPTEN__)
#include <functional>
// the files to a function, when they are chosen (at once here; in a page in a later frame, see above)
inline void openFileDialogThen(const std::vector<std::pair<std::string, std::string>> & filetypes, bool multiple,
                               std::function<void(const std::vector<std::string> &)> then)
{
    std::vector<std::string> files = openFileDialog(filetypes, false, multiple);
    if (!files.empty() && then) then(files);
}

// a folder to a function, when it is chosen (at once here)
inline void openFolderDialogThen(std::function<void(const std::string &)> then)
{
    std::vector<std::string> res = openFolderDialog(false, false);
    if (!res.empty() && then) then(res[0]);
}
#endif


#endif // PORTABLE_FILE_DIALOG_H
