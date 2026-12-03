// the files and images of the clipboard and drag and drop out of the application (see fhclipboard.h); the Windows
// headers stay in this file, so their macros do not reach the rest of the program

#include "fhclipboard.h"
#include <string>
#include <vector>
#include <cstring>
#include <filesystem>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <ole2.h>
#endif

#ifdef _WIN32
namespace fhclip
{
// the DROPFILES block of files (wide paths, double zero terminated)
inline HGLOBAL MakeDropFiles(const std::vector<std::string> & files)
{
    std::wstring all;
    for(const std::string & f : files)
    {
        std::wstring w = std::filesystem::absolute(std::filesystem::path(f)).wstring();
        all += w;
        all.push_back(L'\0');
    }
    all.push_back(L'\0');
    size_t bytes = sizeof(DROPFILES) + all.size() * sizeof(wchar_t);
    HGLOBAL h = GlobalAlloc(GHND,bytes);
    if(h == nullptr)
    {
        return nullptr;
    }
    DROPFILES * df = (DROPFILES*)(GlobalLock(h));
    df->pFiles = sizeof(DROPFILES);
    df->fWide = TRUE;
    std::memcpy((char*)(df) + sizeof(DROPFILES),all.data(),all.size() * sizeof(wchar_t));
    GlobalUnlock(h);
    return h;
}
}
#endif

// the files on the clipboard, to paste them in a folder
bool FHCopyFilesToClipboard(const std::vector<std::string> & files)
{
    if(files.empty())
    {
        return false;
    }
#ifdef _WIN32
    HGLOBAL h = fhclip::MakeDropFiles(files);
    if(h == nullptr || !OpenClipboard(nullptr))
    {
        if(h) GlobalFree(h);
        return false;
    }
    EmptyClipboard();
    bool ok = SetClipboardData(CF_HDROP,h) != nullptr;
    CloseClipboard();
    if(!ok) GlobalFree(h);
    return ok;
#else
    return false;
#endif
}

// files dragged out of the application (blocks until they are dropped); Windows only
bool FHDragFilesOut(const std::vector<std::string> & files)
{
#ifdef _WIN32
    if(files.empty())
    {
        return false;
    }
    HRESULT ci = OleInitialize(nullptr);
    IDataObject * data = nullptr;
    if(FAILED(SHCreateDataObject(nullptr,0,nullptr,nullptr,IID_IDataObject,(void**)(&data))) || data == nullptr)
    {
        if(SUCCEEDED(ci)) OleUninitialize();
        return false;
    }
    FORMATETC fmt = {CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
    STGMEDIUM med = {};
    med.tymed = TYMED_HGLOBAL;
    med.hGlobal = fhclip::MakeDropFiles(files);
    bool ok = false;
    if(med.hGlobal != nullptr && SUCCEEDED(data->SetData(&fmt,&med,TRUE)))
    {
        DWORD effect = 0;
        ok = SUCCEEDED(SHDoDragDrop(nullptr,data,nullptr,DROPEFFECT_COPY,&effect)) && effect != DROPEFFECT_NONE;
    }
    data->Release();
    if(SUCCEEDED(ci)) OleUninitialize();
    return ok;
#else
    (void)files;
    return false;
#endif
}

// an image (rows from the top, 3 bytes per pixel) on the clipboard; Windows only
bool FHCopyImageToClipboard(int w, int h, const unsigned char * rgb)
{
#ifdef _WIN32
    if(w <= 0 || h <= 0 || rgb == nullptr)
    {
        return false;
    }
    int stride = ((w * 3) + 3) & ~3;
    size_t bytes = sizeof(BITMAPINFOHEADER) + (size_t)(stride) * h;
    HGLOBAL g = GlobalAlloc(GHND,bytes);
    if(g == nullptr)
    {
        return false;
    }
    unsigned char * p = (unsigned char*)(GlobalLock(g));
    BITMAPINFOHEADER * bi = (BITMAPINFOHEADER*)(p);
    bi->biSize = sizeof(BITMAPINFOHEADER);
    bi->biWidth = w;
    bi->biHeight = h;
    bi->biPlanes = 1;
    bi->biBitCount = 24;
    bi->biCompression = BI_RGB;
    unsigned char * px = p + sizeof(BITMAPINFOHEADER);
    for(int y = 0; y < h; y++)
    {
        //(a DIB is stored from the bottom row, blue first)
        const unsigned char * src = rgb + (size_t)(h - 1 - y) * w * 3;
        unsigned char * dst = px + (size_t)(y) * stride;
        for(int x = 0; x < w; x++)
        {
            dst[x * 3 + 0] = src[x * 3 + 2];
            dst[x * 3 + 1] = src[x * 3 + 1];
            dst[x * 3 + 2] = src[x * 3 + 0];
        }
    }
    GlobalUnlock(g);
    if(!OpenClipboard(nullptr))
    {
        GlobalFree(g);
        return false;
    }
    EmptyClipboard();
    bool ok = SetClipboardData(CF_DIB,g) != nullptr;
    CloseClipboard();
    if(!ok) GlobalFree(g);
    return ok;
#else
    (void)w; (void)h; (void)rgb;
    return false;
#endif
}

// the files on the clipboard (copied in a file manager); text: the lines that are existing files
std::vector<std::string> FHPastedFiles(const std::string & clipboard_text)
{
    std::vector<std::string> out;
#ifdef _WIN32
    if(OpenClipboard(nullptr))
    {
        HANDLE h = GetClipboardData(CF_HDROP);
        if(h != nullptr)
        {
            HDROP d = (HDROP)(h);
            UINT n = DragQueryFileW(d,0xFFFFFFFF,nullptr,0);
            for(UINT i = 0; i < n; i++)
            {
                UINT len = DragQueryFileW(d,i,nullptr,0);
                std::wstring w(len,L'\0');
                DragQueryFileW(d,i,w.data(),len + 1);
                out.push_back(std::filesystem::path(w).string());
            }
        }
        CloseClipboard();
    }
    if(!out.empty())
    {
        return out;
    }
#endif
    std::string line;
    for(size_t i = 0; i <= clipboard_text.size(); i++)
    {
        char ch = i < clipboard_text.size()? clipboard_text[i] : '\n';
        if(ch == '\n' || ch == '\r')
        {
            //(quotes around a path, as Windows "copy as path" gives)
            if(line.size() >= 2 && line.front() == '"' && line.back() == '"') line = line.substr(1,line.size() - 2);
            if(line.rfind("file://",0) == 0) line = line.substr(7);
            std::error_code ec;
            if(!line.empty() && line.size() < 1024 && std::filesystem::is_regular_file(std::filesystem::path(line),ec))
            {
                out.push_back(line);
            }
            line.clear();
        }else
        {
            line.push_back(ch);
        }
    }
    return out;
}

