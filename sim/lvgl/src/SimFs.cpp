// LittleFS on the PC (shim/LittleFS.h): paths map into the data folder (--data, default sim-data/).
#include <LittleFS.h>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

namespace simfs {

struct Handle {
    fs::path path;
    std::string name;
    FILE* f = nullptr;
    bool dir = false;
    std::vector<fs::path> entries;  // directory: its entries, in order
    size_t next = 0;
    ~Handle() {
        if (f) fclose(f);
    }
};

namespace {
std::string gRoot = "sim-data";
constexpr size_t kTotalBytes = 8 * 1024 * 1024;  // the LITE board's file system partition

fs::path hostPath(const char* p) {
    std::string rel = p ? p : "";
    while (!rel.empty() && rel.front() == '/') rel.erase(rel.begin());
    return fs::path(gRoot) / rel;
}
}  // namespace

void setRoot(const std::string& dir) { gRoot = dir; }
const std::string& root() { return gRoot; }

}  // namespace simfs

using simfs::Handle;

File::operator bool() const { return h_ && (h_->dir || h_->f); }
void File::close() { h_.reset(); }

size_t File::read(uint8_t* buf, size_t n) { return h_ && h_->f ? fread(buf, 1, n, h_->f) : 0; }
int File::read() {
    uint8_t c;
    return read(&c, 1) == 1 ? c : -1;
}
size_t File::write(const uint8_t* buf, size_t n) { return h_ && h_->f ? fwrite(buf, 1, n, h_->f) : 0; }

size_t File::size() const {
    if (!h_ || !h_->f) return 0;
    fflush(h_->f);
    std::error_code ec;
    const auto n = fs::file_size(h_->path, ec);
    return ec ? 0 : size_t(n);
}
size_t File::position() const { return h_ && h_->f ? size_t(ftell(h_->f)) : 0; }
bool File::seek(uint32_t pos) { return h_ && h_->f && fseek(h_->f, long(pos), SEEK_SET) == 0; }
bool File::isDirectory() const { return h_ && h_->dir; }
const char* File::name() const { return h_ ? h_->name.c_str() : ""; }

File File::openNextFile() {
    if (!h_ || !h_->dir) return File();
    while (h_->next < h_->entries.size()) {
        const fs::path p = h_->entries[h_->next++];
        auto h = std::make_shared<Handle>();
        h->path = p;
        h->name = p.filename().string();
        std::error_code ec;
        if (fs::is_directory(p, ec)) {
            h->dir = true;
        } else if (!(h->f = fopen(p.string().c_str(), "rb"))) {
            continue;
        }
        return File(h);
    }
    return File();
}

LittleFSFS LittleFS;

bool LittleFSFS::begin(bool, const char*, uint8_t, const char*) {
    std::error_code ec;
    fs::create_directories(simfs::root(), ec);
    return fs::is_directory(simfs::root(), ec);
}

File LittleFSFS::open(const char* path, const char* mode, bool create) {
    const fs::path p = simfs::hostPath(path);
    std::error_code ec;
    auto h = std::make_shared<Handle>();
    h->path = p;
    h->name = p.filename().string();
    if (fs::is_directory(p, ec)) {
        h->dir = true;
        for (const auto& e : fs::directory_iterator(p, ec)) h->entries.push_back(e.path());
        return File(h);
    }
    const bool writing = mode[0] == 'w' || mode[0] == 'a';
    if (writing && create) fs::create_directories(p.parent_path(), ec);
    h->f = fopen(p.string().c_str(), mode[0] == 'w' ? "wb" : mode[0] == 'a' ? "ab" : "rb");
    return h->f ? File(h) : File();
}

bool LittleFSFS::exists(const char* path) {
    std::error_code ec;
    return fs::exists(simfs::hostPath(path), ec);
}
bool LittleFSFS::mkdir(const char* path) {
    std::error_code ec;
    fs::create_directories(simfs::hostPath(path), ec);
    return !ec;
}
bool LittleFSFS::remove(const char* path) {
    std::error_code ec;
    return fs::remove(simfs::hostPath(path), ec);
}
bool LittleFSFS::rename(const char* from, const char* to) {
    std::error_code ec;
    fs::rename(simfs::hostPath(from), simfs::hostPath(to), ec);
    return !ec;
}
size_t LittleFSFS::usedBytes() {
    size_t n = 0;
    std::error_code ec;
    for (const auto& e : fs::recursive_directory_iterator(simfs::root(), ec))
        if (e.is_regular_file(ec)) n += (size_t(e.file_size(ec)) + 4095) / 4096 * 4096;  // whole 4 KB blocks
    return n;
}
size_t LittleFSFS::totalBytes() { return simfs::kTotalBytes; }
