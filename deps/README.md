# 第三方柜台 / 行情源 SDK 目录规范

`deps/` 按第三方厂商 / 柜台 / 行情源独立分目录存放，统一遵循 `<vendor>/{include,lib}` 结构，避免不同柜台头文件与动态库互相污染：

```text
deps/
├── xtp/          # 中泰 XTP 现货/ETF 柜台 SDK
│   ├── include/  # 头文件 (*.h)
│   └── lib/      # 动态库 (libxtptraderapi.so 等)
└── rootnet/      # 根网交易柜台 SDK（预留，优先接入）
    ├── include/  # 放置根网柜台头文件
    └── lib/      # 放置根网柜台动态库 (*.so)
```

后续接入其他交易柜台或行情源（如 `ctp/`、`rem/`、`femas/`、`atp/`、`oes/`、`ldds/` 等）时，按同样规则在 `deps/<vendor>/` 下建立 `include/` 与 `lib/` 子目录，并在根 `CMakeLists.txt` 与 `src/Gateway/CMakeLists.txt` 中注册对应的可选插件目标。
