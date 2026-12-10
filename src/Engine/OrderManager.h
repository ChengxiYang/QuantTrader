#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Core/Order.h"

namespace qt {

// Zero-allocation pre-allocated Order Management System (OMS).
// - Direct O(1) slot indexing by monotonic local_id sequence number.
// - Pre-allocated open-addressed gateway_order_id -> local_id table.
// - Per-instrument active order lists for O(active) Self-Trade Prevention & cancel_all.
class OrderManager {
   public:
    static constexpr std::size_t kPoolSize = 65536;
    static constexpr std::size_t kPoolMask = kPoolSize - 1;
    static constexpr std::size_t kGwHashSize = 131072;
    static constexpr std::size_t kGwHashMask = kGwHashSize - 1;
    static constexpr std::size_t kMaxActivePerInst = 64;

    struct ActiveList {
        std::array<OrderId, kMaxActivePerInst> ids{};
        uint16_t count{0};

        inline bool add(OrderId id) noexcept {
            if (count >= kMaxActivePerInst) return false;
            ids[count++] = id;
            return true;
        }
        inline void remove(OrderId id) noexcept {
            for (uint16_t i = 0; i < count; ++i) {
                if (ids[i] == id) {
                    ids[i] = ids[--count];
                    return;
                }
            }
        }
    };

    void init(std::size_t num_instruments, uint32_t session_id = 1);

    // Generate next globally unique 64-bit local order ID (never wraps).
    inline OrderId next_order_id() noexcept {
        const uint64_t seq = ++seq_;
        return (static_cast<uint64_t>(session_id_) << 40) | (seq & 0xFFFFFFFFFFULL);
    }

    // Create PendingNew order record in O(1) with zero heap allocation.
    OrderRecord* create_order(const OrderRequest& req, Money frozen_money, TimestampNs now_ns) noexcept;

    // Bind gateway-assigned order ID (e.g., XTP order_xtp_id) -> local_id.
    void bind_gateway_order_id(OrderId local_id, uint64_t gw_order_id) noexcept;

    // O(1) lookup by local_id or gateway_order_id.
    OrderRecord* find(OrderId local_id) noexcept;
    const OrderRecord* find(OrderId local_id) const noexcept;
    OrderRecord* find_by_gateway_id(uint64_t gw_order_id) noexcept;

    // Transition helpers (return newly released leaves qty if terminal).
    bool mark_pending_cancel(OrderId local_id, TimestampNs now_ns) noexcept;
    Qty  apply_status(OrderRecord& ord,
                      OrderStatus new_status,
                      uint64_t gw_order_id,
                      Qty filled_qty,
                      Qty canceled_qty,
                      RejectReason reason,
                      TimestampNs now_ns) noexcept;
    bool apply_trade(OrderRecord& ord, Price fill_px, Qty fill_qty, TimestampNs now_ns) noexcept;

    // Pre-trade Self-Trade Prevention check in O(active_orders_for_inst).
    bool would_self_trade(InstrumentId inst_id, Side side, Price price, OrderType order_type) const noexcept;

    const ActiveList* active_orders(InstrumentId inst_id) const noexcept {
        return inst_id < active_by_inst_.size() ? &active_by_inst_[inst_id] : nullptr;
    }

    uint64_t total_orders_created() const noexcept { return seq_; }

   private:
    struct GwSlot {
        uint64_t gw_id{0};
        OrderId  local_id{kInvalidOrderId};
    };

    inline std::size_t slot_index(OrderId local_id) const noexcept {
        return static_cast<std::size_t>(local_id & kPoolMask);
    }

    uint32_t session_id_{1};
    uint64_t seq_{0};
    std::vector<OrderRecord> pool_;
    std::vector<GwSlot> gw_map_;
    std::vector<ActiveList> active_by_inst_;
};

}  // namespace qt
