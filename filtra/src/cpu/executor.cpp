// Port of filtra/src/cpu/executor.rs
// C++ deviation: `Store`/`Inputs`/`execute_step` are file-local (they are module-private in
// Rust), and Rust's temporary `mem::take` of a buffer becomes a `std::move` plus a restore.

#include "mod.hpp"

#include "../plan/buffers.hpp"
#include "pixmap.hpp"
#include "../../../filtra_kernels/src/lib.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace filtra::cpu {

namespace {

using filtra_kernels::Source;
using filtra_kernels::Target;
using plan::ImageId;
using plan::IntRect;
using plan::Plan;
using plan::Step;

enum class Location {
    Source,
    Buffer,
    Output,
};

struct Image {
    Location location = Location::Source;
    size_t buffer = 0;
    IntRect rect{};
};

size_t len(const IntRect& rect) {
    return static_cast<size_t>(rect.width()) * static_cast<size_t>(rect.height()) * 4;
}

std::span<uint8_t> sized(std::vector<uint8_t>& data, const IntRect& rect) {
    const size_t size = len(rect);

    if (data.size() < size) {
        data.assign(size, 0);
    }

    return std::span<uint8_t>(data.data(), size);
}

/// A view of the images that a step reads.
struct Inputs {
    const std::vector<Image>* images = nullptr;
    const std::vector<std::vector<uint8_t>>* buffers = nullptr;
    std::optional<Source> source;

    Source read(ImageId id) const {
        const Image image = (*images)[id.value];

        switch (image.location) {
            case Location::Source:
                assert(source.has_value() && "the pixmap holds the source");
                return source->clip(image.rect);
            case Location::Buffer: {
                const std::vector<uint8_t>& data = (*buffers)[image.buffer];

                return Source::new_(std::span<const uint8_t>(data.data(), len(image.rect)),
                                    image.rect.width(), image.rect.height(), image.rect.x0,
                                    image.rect.y0);
            }
            case Location::Output:
                break;
        }

        assert(false && "no step reads the output");
        return Source{};
    }
};

struct Store {
    PixmapMut pixmap;
    std::vector<Image> images;
    std::vector<std::vector<uint8_t>> buffers;

    template<typename F>
    void write(ImageId id, F&& f) {
        const Image image = images[id.value];

        switch (image.location) {
            case Location::Buffer: {
                std::vector<uint8_t> data = std::move(buffers[image.buffer]);
                const Inputs inputs{&images, &buffers, pixmap.source()};

                f(inputs, Target::new_(sized(data, image.rect), image.rect.width(),
                                       image.rect.height(), image.rect.x0, image.rect.y0));
                buffers[image.buffer] = std::move(data);
                break;
            }
            case Location::Output:
                write_pixmap(image.rect, f);
                break;
            case Location::Source:
                assert(false && "no step writes the source");
                break;
        }
    }

    std::pair<IntRect, std::span<uint8_t>> buffer(ImageId id) {
        const Image image = images[id.value];
        assert(image.location == Location::Buffer && "the image isn't held by a buffer");

        return {image.rect, sized(buffers[image.buffer], image.rect)};
    }

