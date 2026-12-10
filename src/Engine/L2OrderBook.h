#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "Core/MarketData.h"

namespace qt {

// Zero-allocation L2 OrderBook skeleton for SSE/SZSE tick-by-tick reconstruction.
// Maintains top-N sorted bid/ask price levels and tracks ApplSeqNum continuity per channel.
class L2OrderBook {
   public:
    static constexpr std::size_t kLevels = kBookDepth;

    struct Level {
        Price price{0};
        Qty   qty{0};
    };

    void reset() noexcept {
        bids_.fill(Level{});
        asks_.fill(Level{});
        bid_count_ = 0;
        ask_count_ = 0;
        last_seq_ = 0;
        seq_gaps_ = 0;
    }

    // Returns false if a sequence gap was detected.
    bool on_l2_order(const L2Order& ord) noexcept {
        const bool ok = check_seq(ord.appl_seq_num);
        if (ord.price <= 0 || ord.qty <= 0) return ok;
        const Qty delta = (ord.action == 0) ? ord.qty : -ord.qty;
        update_side(ord.side == Side::Buy, ord.price, delta);
        return ok;
    }

    bool on_l2_trade(const L2Trade& trd) noexcept {
        const bool ok = check_seq(trd.appl_seq_num);
        if (trd.price <= 0 || trd.qty <= 0) return ok;
        if (trd.exec_type == 0) {
            // Trade consumes resting liquidity on opposite side of aggressor
            update_side(trd.aggressor_side == Side::Sell, trd.price, -trd.qty);
        }
        return ok;
    }

    void snapshot_to_tick(MarketTick& tick) const noexcept {
        tick.bid_price0 = bid_count_ > 0 ? bids_[0].price : 0;
        tick.bid_qty0   = bid_count_ > 0 ? bids_[0].qty   : 0;
        tick.ask_price0 = ask_count_ > 0 ? asks_[0].price : 0;
        tick.ask_qty0   = ask_count_ > 0 ? asks_[0].qty   : 0;
        tick.depth = static_cast<uint8_t>(std::max(bid_count_, ask_count_));
        for (std::size_t i = 0; i < kLevels; ++i) {
            tick.bid_prices[i] = (i < bid_count_) ? bids_[i].price : 0;
            tick.bid_qtys[i]   = (i < bid_count_) ? bids_[i].qty   : 0;
            tick.ask_prices[i] = (i < ask_count_) ? asks_[i].price : 0;
            tick.ask_qtys[i]   = (i < ask_count_) ? asks_[i].qty   : 0;
        }
    }

    uint64_t seq_gaps() const noexcept { return seq_gaps_; }
    uint64_t last_seq() const noexcept { return last_seq_; }
    std::size_t bid_levels() const noexcept { return bid_count_; }
    std::size_t ask_levels() const noexcept { return ask_count_; }
    Level best_bid() const noexcept { return bid_count_ > 0 ? bids_[0] : Level{}; }
    Level best_ask() const noexcept { return ask_count_ > 0 ? asks_[0] : Level{}; }

   private:
    bool check_seq(uint64_t seq) noexcept {
        if (seq == 0) return true;
        if (last_seq_ != 0 && seq > last_seq_ + 1) {
            ++seq_gaps_;
            last_seq_ = seq;
            return false;
        }
        if (seq > last_seq_) last_seq_ = seq;
        return true;
    }

    void update_side(bool is_bid, Price px, Qty delta) noexcept {
        auto& arr = is_bid ? bids_ : asks_;
        std::size_t& cnt = is_bid ? bid_count_ : ask_count_;

        for (std::size_t i = 0; i < cnt; ++i) {
            if (arr[i].price == px) {
                arr[i].qty += delta;
                if (arr[i].qty <= 0) {
                    for (std::size_t j = i + 1; j < cnt; ++j) arr[j - 1] = arr[j];
                    arr[--cnt] = Level{};
                }
                return;
            }
        }
        if (delta <= 0) return;

        // Insert into sorted position (descending for bids, ascending for asks)
        std::size_t pos = 0;
        while (pos < cnt && (is_bid ? (arr[pos].price > px) : (arr[pos].price < px))) {
            ++pos;
        }
        if (pos >= kLevels) return;
        const std::size_t new_cnt = std::min(cnt + 1, kLevels);
        for (std::size_t j = new_cnt - 1; j > pos; --j) {
            arr[j] = arr[j - 1];
        }
        arr[pos] = Level{px, delta};
        cnt = new_cnt;
    }

    std::array<Level, kLevels> bids_{};
    std::array<Level, kLevels> asks_{};
    std::size_t bid_count_{0};
    std::size_t ask_count_{0};
    uint64_t last_seq_{0};
    uint64_t seq_gaps_{0};
};

}  // namespace qt
