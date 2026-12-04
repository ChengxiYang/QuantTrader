/*!
 * \file WtDtPorter.h
 * \project	WonderTrader
 *
 * \author Wesley
 * \date 2020/03/30
 *
 * \brief
 */
#pragma once

#include "Includes/WTSTypes.h"

NS_WTP_BEGIN
struct WTSBarStruct;
struct WTSTickStruct;
struct WTSOrdDtlStruct;
struct WTSOrdQueStruct;
struct WTSTransStruct;
NS_WTP_END

USING_NS_WTP;

typedef void(PORTER_FLAG* FuncLogCallback)(QtString message);
typedef void(PORTER_FLAG* FuncGetBarsCallback)(WTSBarStruct* bar, QtUInt32 count, bool isLast);
typedef void(PORTER_FLAG* FuncGetTicksCallback)(WTSTickStruct* tick, QtUInt32 count, bool isLast);
typedef void(PORTER_FLAG* FuncGetOrdDtlCallback)(WTSOrdDtlStruct* item, QtUInt32 count, bool isLast);
typedef void(PORTER_FLAG* FuncGetOrdQueCallback)(WTSOrdQueStruct* item, QtUInt32 count, bool isLast);
typedef void(PORTER_FLAG* FuncGetTransCallback)(WTSTransStruct* item, QtUInt32 count, bool isLast);
typedef void(PORTER_FLAG* FuncCountDataCallback)(QtUInt32 dataCnt);

// 改成直接从python传内存块的方式
// typedef bool(PORTER_FLAG *FuncGetBarItem)(WTSBarStruct* curBar,int idx);
// typedef bool(PORTER_FLAG *FuncGetTickItem)(WTSTickStruct* curTick, int idx);

#ifdef __cplusplus
extern "C" {
#endif
EXPORT_FLAG void dump_bars(QtString binFolder, QtString csvFolder, QtString strFilter = "",
                           FuncLogCallback cbLogger = NULL);
EXPORT_FLAG void dump_ticks(QtString binFolder, QtString csvFolder, QtString strFilter = "",
                            FuncLogCallback cbLogger = NULL);
EXPORT_FLAG void trans_csv_bars(QtString csvFolder, QtString binFolder, QtString period,
                                FuncLogCallback cbLogger = NULL);

EXPORT_FLAG QtUInt32 read_dsb_ticks(QtString tickFile, FuncGetTicksCallback cb, FuncCountDataCallback cbCnt,
                                    FuncLogCallback cbLogger = NULL);
EXPORT_FLAG QtUInt32 read_dsb_order_details(QtString dataFile, FuncGetOrdDtlCallback cb, FuncCountDataCallback cbCnt,
                                            FuncLogCallback cbLogger = NULL);
EXPORT_FLAG QtUInt32 read_dsb_order_queues(QtString dataFile, FuncGetOrdQueCallback cb, FuncCountDataCallback cbCnt,
                                           FuncLogCallback cbLogger = NULL);
EXPORT_FLAG QtUInt32 read_dsb_transactions(QtString dataFile, FuncGetTransCallback cb, FuncCountDataCallback cbCnt,
                                           FuncLogCallback cbLogger = NULL);

EXPORT_FLAG QtUInt32 read_dsb_bars(QtString barFile, FuncGetBarsCallback cb, FuncCountDataCallback cbCnt,
                                   FuncLogCallback cbLogger = NULL);

EXPORT_FLAG QtUInt32 read_dmb_ticks(QtString tickFile, FuncGetTicksCallback cb, FuncCountDataCallback cbCnt,
                                    FuncLogCallback cbLogger = NULL);
EXPORT_FLAG QtUInt32 read_dmb_bars(QtString barFile, FuncGetBarsCallback cb, FuncCountDataCallback cbCnt,
                                   FuncLogCallback cbLogger = NULL);

// EXPORT_FLAG bool		trans_bars(QtString barFile, FuncGetBarItem getter, int count, QtString period, FuncLogCallback
// cbLogger = NULL); EXPORT_FLAG bool		trans_ticks(QtString tickFile, FuncGetTickItem getter, int count,
// FuncLogCallback cbLogger = NULL);

EXPORT_FLAG bool store_bars(QtString barFile, WTSBarStruct* firstBar, int count, QtString period,
                            FuncLogCallback cbLogger = NULL);
EXPORT_FLAG bool store_ticks(QtString tickFile, WTSTickStruct* firstTick, int count, FuncLogCallback cbLogger = NULL);

// 股票level2数据存储
EXPORT_FLAG bool store_order_details(QtString tickFile, WTSOrdDtlStruct* firstItem, int count,
                                     FuncLogCallback cbLogger = NULL);
EXPORT_FLAG bool store_order_queues(QtString tickFile, WTSOrdQueStruct* firstItem, int count,
                                    FuncLogCallback cbLogger = NULL);
EXPORT_FLAG bool store_transactions(QtString tickFile, WTSTransStruct* firstItem, int count,
                                    FuncLogCallback cbLogger = NULL);

EXPORT_FLAG QtUInt32 resample_bars(QtString barFile, FuncGetBarsCallback cb, FuncCountDataCallback cbCnt,
                                   QtUInt64 fromTime, QtUInt64 endTime, QtString period, QtUInt32 times,
                                   QtString sessInfo, FuncLogCallback cbLogger = NULL, bool bAlignSec = false);
#ifdef __cplusplus
}
#endif