    template<typename F>
    void write_pixmap(const IntRect& rect, F&& f) {
        const IntRect bounds = pixmap.target().rect();

        const std::array<IntRect, 4> outside = {
            IntRect::new_(bounds.x0, bounds.y0, bounds.x1, rect.y0),
            IntRect::new_(bounds.x0, rect.y1, bounds.x1, bounds.y1),
            IntRect::new_(bounds.x0, rect.y0, rect.x0, rect.y1),
            IntRect::new_(rect.x1, rect.y0, bounds.x1, rect.y1),
        };

        for (const IntRect& region : outside) {
            filtra_kernels::flood(pixmap.target().clip(region), std::array<uint8_t, 4>{0, 0, 0, 0});
        }

        const Inputs inputs{&images, &buffers, std::nullopt};
        f(inputs, pixmap.target().clip(rect));
    }
};

void execute_step(const Step& step, Store& store,
                  const std::function<void(size_t, const IntRect&, std::span<uint8_t>)>& render_image) {
    std::visit(
        [&](const auto& payload) {
            using T = std::decay_t<decltype(payload)>;

            if constexpr (std::is_same_v<T, plan::Alpha>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::alpha(inputs.read(payload.src), target);
                });
            } else if constexpr (std::is_same_v<T, plan::Convert>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::convert(inputs.read(payload.src), target, payload.from,
                                            payload.to);
                });
            } else if constexpr (std::is_same_v<T, plan::Flood>) {
                store.write(payload.dst, [&](const Inputs&, const Target& target) {
                    filtra_kernels::flood(target, payload.color);
                });
            } else if constexpr (std::is_same_v<T, plan::Image>) {
                const auto [rect, data] = store.buffer(payload.dst);
                std::fill(data.begin(), data.end(), uint8_t{0});

                if (!rect.is_empty()) {
                    render_image(payload.node, rect, data);
                }
            } else if constexpr (std::is_same_v<T, plan::Offset>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::offset(inputs.read(payload.src), target,
                                           std::array<int64_t, 2>{payload.dx, payload.dy});
                });
            } else if constexpr (std::is_same_v<T, plan::Tile>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::tile(inputs.read(payload.src), target, payload.cell);
                });
            } else if constexpr (std::is_same_v<T, plan::Composite>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    const Source src = inputs.read(payload.src);
                    const Source backdrop = inputs.read(payload.backdrop);

                    filtra_kernels::composite(src, backdrop, target, payload.operator_);
                });
            } else if constexpr (std::is_same_v<T, plan::Blend>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    const Source src = inputs.read(payload.src);
                    const Source backdrop = inputs.read(payload.backdrop);

                    filtra_kernels::blend(src, backdrop, target, payload.mode, payload.composite);
                });
            } else if constexpr (std::is_same_v<T, plan::Merge>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    std::vector<Source> srcs;
                    srcs.reserve(payload.srcs.size());

                    for (const ImageId src : payload.srcs) srcs.push_back(inputs.read(src));

                    filtra_kernels::merge(srcs, target);
                });
            } else if constexpr (std::is_same_v<T, plan::Morphology>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::morphology(inputs.read(payload.src), target, payload.operator_,
                                               std::array<uint32_t, 2>{payload.rx, payload.ry});
                });
            } else if constexpr (std::is_same_v<T, plan::DisplacementMap>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    const Source src = inputs.read(payload.src);
                    const Source map = inputs.read(payload.map);

                    filtra_kernels::displacement_map(src, map, target, payload.scale,
                                                     payload.channels);
                });
            } else if constexpr (std::is_same_v<T, plan::Turbulence>) {
                store.write(payload.dst, [&](const Inputs&, const Target& target) {
                    filtra_kernels::turbulence(target, payload.turbulence);
                });
            } else if constexpr (std::is_same_v<T, plan::ColorMatrix>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::color_matrix(inputs.read(payload.src), target, payload.matrix);
                });
            } else if constexpr (std::is_same_v<T, plan::ComponentTransfer>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    const std::array<std::span<const std::array<float, 2>>, 4> functions = {
                        std::span<const std::array<float, 2>>(payload.functions[0]),
                        std::span<const std::array<float, 2>>(payload.functions[1]),
                        std::span<const std::array<float, 2>>(payload.functions[2]),
                        std::span<const std::array<float, 2>>(payload.functions[3]),
                    };

                    filtra_kernels::component_transfer(inputs.read(payload.src), target, functions);
                });
            } else if constexpr (std::is_same_v<T, plan::ConvolveMatrix>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::convolve_matrix(inputs.read(payload.src), target,
                                                    payload.convolution);
                });
            } else if constexpr (std::is_same_v<T, plan::Lighting>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::lighting(inputs.read(payload.src), target, payload.lighting);
                });
            } else if constexpr (std::is_same_v<T, plan::GaussianBlur>) {
                store.write(payload.dst, [&](const Inputs& inputs, const Target& target) {
                    filtra_kernels::gaussian_blur(inputs.read(payload.src), target, payload.std_dev);
                });
            }
        },
        step.v);
}

} // namespace

void BufferPool::execute(
    const Plan& planned, PixmapMut pixmap,
    std::function<void(size_t, const IntRect&, std::span<uint8_t>)> render_image) {
    const plan::Buffers assignment =
        plan::assign_buffers(planned.steps, planned.rects, planned.output);

    std::vector<Image> images;
    images.reserve(planned.rects.size());

    for (size_t index = 0; index < planned.rects.size(); index += 1) {
        const std::optional<size_t> buffer = assignment.images[index];

        images.push_back(Image{buffer.has_value() ? Location::Buffer : Location::Source,
                               buffer.value_or(0), planned.rects[index]});
    }

    const Step& last = planned.steps.back();
    bool in_place = last.writes() == planned.output &&
                    !std::holds_alternative<plan::Image>(last.v);

    if (in_place) {
        for (const ImageId read : last.reads()) {
            if (!assignment.images[read.value].has_value()) {
                in_place = false;
                break;
            }
        }
    }

    if (in_place) {
        images[planned.output.value].location = Location::Output;
    }

    Store store{pixmap, std::move(images), take(assignment.count)};

    for (const Step& step : planned.steps) {
        execute_step(step, store, render_image);
    }

    if (!in_place) {
        const IntRect rect = store.images[planned.output.value].rect;
        store.write_pixmap(rect, [&](const Inputs& inputs, const Target& target) {
            filtra_kernels::offset(inputs.read(planned.output), target,
                                   std::array<int64_t, 2>{0, 0});
        });
    }

    keep(std::move(store.buffers));
}

} // namespace filtra::cpu
