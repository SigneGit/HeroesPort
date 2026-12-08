#include "save_migration.h"
#include "kernel/crypto.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#include <cstring>
#include <cstdio>
#include <stdexcept>
namespace fs=std::filesystem;
using Bytes=std::vector<uint8_t>;
void Require(bool ok,const char* reason){if(!ok)throw std::runtime_error(reason);}
Bytes Read(const fs::path& p){std::ifstream in(p,std::ios::binary);return Bytes(std::istreambuf_iterator<char>(in),{});}
void Write(const fs::path& p,const Bytes& b){std::ofstream f(p,std::ios::binary);f.write(reinterpret_cast<const char*>(b.data()),b.size());Require(bool(f),"write failed");}
Bytes Signed(Bytes b,const uint8_t* key){Require(b.size()>20,"short test payload");crypto::Hmac(key,16,b.data()+20,b.size()-20,nullptr,0,b.data());return b;}
int main(int argc,char** argv){try{
    Require(argc==2||argc==4,"expected temporary root and optional real XBE/save pair");const fs::path root=argv[1],hdd=root/"hdd",backups=root/"save-backups";
    uint8_t cert[16]{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16},key[16],legacy[16]{};
    Bytes payload(147668,0x42);
    if(argc==4){auto xbe=Read(argv[2]);payload=Read(argv[3]);Require(xbe.size()>0x11c&&payload.size()>20,"invalid real files");uint32_t b,c;std::memcpy(&b,xbe.data()+0x104,4);std::memcpy(&c,xbe.data()+0x118,4);Require(c>=b&&uint64_t(c-b)+0xd0<=xbe.size(),"invalid certificate");std::memcpy(cert,xbe.data()+c-b+0xc0,16);}
    crypto::DeriveTitleSignatureKey(cert,key);const auto old=Signed(payload,legacy),valid=Signed(payload,key);if(argc==4)Require(valid==payload,"original real save signature mismatch");
    auto res=heroes::MigrateLegacySaves(hdd,backups,key);Require(res.migrated==0&&res.errors==0&&!fs::exists(backups),"empty HDD modified");
    auto slot=hdd/"E/UDATA/49470013/TESTSLOT",other=hdd/"E/UDATA/99999999/OTHER",title=hdd/"E/TDATA/49470013";fs::create_directories(slot);fs::create_directories(other);fs::create_directories(title);
    Bytes corrupt=old;corrupt.back()^=1;Write(slot/"legacy",old);Write(slot/"retail",valid);Write(slot/"corrupt",corrupt);Write(slot/"SaveMeta.xbx",Bytes{1,2,3});Write(other/"legacy",old);Write(title/"settings",old);
    res=heroes::MigrateLegacySaves(hdd,backups,key);Require(res.migrated==2&&res.errors==0,"migration failed");Require(Read(slot/"legacy")==valid&&Read(title/"settings")==valid,"legacy signature mismatch");Require(Read(slot/"retail")==valid&&Read(slot/"corrupt")==corrupt&&Read(other/"legacy")==old&&Read(slot/"SaveMeta.xbx")==Bytes{1,2,3},"unrelated or invalid file changed");
    unsigned count=0;for(auto& e:fs::recursive_directory_iterator(backups))if(e.is_regular_file()){Require(Read(e.path())==old,"backup differs from original");++count;}Require(count==2,"backup count mismatch");
    res=heroes::MigrateLegacySaves(hdd,backups,key);Require(res.migrated==0&&res.errors==0,"migration repeated");std::puts("Legacy save upgrade, retail save preservation, backup, corruption rejection, title filtering, and idempotence passed.");return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
