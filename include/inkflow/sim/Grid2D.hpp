#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace inkflow::sim {

/**
 * Row-major 2D grid storing values in contiguous memory.
 * Cell (x, y) lives at index y * width + x.
 */
template <typename T>
class Grid2D {
public:
    Grid2D() = default;

    Grid2D(std::size_t width, std::size_t height, const T& value = T{})
        : width_(width), height_(height), data_(width * height, value) {}

    [[nodiscard]] std::size_t width() const noexcept { return width_; }
    [[nodiscard]] std::size_t height() const noexcept { return height_; }
    [[nodiscard]] std::size_t size() const noexcept { return data_.size(); }
    [[nodiscard]] bool empty() const noexcept { return data_.empty(); }

    void resize(std::size_t width, std::size_t height, const T& value = T{}) {
        width_ = width;
        height_ = height;
        data_.assign(width * height, value);
    }

    void fill(const T& value) {
        std::fill(data_.begin(), data_.end(), value);
    }

    void swap(Grid2D& other) noexcept {
        std::swap(width_, other.width_);
        std::swap(height_, other.height_);
        data_.swap(other.data_);
    }

    [[nodiscard]] T& at(std::size_t x, std::size_t y) noexcept {
        assert(x < width_ && y < height_);
        return data_[y * width_ + x];
    }

    [[nodiscard]] const T& at(std::size_t x, std::size_t y) const noexcept {
        assert(x < width_ && y < height_);
        return data_[y * width_ + x];
    }

    [[nodiscard]] T* data() noexcept { return data_.data(); }
    [[nodiscard]] const T* data() const noexcept { return data_.data(); }

    [[nodiscard]] std::vector<T>& buffer() noexcept { return data_; }
    [[nodiscard]] const std::vector<T>& buffer() const noexcept { return data_; }

    /**
     * Clamped bilinear sample in grid-index space:
     * u in [0, width - 1], v in [0, height - 1].
     */
    [[nodiscard]] T sampleBilinear(float u, float v) const noexcept {
        if (width_ == 0 || height_ == 0) {
            return T{};
        }
        const float maxX = static_cast<float>(width_ - 1);
        const float maxY = static_cast<float>(height_ - 1);

        const float cx = std::clamp(u, 0.0f, maxX);
        const float cy = std::clamp(v, 0.0f, maxY);

        const auto x0 = static_cast<std::size_t>(std::floor(cx));
        const auto y0 = static_cast<std::size_t>(std::floor(cy));
        const std::size_t x1 = std::min(x0 + 1, width_ - 1);
        const std::size_t y1 = std::min(y0 + 1, height_ - 1);

        const float sx = cx - static_cast<float>(x0);
        const float sy = cy - static_cast<float>(y0);

        const float v00 = static_cast<float>(at(x0, y0));
        const float v10 = static_cast<float>(at(x1, y0));
        const float v01 = static_cast<float>(at(x0, y1));
        const float v11 = static_cast<float>(at(x1, y1));

        const float top = v00 + sx * (v10 - v00);
        const float bottom = v01 + sx * (v11 - v01);
        return static_cast<T>(top + sy * (bottom - top));
    }

private:
    std::size_t width_ = 0;
    std::size_t height_ = 0;
    std::vector<T> data_;
};

} // namespace inkflow::sim
