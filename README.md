# Project LOB: final presentation code

## What's new
- `src/CsvLoader.h`: loads Binance aggTrades CSV rows (timestamp,price,qty,side) as Orders. Prices parsed as exact cents, quantity as integer lots of 0.00001 BTC.
- `src/OrderBookMap.h/.cpp`: the std::map engine from MainmapVer.cpp, moved onto the shared Order.h/Trade.h. Matching logic unchanged; a trade counter was added.
- `src/OrderBookFast.h`: new engine. std::map of integer cents -> std::list FIFO, plus an unordered_map id index for O(1) cancel.
- `src/OrderBook.h/.cpp`: summer vector engine, unchanged except a trade counter and levelCount().
- `src/bench_real.cpp`: runs all three engines on the same CSV files, plus a cancel benchmark.
- `final_analysis.py`: order-flow, price-clustering and CLOB vs AMM analysis (now parses ISO timestamps).
- `results.csv`: the benchmark output used in the slides.

## Run
    cd final/src
    g++ -O2 -std=c++17 bench_real.cpp OrderBook.cpp OrderBookMap.cpp -o bench_real
    ./bench_real --runs 15 ../data/2026-09-28.csv ../data/2026-09-29.csv ../data/2026-09-30.csv

    cd ..
    python final_analysis.py data/2026-09-28.csv data/2026-09-29.csv data/2026-09-30.csv

The summer synthetic benchmark (main.cpp) still builds with this OrderBook.cpp.
