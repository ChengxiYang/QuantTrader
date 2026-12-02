/*
 * @Author: ChengxiYang chengxiyang_1996@163.com
 * @Date: 2026-09-15 14:33:01
 * @LastEditors: ChengxiYang chengxiyang_1996@163.com
 * @LastEditTime: 2026-12-02 16:25:23
 * @FilePath: /QuantTrader/src/TradeExecution/WtPorter/ExpSelContext.h
 * @Description: 这是默认设置,请设置`customMade`, 打开koroFileHeader查看配置 进行设置: https://github.com/OBKoro1/koro1FileHeader/wiki/%E9%85%8D%E7%BD%AE
 */
#pragma once
#include "../../StrategyEngine/sel/SelStraBaseCtx.h"

USING_NS_WTP;

class ExpSelContext : public SelStraBaseCtx
{
public:
	ExpSelContext(WtSelEngine* env, const char* name, int32_t slippage);
	virtual ~ExpSelContext();

public:
	virtual void on_init() override;

	virtual void on_session_begin(uint32_t uDate) override;

	virtual void on_session_end(uint32_t uDate) override;

	virtual void on_strategy_schedule(uint32_t curDate, uint32_t curTime) override;

	virtual void on_bar_close(const char* stdCode, const char* period, WTSBarStruct* newBar) override;

	virtual void on_tick_updated(const char* stdCode, WTSTickData* newTick) override;

};

