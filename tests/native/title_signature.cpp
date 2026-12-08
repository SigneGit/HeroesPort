#include "kernel/crypto.h"
#include <array>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>
#include <cstdio>
#include <cstdint>
int main(int argc,char** argv){
    const uint8_t cert[16]={0xe3,0x4b,0x1a,0xe8,0x7c,0xde,0x55,0x5d,0xc5,0xa5,0xcc,0x7e,0x30,0xdd,0xaa,0xce};
    const uint8_t expected[16]={0x73,0x7e,0x06,0x4c,0x02,0x36,0xba,0x3e,0x71,0x40,0xec,0x2b,0x91,0xd7,0x67,0x66};
    uint8_t key[16];crypto::DeriveTitleSignatureKey(cert,key);if(std::memcmp(key,expected,16))return 1;
    if(argc==3){
        auto load=[](const char* p){std::ifstream f(p,std::ios::binary);return std::vector<uint8_t>(std::istreambuf_iterator<char>(f),{});};
        const auto xbe=load(argv[1]),save=load(argv[2]);if(xbe.size()<0x11c||save.size()<20)return 2;
        auto u32=[&](size_t at){uint32_t n;std::memcpy(&n,xbe.data()+at,4);return n;};
        const uint32_t offset=u32(0x118)-u32(0x104);if(uint64_t(offset)+0xd0>xbe.size())return 3;
        crypto::DeriveTitleSignatureKey(xbe.data()+offset+0xc0,key);uint8_t digest[20];crypto::Hmac(key,16,save.data()+20,save.size()-20,nullptr,0,digest);
        if(std::memcmp(digest,save.data(),20))return 4;
        std::puts("Original save signature verified by native runtime crypto.");
    }
    return 0;
}
