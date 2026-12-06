// Port of filtra/src/plan/mod.rs (implementations declared in mod.hpp).

#include "mod.hpp"

namespace filtra::plan {

std::vector<ImageId> Step::reads() const {
    return std::visit(
        [](const auto& payload) -> std::vector<ImageId> {
            using T = std::decay_t<decltype(payload)>;

            if constexpr (std::is_same_v<T, Flood> || std::is_same_v<T, Image> ||
                          std::is_same_v<T, Turbulence>) {
                return {};
            } else if constexpr (std::is_same_v<T, Merge>) {
                return payload.srcs;
            } else if constexpr (std::is_same_v<T, Composite>) {
                return {payload.src, payload.backdrop};
            } else if constexpr (std::is_same_v<T, Blend>) {
                return {payload.src, payload.backdrop};
            } else if constexpr (std::is_same_v<T, DisplacementMap>) {
                return {payload.src, payload.map};
            } else {
                return {payload.src};
            }
        },
        v);
}

ImageId Step::writes() const {
    return std::visit([](const auto& payload) { return payload.dst; }, v);
}

} // namespace filtra::plan
