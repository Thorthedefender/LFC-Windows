#include "crypto.hpp"
#include <stdexcept>
#include <cerrno>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/stat.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace lfc::offline {
#ifdef _WIN32
namespace {
struct File {HANDLE value=INVALID_HANDLE_VALUE;~File(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}};
void check(bool v){if(!v)throw std::runtime_error("Device cache unavailable");}
void no_link(HANDLE h){BY_HANDLE_FILE_INFORMATION info{};check(GetFileInformationByHandle(h,&info)!=FALSE);check(!(info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)));}
}
FileStorage::FileStorage(std::filesystem::path path):path_(std::move(path)){
    if(!path_.is_absolute()||path_.filename().empty())throw std::invalid_argument("Private absolute cache path required");
    DWORD attrs=GetFileAttributesW(path_.parent_path().c_str());check(attrs!=INVALID_FILE_ATTRIBUTES&&(attrs&FILE_ATTRIBUTE_DIRECTORY)&&!(attrs&FILE_ATTRIBUTE_REPARSE_POINT));
    auto lock=path_;lock+=L".lock";File file{CreateFileW(lock.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    check(file.value!=INVALID_HANDLE_VALUE);no_link(file.value);lock_=reinterpret_cast<std::intptr_t>(file.value);file.value=INVALID_HANDLE_VALUE;
}
FileStorage::~FileStorage(){if(lock_!=-1)CloseHandle(reinterpret_cast<HANDLE>(lock_));}
bool FileStorage::exists(){DWORD attrs=GetFileAttributesW(path_.c_str());if(attrs!=INVALID_FILE_ATTRIBUTES)return true;DWORD error=GetLastError();if(error!=ERROR_FILE_NOT_FOUND)throw std::runtime_error("Device cache inaccessible");return false;}
std::string FileStorage::read(){
    File f{CreateFileW(path_.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr)};
    check(f.value!=INVALID_HANDLE_VALUE);no_link(f.value);LARGE_INTEGER n{};check(GetFileSizeEx(f.value,&n)!=FALSE&&n.QuadPart>0&&n.QuadPart<=300000);
    std::string out(static_cast<std::size_t>(n.QuadPart),'\0');DWORD got=0;check(ReadFile(f.value,out.data(),static_cast<DWORD>(out.size()),&got,nullptr)!=FALSE&&got==out.size());return out;
}
void FileStorage::write(std::string_view bytes){
    check(!bytes.empty()&&bytes.size()<=300000);
    std::filesystem::path temp=path_;temp+=L".pending-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    File f{CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL|FILE_FLAG_WRITE_THROUGH,nullptr)};
    check(f.value!=INVALID_HANDLE_VALUE);
    DWORD n=0;bool ok=WriteFile(f.value,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)!=FALSE&&n==bytes.size()&&FlushFileBuffers(f.value)!=FALSE;
    CloseHandle(f.value);f.value=INVALID_HANDLE_VALUE;
    if(!ok||!MoveFileExW(temp.c_str(),path_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){DeleteFileW(temp.c_str());throw std::runtime_error("Device cache write failed");}
}
#else
namespace {
struct File {int fd;~File(){if(fd>=0)::close(fd);}};
void check(bool v){if(!v)throw std::runtime_error("Device cache unavailable");}
void safe_dir(const std::filesystem::path& path){struct stat s{};check(lstat(path.parent_path().c_str(),&s)==0&&S_ISDIR(s.st_mode)&&s.st_uid==geteuid()&&!(s.st_mode&077));}
}
FileStorage::FileStorage(std::filesystem::path path):path_(std::move(path)){
    if(!path_.is_absolute()||path_.filename().empty())throw std::invalid_argument("Private absolute cache path required");
    safe_dir(path_);auto lock=path_;lock+=".lock";File f{::open(lock.c_str(),O_RDWR|O_CREAT|O_NOFOLLOW,0600)};check(f.fd>=0);
    struct stat s{};check(fstat(f.fd,&s)==0&&S_ISREG(s.st_mode)&&s.st_uid==geteuid()&&!(s.st_mode&077));check(flock(f.fd,LOCK_EX|LOCK_NB)==0);lock_=f.fd;f.fd=-1;
}
FileStorage::~FileStorage(){if(lock_>=0)::close(static_cast<int>(lock_));}
bool FileStorage::exists(){struct stat s{};if(lstat(path_.c_str(),&s)==0)return true;if(errno!=ENOENT)throw std::runtime_error("Device cache inaccessible");return false;}
std::string FileStorage::read(){
    safe_dir(path_);File f{::open(path_.c_str(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK)};check(f.fd>=0);
    struct stat s{};check(fstat(f.fd,&s)==0&&S_ISREG(s.st_mode)&&s.st_uid==geteuid()&&!(s.st_mode&077)&&s.st_size>0&&s.st_size<=300000);
    std::string result(static_cast<std::size_t>(s.st_size),'\0');std::size_t total=0;
    while(total<result.size()){auto n=::read(f.fd,result.data()+total,result.size()-total);check(n>0);total+=static_cast<std::size_t>(n);}return result;
}
void FileStorage::write(std::string_view bytes){
    safe_dir(path_);check(!bytes.empty()&&bytes.size()<=300000);
    std::string temp=path_.string()+".pending-XXXXXX";File f{mkstemp(temp.data())};check(f.fd>=0);
    try{std::size_t total=0;while(total<bytes.size()){auto n=::write(f.fd,bytes.data()+total,bytes.size()-total);check(n>0);total+=static_cast<std::size_t>(n);}
        check(fsync(f.fd)==0);check(::close(f.fd)==0);f.fd=-1;check(::rename(temp.c_str(),path_.c_str())==0);
        File dir{::open(path_.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW)};check(dir.fd>=0&&fsync(dir.fd)==0);}
    catch(...){::unlink(temp.c_str());throw;}
}
#endif
}
