#include "save_migration.h"
#include "kernel/crypto.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
namespace heroes {
bool UpgradeLegacySignature(std::span<uint8_t> file, const uint8_t title_key[16]) {
    if (file.size() <= 20) return false;
    uint8_t digest[20];
    crypto::Hmac(title_key, 16, file.data()+20, file.size()-20, nullptr, 0, digest);
    if (std::memcmp(file.data(), digest, 20)==0) return false;
    const uint8_t legacy[16]{};
    uint8_t old_digest[20];
    crypto::Hmac(legacy, 16, file.data()+20, file.size()-20, nullptr, 0, old_digest);
    if (std::memcmp(file.data(), old_digest, 20)!=0) return false;
    std::memcpy(file.data(), digest, 20);
    return true;
}
namespace {
constexpr uintmax_t kMaxFile = 128ull*1024*1024;
bool PlainDirectory(const fs::path& p) {
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY) && !(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
bool PlainFile(const fs::path& p) {
    DWORD a=GetFileAttributesW(p.c_str());
    return a!=INVALID_FILE_ATTRIBUTES && !(a&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT));
}
void EnsureDirectory(const fs::path& p) {
    if (!fs::exists(p)) fs::create_directory(p);
    if (!PlainDirectory(p)) throw std::runtime_error("Unsafe backup path");
}
std::vector<uint8_t> Read(const fs::path& p) {
    auto n=fs::file_size(p);
    if (n<=20 || n>kMaxFile) return {};
    std::vector<uint8_t> b(static_cast<size_t>(n));
    std::ifstream in(p,std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(b.data()),static_cast<std::streamsize>(n)) || in.peek()!=EOF)
        throw std::runtime_error("Save read failed");
    return b;
}
void WriteNew(const fs::path& p,std::span<const uint8_t> b) {
    HANDLE f=CreateFileW(p.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if (f==INVALID_HANDLE_VALUE) throw std::runtime_error("Cannot create migration backup/staging file");
    DWORD count=0;bool ok=WriteFile(f,b.data(),static_cast<DWORD>(b.size()),&count,nullptr)&&count==b.size()&&FlushFileBuffers(f);
    CloseHandle(f);if(!ok)throw std::runtime_error("Cannot write migration backup/staging file");
}
}
SaveMigrationResult MigrateLegacySaves(const fs::path& hdd,const fs::path& backup_root,const uint8_t key[16]) {
    SaveMigrationResult result;fs::path backup;
    if(!PlainDirectory(hdd)||!PlainDirectory(hdd/L"E"))return result;
    for(const auto* kind:{L"UDATA",L"TDATA"}) {
        auto area=hdd/L"E"/kind, title=area/L"49470013";
        if(!PlainDirectory(area)||!PlainDirectory(title))continue;
        try {
            for(auto it=fs::recursive_directory_iterator(title,fs::directory_options::skip_permission_denied);it!=fs::recursive_directory_iterator();++it) {
                const auto p=it->path();
                if(PlainDirectory(p))continue;
                it.disable_recursion_pending();if(!PlainFile(p))continue;
                try {
                    auto original=Read(p), updated=original;
                    if(!UpgradeLegacySignature(updated,key))continue;
                    if(backup.empty()) {
                        EnsureDirectory(backup_root);
                        const auto stem=L"legacy-signature-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
                        for(unsigned i=0;i<100;i++) {
                            auto candidate=backup_root/(stem+L"-"+std::to_wstring(i));
                            if(fs::create_directory(candidate)){backup=candidate;break;}
                        }
                        if(backup.empty())throw std::runtime_error("Cannot allocate unique backup directory");
                    }
                    // Each backup occupies a unique directory, mirroring its save path.
                    auto saved=backup/fs::path(kind)/p.lexically_relative(title);
                    fs::path parent=backup;for(const auto& piece:saved.parent_path().lexically_relative(backup)){parent/=piece;EnsureDirectory(parent);}
                    WriteNew(saved,original);
                    auto stage=backup/(L"staging-"+std::to_wstring(result.migrated)+L"-"+std::to_wstring(result.errors));
                    WriteNew(stage,updated);
                    if(Read(saved)!=original||Read(stage)!=updated||Read(p)!=original)throw std::runtime_error("Save or backup changed during migration");
                    fs::last_write_time(stage,fs::last_write_time(p));
                    if(!MoveFileExW(stage.c_str(),p.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Atomic save replacement failed");
                    ++result.migrated;
                }catch(...){++result.errors;}
            }
        }catch(...){++result.errors;}
    }
    return result;
}
}
