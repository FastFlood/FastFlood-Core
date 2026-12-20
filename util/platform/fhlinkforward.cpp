// A link to the FastHazard of this user that is open already (fhlinkforward.h)
#include "fhlinkforward.h"

#include <thread>
#include <vector>

namespace
{
constexpr size_t kMaxMessage = 100000;
}

#if defined(__EMSCRIPTEN__)

bool FHForwardLink(const std::string &)
{
    return false;
}

void FHListenForLinks(std::function<void(const std::string &)>)
{
}

#elif defined(_WIN32)

#include <windows.h>

namespace
{
// \\.\pipe\FastHazardLinks-<user>: the user name, letters and digits only
std::wstring PipeName()
{
    wchar_t user[257] = {0};
    DWORD n = 257;
    std::wstring u;
    if(GetUserNameW(user,&n))
    {
        for(const wchar_t * p = user; *p != 0; p++)
        {
            if(iswalnum(*p)) u += *p;
        }
    }
    return L"\\\\.\\pipe\\FastHazardLinks-" + (u.empty()? std::wstring(L"user") : u);
}
}

bool FHForwardLink(const std::string & link)
{
    if(link.empty() || link.size() > kMaxMessage) return false;
    const std::wstring name = PipeName();
    HANDLE h = CreateFileW(name.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    if(h == INVALID_HANDLE_VALUE && GetLastError() == ERROR_PIPE_BUSY && WaitNamedPipeW(name.c_str(),2000))
    {
        h = CreateFileW(name.c_str(),GENERIC_WRITE,0,nullptr,OPEN_EXISTING,0,nullptr);
    }
    if(h == INVALID_HANDLE_VALUE)
    {
        return false;   // none open (or not of this user)
    }
    DWORD written = 0;
    bool ok = WriteFile(h,link.data(),(DWORD)link.size(),&written,nullptr) && written == (DWORD)link.size();
    FlushFileBuffers(h);
    CloseHandle(h);
    return ok;
}

void FHListenForLinks(std::function<void(const std::string &)> got)
{
    std::thread([got]()
    {
        const std::wstring name = PipeName();
        // (the first instance of the name: when another FastHazard of this user listens already, this one does not)
        HANDLE h = CreateNamedPipeW(name.c_str(),PIPE_ACCESS_INBOUND | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                                    1,0,65536,0,nullptr);
        if(h == INVALID_HANDLE_VALUE)
        {
            return;
        }
        for(;;)
        {
            bool connected = ConnectNamedPipe(h,nullptr)? true : (GetLastError() == ERROR_PIPE_CONNECTED);
            if(connected)
            {
                std::string msg;
                char buf[4096];
                DWORD n = 0;
                while(msg.size() <= kMaxMessage && ReadFile(h,buf,sizeof(buf),&n,nullptr) && n > 0)
                {
                    msg.append(buf,n);
                }
                if(!msg.empty() && msg.size() <= kMaxMessage) got(msg);
            }
            DisconnectNamedPipe(h);
        }
    }).detach();
}

#else

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace
{
// the socket in the runtime folder of the user (only theirs), else in ~/.fasthazard (made readable by them alone)
std::string SocketPath()
{
    const char * run = std::getenv("XDG_RUNTIME_DIR");
    struct stat st;
    if(run != nullptr && run[0] == '/' && stat(run,&st) == 0 && S_ISDIR(st.st_mode) && st.st_uid == getuid())
    {
        return std::string(run) + "/fasthazard-links.sock";
    }
    const char * home = std::getenv("HOME");
    if(home == nullptr)
    {
        return "";
    }
    std::string dir = std::string(home) + "/.fasthazard";
    std::error_code ec;
    std::filesystem::create_directories(dir,ec);
    chmod(dir.c_str(),0700);
    return dir + "/links.sock";
}

bool Address(const std::string & path, sockaddr_un & a)
{
    std::memset(&a,0,sizeof(a));
    a.sun_family = AF_UNIX;
    if(path.empty() || path.size() >= sizeof(a.sun_path)) return false;
    std::memcpy(a.sun_path,path.c_str(),path.size());
    return true;
}

// the peer is this user
bool SameUser(int fd)
{
#if defined(__APPLE__)
    uid_t uid = 0;
    gid_t gid = 0;
    return getpeereid(fd,&uid,&gid) == 0 && uid == getuid();
#elif defined(SO_PEERCRED)
    struct ucred cred;
    socklen_t len = sizeof(cred);
    return getsockopt(fd,SOL_SOCKET,SO_PEERCRED,&cred,&len) == 0 && cred.uid == getuid();
#else
    (void)fd;
    return true;    // (the socket is readable by the user alone)
#endif
}
}

bool FHForwardLink(const std::string & link)
{
    if(link.empty() || link.size() > kMaxMessage) return false;
    sockaddr_un a;
    if(!Address(SocketPath(),a)) return false;
    int fd = socket(AF_UNIX,SOCK_STREAM,0);
    if(fd < 0) return false;
    bool ok = connect(fd,reinterpret_cast<sockaddr *>(&a),sizeof(a)) == 0;
    size_t sent = 0;
    while(ok && sent < link.size())
    {
        ssize_t n = send(fd,link.data() + sent,link.size() - sent,0);
        if(n <= 0) { ok = false; break; }
        sent += (size_t)n;
    }
    close(fd);
    return ok;
}

void FHListenForLinks(std::function<void(const std::string &)> got)
{
    const std::string path = SocketPath();
    sockaddr_un a;
    if(!Address(path,a)) return;
    int fd = socket(AF_UNIX,SOCK_STREAM,0);
    if(fd < 0) return;
    if(bind(fd,reinterpret_cast<sockaddr *>(&a),sizeof(a)) != 0)
    {
        // another FastHazard of this user listens (it keeps the links), or a socket left by one that ended
        int probe = socket(AF_UNIX,SOCK_STREAM,0);
        bool alive = probe >= 0 && connect(probe,reinterpret_cast<sockaddr *>(&a),sizeof(a)) == 0;
        if(probe >= 0) close(probe);
        if(alive || unlink(path.c_str()) != 0 || bind(fd,reinterpret_cast<sockaddr *>(&a),sizeof(a)) != 0)
        {
            close(fd);
            return;
        }
    }
    chmod(path.c_str(),0600);
    if(listen(fd,4) != 0)
    {
        close(fd);
        return;
    }
    std::thread([fd, got]()
    {
        for(;;)
        {
            int c = accept(fd,nullptr,nullptr);
            if(c < 0)
            {
                if(errno == EINTR) continue;
                return;
            }
            // (a peer that sends nothing does not hold the thread)
            timeval tv{2,0};
            setsockopt(c,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv));
            std::string msg;
            if(SameUser(c))
            {
                char buf[4096];
                for(;;)
                {
                    ssize_t n = recv(c,buf,sizeof(buf),0);
                    if(n <= 0) break;
                    msg.append(buf,(size_t)n);
                    if(msg.size() > kMaxMessage) { msg.clear(); break; }
                }
            }
            close(c);
            if(!msg.empty()) got(msg);
        }
    }).detach();
}

#endif
