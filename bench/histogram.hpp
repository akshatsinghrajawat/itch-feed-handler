#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace bench {

// Fixed size, so recording never allocates. Exact below 64, then 32 buckets per power of two,
// which puts a reported value within 1/32 of the real one.
class Histogram {
public:
    void record(std::uint64_t value) noexcept {
        ++counts_[bucket(value)];
        ++total_;
        sum_ += value;
        max_ = std::max(max_, value);
    }

    void add(const Histogram& other) noexcept {
        for (std::size_t i = 0; i < counts_.size(); ++i) counts_[i] += other.counts_[i];
        total_ += other.total_;
        sum_ += other.sum_;
        max_ = std::max(max_, other.max_);
    }

    // the top of the bucket holding the sample of that rank, never above the largest seen
    std::uint64_t percentile(double p) const noexcept {
        if (total_ == 0) return 0;
        const double exact = p / 100.0 * static_cast<double>(total_);
        std::uint64_t rank = static_cast<std::uint64_t>(exact);
        if (static_cast<double>(rank) < exact) ++rank;
        rank = std::clamp<std::uint64_t>(rank, 1, total_);
        std::uint64_t seen = 0;
        for (std::size_t i = 0; i < counts_.size(); ++i) {
            seen += counts_[i];
            if (seen >= rank) return std::min(top(i), max_);
        }
        return max_;
    }

    std::uint64_t count() const noexcept { return total_; }
    std::uint64_t max() const noexcept { return max_; }
    double mean() const noexcept {
        return total_ == 0 ? 0.0 : static_cast<double>(sum_) / static_cast<double>(total_);
    }

private:
    static constexpr unsigned sub_bits = 5;
    static constexpr std::size_t sub = std::size_t{1} << sub_bits;

    static std::size_t bucket(std::uint64_t v) noexcept {
        if (v < 2 * sub) return static_cast<std::size_t>(v);
        const unsigned shift = static_cast<unsigned>(std::bit_width(v)) - 1 - sub_bits;
        return shift * sub + static_cast<std::size_t>(v >> shift);
    }

    static std::uint64_t top(std::size_t i) noexcept {
        if (i < 2 * sub) return i;
        const std::size_t shift = i / sub - 1;
        const std::uint64_t lead = i - shift * sub;
        return ((lead + 1) << shift) - 1;
    }

    std::array<std::uint64_t, (64 - sub_bits + 1) * sub> counts_{};
    std::uint64_t total_ = 0;
    std::uint64_t sum_ = 0;
    std::uint64_t max_ = 0;
};

}  // namespace bench
