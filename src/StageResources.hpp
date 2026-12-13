#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>
#include <mutex>
#include <vector>
#include "../include/GkJsonLite.hpp"

namespace GakuStage {
// Only the installed Stage folder can supply a library and its decoder.
// Retain the directory of offsets, never decoded profiles or file handles.
class StageResources {
    using Path = std::filesystem::path;
    struct Row { uint64_t offset; size_t raw, packed; std::string sha; };
    std::mutex mutex;
    Path root;
    std::map<std::string,Row> rows;
    std::filesystem::file_time_type modified{};
    uintmax_t bytes{};
    uint64_t start{};
    bool valid{};
    static constexpr size_t limit = 64u << 20;
    static std::string Key(const Path& path) {
        auto s = path.filename().u8string();
        return {s.begin(),s.end()};
    }
    static bool Match(const std::string& k) {
        return k.ends_with(".performance.json") || k.ends_with(".vocal.json") ||
               k.ends_with(".venue.json") || k.ends_with(".bundle.deps") || k.ends_with(".bundle.octo.tsv");
    }
    bool Refresh() {
        const auto db = root / L"StageResources.gsr";
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(db,ec);
        if (ec) { rows.clear(); bytes=0; valid=true; return ec==std::errc::no_such_file_or_directory; }
        auto size = std::filesystem::file_size(db,ec);
        if (ec) return false;
        if (size && size==bytes && time==modified) return valid;
        valid=false; rows.clear(); bytes=size; modified=time;
        std::ifstream in(db,std::ios::binary);
        char line[401]{};
        if (!in.getline(line,sizeof line) || std::string_view(line)!="GSR1") return false;
        uint64_t offset=0;
        while (in.getline(line,sizeof line)) {
            if (!*line) {
                start=static_cast<uint64_t>(in.tellg());
                return valid=!rows.empty() && start+offset==size;
            }
            Row row{offset};
            std::string key, extra;
            std::istringstream fields(line);
            if (!(fields>>key>>row.raw>>row.packed>>row.sha) || fields>>extra ||
                !Match(key) || key.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-.")!=std::string::npos ||
                row.raw>limit || !row.packed || row.packed>limit || row.sha.size()!=64 ||
                rows.size()>=16384 || !rows.emplace(key,row).second) return false;
            offset+=row.packed;
        }
        return false;
    }
    static bool Checked(std::string& data,const std::string& sha) {
        BCRYPT_ALG_HANDLE alg{};
        if (BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
        unsigned char hash[32]{};
        auto status=BCryptHash(alg,nullptr,0,reinterpret_cast<PUCHAR>(data.data()),static_cast<ULONG>(data.size()),hash,32);
        BCryptCloseAlgorithmProvider(alg,0);
        if (status<0) return false;
        constexpr char hex[]="0123456789abcdef";
        for(size_t i=0;i<32;++i)
            if(sha[2*i]!=hex[hash[i]>>4] || sha[2*i+1]!=hex[hash[i]&15]) return false;
        return true;
    }
public:
    void Bind(const Path& assets) {
        std::lock_guard lock(mutex);
        root=assets; rows.clear(); bytes=0;
    }
    bool Has(const Path& path) {
        std::lock_guard lock(mutex);
        if(root.empty() || root!=path.parent_path()) return false;
        const auto key=Key(path);
        return Match(key) && Refresh() && rows.contains(key);
    }
    bool Names(const Path& folder,std::vector<Path>& out) {
        std::lock_guard lock(mutex);
        if(root.empty() || root!=folder) return true;
        if(!Refresh()) return false;
        for(const auto& [key,row]:rows) out.push_back(root/key);
        return true;
    }
    bool Read(const Path& path,std::string& data,bool packedOnly=false) {
        data.clear();
        std::error_code ec;
        if(!packedOnly && std::filesystem::is_regular_file(path,ec)) {
            std::ifstream in(path,std::ios::binary|std::ios::ate);
            if (in) {
                const auto length=in.tellg();
                if (length<0 || length>static_cast<std::streamoff>(limit)) return false;
                data.resize(static_cast<size_t>(length));
                return in.seekg(0) && in.read(data.data(),data.size());
            }
            // A duplicate can disappear between the directory check and open.
            if (std::filesystem::exists(path,ec) || ec) return false;
        }
        Row row{};
        Path dll;
        std::string packed;
        {
            std::lock_guard lock(mutex);
            if(root.empty() || path.parent_path()!=root || !Refresh()) return false;
            auto found=rows.find(Key(path));
            if(found==rows.end()) return false;
            row=found->second;
            std::ifstream in(root/L"StageResources.gsr",std::ios::binary);
            packed.resize(row.packed);
            if(!in.seekg(start+row.offset) || !in.read(packed.data(),packed.size())) return false;
            dll=root.parent_path()/L"Prepare/libzstd.dll";
        }
        data.resize(row.raw);
        auto module=LoadLibraryExW(dll.c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!module) {data.clear();return false;}
        auto unpack=reinterpret_cast<size_t(*)(void*,size_t,const void*,size_t)>(GetProcAddress(module,"ZSTD_decompress"));
        const bool ok=unpack && unpack(data.data(),data.size(),packed.data(),packed.size())==data.size();
        FreeLibrary(module);
        if(ok && Checked(data,row.sha)) return true;
        data.clear();
        return false;
    }
    static bool VerifyArchive(const Path& file,uint64_t length,const std::string& sha) {
        if (!length || length > (512ull<<20) || sha.size()!=64) return false;
        std::ifstream stream(file,std::ios::binary|std::ios::ate);
        if (!stream || stream.tellg()!=static_cast<std::streamoff>(length)) return false;
        std::string data(static_cast<size_t>(length),0);
        return stream.seekg(0) && stream.read(data.data(),data.size()) && Checked(data,sha);
    }
    bool Json(const std::string& path,GakuMotion::jsonlite::Value& value,std::string& error) {
        std::string text;
        if(!Read(Path(std::u8string(path.begin(),path.end())),text)) {
            error="Cannot read Stage resource: "+path; return false;
        }
        return GakuMotion::jsonlite::ParseText(text,value,error);
    }
};
inline StageResources stageResources;
}
