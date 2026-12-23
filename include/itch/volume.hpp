#pragma once

#include <cstddef>
#include <cstdint>
#include <memory_resource>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Executed shares per symbol, with broken trades taken back out. One pass (ADR-016).

namespace itch {

enum class Execution : char {
    order = 'E',
    printable_with_price = 'C',
    non_printable_with_price = 'N',  // left out of volume, the later bulk print counts it
    trade = 'P',
    cross = 'Q',
};

struct Break {
    std::uint64_t match_number;
    Execution kind;
};

struct SymbolStats {
    std::uint64_t shares = 0;
    std::uint64_t trades = 0;
    std::uint32_t last_price = 0;  // not wound back when a trade is broken
    std::uint64_t head_of_queue_hits = 0;
    std::pmr::vector<Break> breaks;
};

struct VolumeAnomalies {
    std::uint64_t duplicate_match = 0;
    std::uint64_t break_unknown_match = 0;
    std::uint64_t break_matched_q = 0;
    std::uint64_t break_matched_nonprintable_c = 0;
    std::uint64_t break_repeat = 0;

    bool operator==(const VolumeAnomalies&) const = default;

    template <class Visitor>
    void visit(Visitor&& f) const {
        f("duplicate_match", duplicate_match);
        f("break_unknown_match", break_unknown_match);
        f("break_matched_q", break_matched_q);
        f("break_matched_nonprintable_c", break_matched_nonprintable_c);
        f("break_repeat", break_repeat);
    }
};

class Volume {
public:
    // Everything that grows during a day comes from `memory`. With expected_matches the hash
    // tables are sized now and don't rehash later.
    explicit Volume(std::pmr::memory_resource* memory = std::pmr::get_default_resource(),
                    std::size_t expected_matches = 0)
        : matches_(memory), broken_(memory) {
        symbols_.reserve(65536);
        for (int i = 0; i < 65536; ++i) {
            symbols_.push_back(SymbolStats{.breaks = std::pmr::vector<Break>(memory)});
        }
        if (expected_matches != 0) {
            matches_.reserve(expected_matches);
            broken_.reserve(1024);
        }
    }

    // price 0 means there is none to show: an E for an unknown order, or an empty cross
    void executed(std::uint16_t locate, std::uint64_t match_number, std::uint64_t shares,
                  std::uint32_t price, Execution kind) {
        const Record record{shares, locate, kind};
        const auto [it, fresh] = matches_.try_emplace(match_number, record);
        if (!fresh) {
            ++anomalies_.duplicate_match;
            // a later break has to find the execution that was counted
            if (!counted(it->second.kind) && counted(kind)) it->second = record;
        }
        if (!counted(kind)) return;
        SymbolStats& s = symbols_[locate];
        s.shares += shares;
        ++s.trades;
        if (price != 0) s.last_price = price;
    }

    void head_of_queue(std::uint16_t locate) { ++symbols_[locate].head_of_queue_hits; }

    void broken(std::uint64_t match_number) {
        if (!broken_.insert(match_number).second) {
            ++anomalies_.break_repeat;
            return;
        }
        const auto it = matches_.find(match_number);
        if (it == matches_.end()) {
            ++anomalies_.break_unknown_match;
            return;
        }
        const Record& r = it->second;
        SymbolStats& s = symbols_[r.locate];
        s.breaks.push_back({match_number, r.kind});
        if (r.kind == Execution::cross) ++anomalies_.break_matched_q;
        if (!counted(r.kind)) {
            ++anomalies_.break_matched_nonprintable_c;
            return;
        }
        s.shares -= r.shares;
        --s.trades;
    }

    const SymbolStats& stats(std::uint16_t locate) const noexcept { return symbols_[locate]; }
    const VolumeAnomalies& anomalies() const noexcept { return anomalies_; }

private:
    struct Record {
        std::uint64_t shares;
        std::uint16_t locate;
        Execution kind;
    };

    static bool counted(Execution kind) noexcept {
        return kind != Execution::non_printable_with_price;
    }

    std::vector<SymbolStats> symbols_;
    std::pmr::unordered_map<std::uint64_t, Record> matches_;
    std::pmr::unordered_set<std::uint64_t> broken_;
    VolumeAnomalies anomalies_;
};

}  // namespace itch
