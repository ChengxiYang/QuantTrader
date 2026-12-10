#include "Engine/OrderManager.h"

#include <algorithm>

namespace qt {

void OrderManager::init(std::size_t num_instruments, uint32_t session_id) {
    session_id_ = (session_id == 0) ? 1U : (session_id & 0xFFFFFFU);
    seq_ = 0;
    pool_.assign(kPoolSize, OrderRecord{});
    gw_map_.assign(kGwHashSize, GwSlot{});
    active_by_inst_.assign(num_instruments, ActiveList{});
}

OrderRecord* OrderManager::create_order(const OrderRequest& req,
                                        Money frozen_money,
                                        TimestampNs now_ns) noexcept {
    if (req.local_id == kInvalidOrderId || req.inst_id >= active_by_inst_.size()) {
        return nullptr;
    }
    OrderRecord& slot = pool_[slot_index(req.local_id)];
    if (slot.local_id != kInvalidOrderId && slot.is_active()) {
        // Active slot collision -> pool exhausted
        return nullptr;
    }
    if (!active_by_inst_[req.inst_id].add(req.local_id)) {
        return nullptr;
    }

    slot = OrderRecord{};
    slot.local_id = req.local_id;
    slot.inst_id = req.inst_id;
    slot.strategy_id = req.strategy_id;
    slot.gateway_id = req.gateway_id;
    slot.side = req.side;
    slot.offset = req.offset;
    slot.order_type = req.order_type;
    slot.tif = req.tif;
    slot.biz_type = req.biz_type;
    slot.status = OrderStatus::PendingNew;
    slot.price = req.price;
    slot.qty = req.qty;
    slot.frozen_money = frozen_money;
    slot.user_tag = req.user_tag;
    slot.create_ns = now_ns;
    slot.update_ns = now_ns;
    return &slot;
}

void OrderManager::bind_gateway_order_id(OrderId local_id, uint64_t gw_order_id) noexcept {
    if (local_id == kInvalidOrderId || gw_order_id == 0) return;
    OrderRecord* ord = find(local_id);
    if (ord) {
        ord->gateway_order_id = gw_order_id;
    }
    // Open-addressed linear probing (Knuth multiplicative hash)
    std::size_t idx = static_cast<std::size_t>((gw_order_id * 11400714819323198485ULL) >> 47) & kGwHashMask;
    for (std::size_t probe = 0; probe < 64; ++probe) {
        auto& s = gw_map_[(idx + probe) & kGwHashMask];
        if (s.gw_id == 0 || s.gw_id == gw_order_id) {
            s.gw_id = gw_order_id;
            s.local_id = local_id;
            return;
        }
    }
}

OrderRecord* OrderManager::find(OrderId local_id) noexcept {
    if (local_id == kInvalidOrderId || pool_.empty()) return nullptr;
    OrderRecord& slot = pool_[slot_index(local_id)];
    return slot.local_id == local_id ? &slot : nullptr;
}

const OrderRecord* OrderManager::find(OrderId local_id) const noexcept {
    if (local_id == kInvalidOrderId || pool_.empty()) return nullptr;
    const OrderRecord& slot = pool_[slot_index(local_id)];
    return slot.local_id == local_id ? &slot : nullptr;
}

OrderRecord* OrderManager::find_by_gateway_id(uint64_t gw_order_id) noexcept {
    if (gw_order_id == 0 || gw_map_.empty()) return nullptr;
    std::size_t idx = static_cast<std::size_t>((gw_order_id * 11400714819323198485ULL) >> 47) & kGwHashMask;
    for (std::size_t probe = 0; probe < 64; ++probe) {
        const auto& s = gw_map_[(idx + probe) & kGwHashMask];
        if (s.gw_id == 0) return nullptr;
        if (s.gw_id == gw_order_id) {
            return find(s.local_id);
        }
    }
    return nullptr;
}

bool OrderManager::mark_pending_cancel(OrderId local_id, TimestampNs now_ns) noexcept {
    OrderRecord* ord = find(local_id);
    if (!ord || !ord->is_active()) return false;
    ord->cancel_requested = true;
    if (ord->status == OrderStatus::New || ord->status == OrderStatus::PartiallyFilled) {
        ord->status = OrderStatus::PendingCancel;
    }
    ord->update_ns = now_ns;
    return true;
}

Qty OrderManager::apply_status(OrderRecord& ord,
                               OrderStatus new_status,
                               uint64_t gw_order_id,
                               Qty filled_qty,
                               Qty canceled_qty,
                               RejectReason reason,
                               TimestampNs now_ns) noexcept {
    if (gw_order_id != 0 && ord.gateway_order_id == 0) {
        bind_gateway_order_id(ord.local_id, gw_order_id);
    }

    // Never regress out of a terminal state
    if (is_terminal_status(ord.status)) {
        return 0;
    }

    const Qty prev_leaves = ord.leaves_qty();
    if (filled_qty > ord.filled_qty) {
        ord.filled_qty = std::min(filled_qty, ord.qty);
    }

    Qty released = 0;
    if (new_status == OrderStatus::Canceled || new_status == OrderStatus::Rejected) {
        ord.status = new_status;
        ord.reject_reason = reason;
        const Qty target_cxl = (canceled_qty > 0) ? canceled_qty : (ord.qty - ord.filled_qty);
        ord.canceled_qty = std::max(ord.canceled_qty, std::min(target_cxl, ord.qty - ord.filled_qty));
        released = std::max<Qty>(0, prev_leaves - ord.leaves_qty());
        active_by_inst_[ord.inst_id].remove(ord.local_id);
    } else if (new_status == OrderStatus::Filled || ord.filled_qty >= ord.qty) {
        ord.status = OrderStatus::Filled;
        ord.filled_qty = ord.qty;
        active_by_inst_[ord.inst_id].remove(ord.local_id);
    } else if (new_status == OrderStatus::PartiallyFilled) {
        if (ord.status != OrderStatus::PendingCancel) {
            ord.status = OrderStatus::PartiallyFilled;
        }
    } else if (new_status == OrderStatus::New) {
        if (ord.status == OrderStatus::PendingNew) {
            ord.status = OrderStatus::New;
        }
    }

    ord.update_ns = now_ns;
    return released;
}

bool OrderManager::apply_trade(OrderRecord& ord, Price fill_px, Qty fill_qty, TimestampNs now_ns) noexcept {
    if (fill_qty <= 0) return false;
    const Qty prev_filled = ord.filled_qty;
    const Qty new_filled = std::min(ord.qty, prev_filled + fill_qty);
    if (new_filled > 0) {
        Int128 tot = static_cast<Int128>(ord.avg_fill_price) * prev_filled +
                       static_cast<Int128>(fill_px) * (new_filled - prev_filled);
        ord.avg_fill_price = static_cast<Price>(tot / new_filled);
    }
    ord.filled_qty = new_filled;
    ord.update_ns = now_ns;

    if (ord.filled_qty >= ord.qty) {
        ord.status = OrderStatus::Filled;
        active_by_inst_[ord.inst_id].remove(ord.local_id);
    } else if (!is_terminal_status(ord.status) && ord.status != OrderStatus::PendingCancel) {
        ord.status = OrderStatus::PartiallyFilled;
    }
    return true;
}

bool OrderManager::would_self_trade(InstrumentId inst_id,
                                    Side side,
                                    Price price,
                                    OrderType order_type) const noexcept {
    if (inst_id >= active_by_inst_.size()) return false;
    const auto& list = active_by_inst_[inst_id];
    for (uint16_t i = 0; i < list.count; ++i) {
        const OrderRecord* resting = find(list.ids[i]);
        if (!resting || !resting->is_active() || resting->side == side) continue;
        // Market/Best orders cross any opposite resting order
        if (order_type != OrderType::Limit || resting->order_type != OrderType::Limit) {
            return true;
        }
        if (side == Side::Buy && price >= resting->price) {
            return true;
        }
        if (side == Side::Sell && price <= resting->price) {
            return true;
        }
    }
    return false;
}

}  // namespace qt
