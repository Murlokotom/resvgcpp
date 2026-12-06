// Port of filtra/src/cpu/mod.rs (declarations in mod.hpp).

#include "mod.hpp"

#include <algorithm>
#include <utility>
namespace filtra::cpu {

size_t BufferPool::memory() const {
    size_t total = 0;

    for (const std::vector<uint8_t>& buffer : buffers) {
        total += buffer.capacity();
    }

    return total;
}

void BufferPool::shrink_to(size_t bytes) {
    while (memory() > bytes && !buffers.empty()) {
        buffers.erase(buffers.begin());
    }
}

std::vector<std::vector<uint8_t>> BufferPool::take(size_t count) {
    const size_t split = std::min(count, buffers.size());

    std::vector<std::vector<uint8_t>> rest(buffers.begin() + static_cast<std::ptrdiff_t>(split),
                                           buffers.end());
    std::vector<std::vector<uint8_t>> taken(buffers.begin(),
                                            buffers.begin() + static_cast<std::ptrdiff_t>(split));
    buffers = std::move(rest);

    taken.resize(count);

    return taken;
}

void BufferPool::keep(std::vector<std::vector<uint8_t>> taken) {
    for (std::vector<uint8_t>& buffer : taken) {
        buffers.push_back(std::move(buffer));
    }

    buffers.erase(std::remove_if(buffers.begin(), buffers.end(),
                                 [](const std::vector<uint8_t>& buffer) {
                                     return buffer.capacity() == 0;
                                 }),
                  buffers.end());

    std::sort(buffers.begin(), buffers.end(),
              [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b) {
                  return a.capacity() > b.capacity();
              });

    if (buffers.size() > max_buffers) {
        buffers.resize(max_buffers);
    }
}

} // namespace filtra::cpu
