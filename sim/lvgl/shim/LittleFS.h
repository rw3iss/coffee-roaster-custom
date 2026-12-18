// LittleFS on the PC: the board's flash file system is a folder (sim/lvgl/src/SimFs.cpp; --data DIR).
// Same calls as the ESP32 Arduino core: File::name() is the base name, open(path, "w", true) makes parent folders.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace simfs {
struct Handle;
void setRoot(const std::string& dir);
const std::string& root();
}  // namespace simfs

class File {
public:
    File() = default;
    explicit File(std::shared_ptr<simfs::Handle> h) : h_(std::move(h)) {}
    explicit operator bool() const;
    void close();
    size_t read(uint8_t* buf, size_t n);
    int read();                                // ArduinoJson reader
    size_t readBytes(char* buf, size_t n) { return read(reinterpret_cast<uint8_t*>(buf), n); }
    size_t write(const uint8_t* buf, size_t n);  // ArduinoJson writer
    size_t write(uint8_t c) { return write(&c, 1); }
    size_t size() const;
    size_t position() const;
    bool seek(uint32_t pos);
    bool isDirectory() const;
    File openNextFile();
    const char* name() const;

private:
    std::shared_ptr<simfs::Handle> h_;
};

class LittleFSFS {
public:
    bool begin(bool formatOnFail = false, const char* basePath = "/littlefs", uint8_t maxOpenFiles = 10,
               const char* partitionLabel = "spiffs");
    File open(const char* path, const char* mode = "r", bool create = false);
    bool exists(const char* path);
    bool mkdir(const char* path);
    bool remove(const char* path);
    bool rename(const char* from, const char* to);
    size_t usedBytes();
    size_t totalBytes();
};
extern LittleFSFS LittleFS;
