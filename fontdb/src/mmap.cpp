#include "mmap.hpp"

#include <cstdio>
#include <system_error>

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fontdb {

namespace {

/// Read the whole file, sizing the buffer up front. The fallback when mapping is
/// unavailable.
std::shared_ptr<const std::vector<uint8_t>> read_whole_file(const std::filesystem::path& path) {
    std::FILE* f = std::fopen(path.string().c_str(), "rb");
    if (!f) return nullptr;

    auto data = std::make_shared<std::vector<uint8_t>>();
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (!ec) data->reserve(static_cast<size_t>(size));

    uint8_t buf[65536];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) {
        data->insert(data->end(), buf, buf + n);
    }
    const bool ok = std::ferror(f) == 0;
    std::fclose(f);
    if (!ok) return nullptr;

    return data;
}

} // namespace

// ---------------------------------------------------------------- MappedFile

MappedFile::~MappedFile() { unmap(); }

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(other.data_), size_(other.size_)
#if defined(_WIN32)
      , file_handle_(other.file_handle_), mapping_handle_(other.mapping_handle_)
#endif
{
    other.data_ = nullptr;
    other.size_ = 0;
#if defined(_WIN32)
    other.file_handle_ = nullptr;
    other.mapping_handle_ = nullptr;
#endif
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        unmap();
        data_ = other.data_;
        size_ = other.size_;
#if defined(_WIN32)
        file_handle_ = other.file_handle_;
        mapping_handle_ = other.mapping_handle_;
        other.file_handle_ = nullptr;
        other.mapping_handle_ = nullptr;
#endif
        other.data_ = nullptr;
        other.size_ = 0;
    }
    return *this;
}

#if defined(_WIN32)

std::optional<MappedFile> MappedFile::open(const std::filesystem::path& path) {
    const HANDLE file = CreateFileW(path.wstring().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return std::nullopt;

    LARGE_INTEGER file_size{};
    if (!GetFileSizeEx(file, &file_size) || file_size.QuadPart <= 0) {
        CloseHandle(file);
        return std::nullopt;
    }

    const HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (mapping == nullptr) {
        CloseHandle(file);
        return std::nullopt;
    }

    void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (view == nullptr) {
        CloseHandle(mapping);
        CloseHandle(file);
        return std::nullopt;
    }

    MappedFile out;
    out.data_ = static_cast<const uint8_t*>(view);
    out.size_ = static_cast<size_t>(file_size.QuadPart);
    out.file_handle_ = file;
    out.mapping_handle_ = mapping;
    return out;
}

void MappedFile::unmap() {
    if (data_) {
        UnmapViewOfFile(data_);
        data_ = nullptr;
    }
    if (mapping_handle_) {
        CloseHandle(static_cast<HANDLE>(mapping_handle_));
        mapping_handle_ = nullptr;
    }
    if (file_handle_) {
        CloseHandle(static_cast<HANDLE>(file_handle_));
        file_handle_ = nullptr;
    }
    size_ = 0;
}

#else

std::optional<MappedFile> MappedFile::open(const std::filesystem::path& path) {
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return std::nullopt;

    struct stat st {};
    if (::fstat(fd, &st) != 0 || st.st_size <= 0) {
        ::close(fd);
        return std::nullopt;
    }

    void* view = ::mmap(nullptr, static_cast<size_t>(st.st_size), PROT_READ, MAP_PRIVATE, fd, 0);
    // The mapping keeps the file alive, so the descriptor can be closed.
    ::close(fd);
    if (view == MAP_FAILED) return std::nullopt;

    MappedFile out;
    out.data_ = static_cast<const uint8_t*>(view);
    out.size_ = static_cast<size_t>(st.st_size);
    return out;
}

void MappedFile::unmap() {
    if (data_) {
        ::munmap(const_cast<uint8_t*>(data_), size_);
        data_ = nullptr;
    }
    size_ = 0;
}

#endif

// ------------------------------------------------------------------ FaceData

FaceData FaceData::from_file(const std::filesystem::path& path) {
    FaceData out;
    // Port of `load_font_file_impl` under `memmap-fonts`: map, do not read.
    if (auto mapped = MappedFile::open(path)) {
        out.mapped_ = std::move(*mapped);
        return out;
    }
    // Mapping can fail (network share, permissions); Rust's memmap path returns
    // an error there, the port falls back to reading so behaviour stays useful.
    out.bytes_ = read_whole_file(path);
    return out;
}

FaceData FaceData::from_bytes(std::shared_ptr<const std::vector<uint8_t>> data) {
    FaceData out;
    out.bytes_ = std::move(data);
    return out;
}

} // namespace fontdb
