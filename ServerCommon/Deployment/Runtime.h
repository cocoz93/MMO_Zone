#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
#else
#include <openssl/evp.h>
#endif

namespace Rollout::Runtime
{
namespace fs = std::filesystem;

// 파일을 전부 메모리에 올리지 않는다. 기동 시 한 번만 실제 실행 경로를 읽는다.
class Hash
{
#ifdef _WIN32
    BCRYPT_ALG_HANDLE _algorithm = nullptr;
    BCRYPT_HASH_HANDLE _hash = nullptr;
#else
    EVP_MD_CTX* _hash = nullptr;
#endif
public:
    Hash() = default;
    Hash(const Hash&) = delete;
    Hash& operator=(const Hash&) = delete;
    ~Hash()
    {
#ifdef _WIN32
        if (_hash) BCryptDestroyHash(_hash);
        if (_algorithm) BCryptCloseAlgorithmProvider(_algorithm,0);
#else
        EVP_MD_CTX_free(_hash);
#endif
    }
    void Begin()
    {
#ifdef _WIN32
        if (BCryptOpenAlgorithmProvider(&_algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0) < 0 ||
            BCryptCreateHash(_algorithm,&_hash,nullptr,0,nullptr,0,0) < 0)
#else
        _hash=EVP_MD_CTX_new();
        if (!_hash || EVP_DigestInit_ex(_hash,EVP_sha256(),nullptr)!=1)
#endif
            throw std::runtime_error("SHA-256 init failed");
    }
    void Add(const char* p,size_t len)
    {
#ifdef _WIN32
        if (BCryptHashData(_hash,reinterpret_cast<PUCHAR>(const_cast<char*>(p)),static_cast<ULONG>(len),0)<0)
#else
        if (EVP_DigestUpdate(_hash,p,len)!=1)
#endif
            throw std::runtime_error("SHA-256 update failed");
    }
    std::string End()
    {
        unsigned char bytes[32]{};
#ifdef _WIN32
        if (BCryptFinishHash(_hash,bytes,sizeof(bytes),0)<0)
#else
        if (EVP_DigestFinal_ex(_hash,bytes,nullptr)!=1)
#endif
            throw std::runtime_error("SHA-256 finish failed");
        const char* digits="0123456789abcdef";
        std::string out;
        for (auto v:bytes) { out+=digits[v>>4]; out+=digits[v&15]; }
        return out;
    }
};

inline std::string File(const fs::path& path)
{
    std::ifstream in(path,std::ios::binary);
    if (!in) throw std::runtime_error("cannot open package file");
    Hash h;
    h.Begin();
    std::array<char,16384> part;
    for (;;)
    {
        in.read(part.data(),part.size());
        if (in.gcount()) h.Add(part.data(),static_cast<size_t>(in.gcount()));
        if (in.bad() || (!in.eof() && in.fail())) throw std::runtime_error("cannot read package file");
        if (in.eof()) break;
    }
    return h.End();
}
inline std::string List(const fs::path& base,std::vector<std::string> files)
{
    std::sort(files.begin(),files.end());
    Hash h;
    h.Begin();
    for (const auto& f:files)
    {
        const auto line=f+"\n"+File(base/f)+"\n";
        h.Add(line.data(),line.size());
    }
    return h.End();
}
inline std::string settingsName="MMOServerConfig.ini";
struct Package { std::string executable,tables,settings; };
inline Package Measure()
{
#ifdef _WIN32
    wchar_t buffer[32768];
    const DWORD length=GetModuleFileNameW(nullptr,buffer,32768);
    if (length==0 || length>=32768) throw std::runtime_error("executable path unavailable");
    const fs::path exe(buffer);
#else
    const auto exe=fs::read_symlink("/proc/self/exe");
#endif
    const auto dir=exe.parent_path();
    std::vector<std::string> names;
    for (const auto& f:fs::directory_iterator(dir))
        if (f.path().extension()==".csv") names.push_back(f.path().filename().string());
    if (names.empty()) throw std::runtime_error("empty data directory");
    if (fs::path(settingsName).has_parent_path()) throw std::runtime_error("settings outside package");
    return { File(exe),List(dir,names),List(dir,{settingsName,"ServerLink.ini"}) };
}
}
