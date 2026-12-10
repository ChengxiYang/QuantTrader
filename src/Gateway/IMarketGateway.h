#pragma once

#include <cstdint>

#include "Core/Instrument.h"
#include "Core/MarketData.h"

namespace qt {

// Callback sink supplied to each IMarketGateway instance.
// Each gateway receives its own dedicated SPSC-backed sink -> strictly single-producer!
class IMarketSink {
   public:
    virtual ~IMarketSink() = default;
    virtual void on_tick(const MarketTick& tick) noexcept = 0;
    virtual void on_l2_order(const L2Order& order) noexcept = 0;
    virtual void on_l2_trade(const L2Trade& trade) noexcept = 0;
    virtual void on_phase_change(Exchange exch, TradingPhase phase) noexcept = 0;
};

// Dynamic plugin interface for upstream real-time market data feeds
// (A-share/ETF L1/L2, Futures CTP/REM/FEMAS, FPGA multicast, or Mock).
class IMarketGateway {
   public:
    virtual ~IMarketGateway() = default;

    virtual const char* name() const noexcept = 0;

    virtual bool init(const char* yaml_cfg,
                      const InstrumentRegistry* registry,
                      IMarketSink* sink) = 0;

    virtual bool start() = 0;
    virtual void stop() = 0;

    virtual bool subscribe(InstrumentId inst_id) = 0;
};

}  // namespace qt
