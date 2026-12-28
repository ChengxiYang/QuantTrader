# `IndexCashCarryArbi::State` 状态机设计说明

在股指期货与 ETF 期现套利策略 [IndexCashCarryArbi.h](../src/Strategy/IndexCashCarryArbi.h) / [IndexCashCarryArbi.cpp](../src/Strategy/IndexCashCarryArbi.cpp) 中，`State` 枚举用于驱动策略的有限状态机（FSM），将**空仓等待**、**正向期现套利（`Pos`，Positive）**与**反向期现套利（`Rev`，Reverse）**的开仓、持仓、平仓生命周期清晰隔离，并防止在双腿委托在途期间重复发单或发生跨方向冲突。

---

## 1. 枚举定义

```cpp
enum class State : uint8_t {
    Idle,
    OpeningPos,  // Sell futures + Buy spot
    HoldingPos,
    ClosingPos,  // Buy futures + Sell spot
    OpeningRev,  // Buy futures + Sell spot
    HoldingRev,
    ClosingRev,  // Sell futures + Buy spot
};
```

---

## 2. 各状态含义详解

| 状态 | 类型 | 中文含义 | 期货腿操作 | 现货 ETF 腿操作 | 触发条件与流转逻辑 |
|---|---|---|---|---|---|
| `Idle` | 稳态 | 空仓等待 | 无 | 无 | 实时监控期现可成交基差：<br>• 当 `pos_open_basis >= open_basis_` 且现货卖一深度充足 → 转入 `OpeningPos`；<br>• 当 `allow_reverse_ == true`、`rev_open_basis <= rev_open_basis_`、现货可卖底仓及买一深度充足 → 转入 `OpeningRev`。 |
| `OpeningPos` | 过渡态 | 正向套利开仓中 | 卖出开仓（`Sell + Open`） | 买入现货（`Buy + None`） | 阻塞新信号评估，等待双腿终态（含单腿拒单撤单、超时撤单与瘸腿追单）：<br>• 两腿均成交 → 累加组数与持仓，转入 `HoldingPos`；<br>• 否则 → 回退至 `HoldingPos`（已有底仓组）或 `Idle`。 |
| `HoldingPos` | 稳态 | 正向套利持仓中 | 持有空头 | 持有多头 | • 基差收敛（`pos_close_basis <= close_basis_`）且满足现货 T+1 可卖与买一深度 → 转入 `ClosingPos`；<br>• 若 `holding_groups_ < max_groups_` 且再次满足正向开仓条件 → 转入 `OpeningPos` 加仓。 |
| `ClosingPos` | 过渡态 | 正向套利平仓中 | 买入平仓（`Buy + Close/CloseToday`） | 卖出现货（`Sell + None`） | 阻塞新信号评估，等待双腿终态：<br>• 期货与现货套利头寸均清零 → `holding_groups_ = 0`，回到 `Idle`；<br>• 若未完全平清 → 留在 `HoldingPos`。 |
| `OpeningRev` | 过渡态 | 反向套利开仓中 | 买入开仓（`Buy + Open`） | 卖出现货底仓（`Sell + None`） | 阻塞新信号评估，等待双腿终态：<br>• 两腿均成交 → 累加组数与持仓，转入 `HoldingRev`；<br>• 否则 → 回退至 `HoldingRev`（已有持仓组）或 `Idle`。 |
| `HoldingRev` | 稳态 | 反向套利持仓中 | 持有多头 | 已减仓现货底仓 | • 贴水修复（`rev_close_basis >= rev_close_basis_`）且现货卖一深度充足 → 转入 `ClosingRev`；<br>• 若 `holding_groups_ < max_groups_` 且再次满足反向开仓条件 → 转入 `OpeningRev` 加仓。 |
| `ClosingRev` | 过渡态 | 反向套利平仓中 | 卖出平仓（`Sell + Close/CloseToday`） | 买回现货（`Buy + None`） | 阻塞新信号评估，等待双腿终态：<br>• 期货与现货套利头寸均清零 → `holding_groups_ = 0`，回到 `Idle`；<br>• 若未完全平清 → 留在 `HoldingRev`。 |

---

## 3. 状态机流转图

```mermaid
stateDiagram-v2
    [*] --> Idle

    %% 正向期现套利（期货升水 -> 回归）
    Idle --> OpeningPos : pos_open_basis >= open_basis_
    OpeningPos --> HoldingPos : 双腿均成交
    OpeningPos --> Idle : 未成且 holding_groups_ == 0
    HoldingPos --> OpeningPos : 加仓 (holding_groups_ < max_groups_)
    HoldingPos --> ClosingPos : pos_close_basis <= close_basis_ (且现货可卖)
    ClosingPos --> Idle : 持仓全部平清
    ClosingPos --> HoldingPos : 部分平仓剩余未清

    %% 反向期现套利（期货深贴水 -> 修复）
    Idle --> OpeningRev : allow_reverse_ && rev_open_basis <= rev_open_basis_
    OpeningRev --> HoldingRev : 双腿均成交
    OpeningRev --> Idle : 未成且 holding_groups_ == 0
    HoldingRev --> OpeningRev : 加仓 (holding_groups_ < max_groups_)
    HoldingRev --> ClosingRev : rev_close_basis >= rev_close_basis_
    ClosingRev --> Idle : 持仓全部平清
    ClosingRev --> HoldingRev : 部分平仓剩余未清
```

---

## 4. 基差计算与状态保护机制

1. **可成交基差定义（全链路 `int64_t` 定点数）**
   - 正向开仓（卖期货买现货）：`pos_open_basis = fut.bid1 - spot.ask1 * spot_scale - fair_basis`
   - 正向平仓（买期货卖现货）：`pos_close_basis = fut.ask1 - spot.bid1 * spot_scale - fair_basis`
   - 反向开仓（买期货卖现货）：`rev_open_basis = fut.ask1 - spot.bid1 * spot_scale - fair_basis`
   - 反向平仓（卖期货买现货）：`rev_close_basis = fut.bid1 - spot.ask1 * spot_scale - fair_basis`

2. **过渡态防重入保护**
   - 只要处于 `OpeningPos`、`ClosingPos`、`OpeningRev`、`ClosingRev` 任一过渡态，`evaluate_signals()` 直接返回，避免在委托尚未终结前重复下单。

3. **撤单确认与瘸腿恢复保护**
   - `on_timer()` 仅在过渡态检查超时（`now_ns - leg.send_ns >= order_timeout_ns_`），先发异步撤单并将 `leg.canceling = true`，严格等待 `on_order()` 终态回报后再决定是否追单（`handle_leg_terminal()`），避免撤单未确认前提前追单导致双倍成交。
   - 若一腿同步发单失败或未成交即被拒/撤，而另一腿仍在途未成交，策略会立即撤销另一腿，避免形成单边裸敞口；若另一腿已经成交，则触发激进偏移追单（最多 `max_chase_retries_` 次）。
   - 仅当 `fut_leg_.active == false && spot_leg_.active == false` 时，`check_completion()` 才会执行状态结算并重置双腿上下文。
