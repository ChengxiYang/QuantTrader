# cd ~/csc_codes/QuantTrader/build/build_x64/bin/QtRunner


import math, os, struct

BLK_FLAG = b"&^%$#@!\x00"
BT_HIS_MINUTE1 = 21
BLOCK_VERSION_RAW_V2 = 3

def write_min1_dsb(filepath, base_price, tick_size, yyyymmdd=20261202, count=60):
    os.makedirs(os.path.dirname(filepath), exist_ok=True)
    header = struct.pack("<8sHH", BLK_FLAG, BT_HIS_MINUTE1, BLOCK_VERSION_RAW_V2)
    bars = bytearray()
    price = base_price
    for i in range(count):
        total_min = 9 * 60 + 31 + i
        hh, mm = divmod(total_min, 60)
        bar_time = (yyyymmdd - 19900000) * 10000 + hh * 100 + mm
        delta = math.sin(i * 0.25) * tick_size * 4 + (tick_size * 2 if i >= count - 5 else 0.0)
        o = round(price, 4)
        c = round(max(tick_size, price + delta), 4)
        h = round(max(o, c) + tick_size * 2, 4)
        l = round(max(tick_size, min(o, c) - tick_size * 2), 4)
        vol = 1000.0 + i * 100.0
        money = vol * c
        bars += struct.pack("<IIQ9d", 0, 0, bar_time, o, h, l, c, 0.0, money, vol, 0.0, 0.0)
        price = c

    with open(filepath, "wb") as f:
        f.write(header)
        f.write(bars)
    print(f"Generated {filepath} ({count} bars, {len(header) + len(bars)} bytes)")

write_min1_dsb("./storage/his/min1/SSE/600000.dsb", 10.20, 0.01)
write_min1_dsb("./storage/his/min1/SSE/510300.dsb", 4.150, 0.001)
write_min1_dsb("./storage/his/min1/SZSE/159915.dsb", 2.180, 0.001)
