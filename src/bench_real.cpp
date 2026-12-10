// Real-data benchmark for Project LOB.
// Replays Binance aggTrades CSV rows as limit orders through three engines:
//   vector : OrderBook      (summer engine, unsorted std::vector, linear scan)
//   map    : OrderBookMap   (summer engine, std::map of price -> std::vector FIFO)
//   fast   : OrderBookFast  (std::map of int cents -> std::list FIFO + id index, supports cancel)
//
// Build: g++ -O2 -std=c++17 bench_real.cpp OrderBook.cpp OrderBookMap.cpp -o bench_real
// Run:   ./bench_real [--rows 52735] [--runs 7] 2026-09-28.csv 2026-09-29.csv 2026-09-30.csv

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <vector>
#include "CsvLoader.h"
#include "OrderBook.h"
#include "OrderBookMap.h"
#include "OrderBookFast.h"

using Clock = std::chrono::steady_clock;

struct RunStats
{
    size_t trades = 0, levels = 0;
    double ordersPerSec = 0, mean = 0, p50 = 0, p99 = 0, p999 = 0, max = 0; // latencies in µs
};

static double pct(const std::vector<double> &s, double p)
{
    return s.empty() ? 0.0 : s[static_cast<size_t>(p * (s.size() - 1))];
}

static RunStats summarize(std::vector<double> &lat, double totalSec, size_t n)
{
    std::sort(lat.begin(), lat.end());
    RunStats r;
    double sum = 0;
    for (double x : lat) sum += x;
    r.mean = sum / lat.size();
    r.p50 = pct(lat, 0.50);
    r.p99 = pct(lat, 0.99);
    r.p999 = pct(lat, 0.999);
    r.max = lat.back();
    r.ordersPerSec = n / totalSec;
    return r;
}

template <class Book>
static RunStats runOnce(const std::vector<Order> &orders)
{
    Book book;
    std::vector<double> lat;
    lat.reserve(orders.size());
    auto t0 = Clock::now();
    for (const auto &o : orders)
    {
        auto s = Clock::now();
        book.addOrder(o);
        auto e = Clock::now();
        lat.push_back(std::chrono::duration<double, std::micro>(e - s).count());
    }
    auto t1 = Clock::now();
    RunStats r = summarize(lat, std::chrono::duration<double>(t1 - t0).count(), orders.size());
    r.trades = book.tradeCount();
    r.levels = book.levelCount();
    return r;
}

// Repeat a run and keep the median run by throughput; also report the min..max throughput range.
template <class Book>
static void bench(const char *engine, const std::string &day, const std::vector<Order> &orders, int runs)
{
    std::vector<RunStats> all;
    for (int i = 0; i < runs; i++) all.push_back(runOnce<Book>(orders));
    std::sort(all.begin(), all.end(), [](auto &a, auto &b) { return a.ordersPerSec < b.ordersPerSec; });
    const RunStats &m = all[all.size() / 2];
    std::printf("%-6s,%-10s,%zu,%zu,%zu,%.0f,%.0f,%.0f,%.4f,%.4f,%.4f,%.4f,%.2f\n",
                engine, day.c_str(), orders.size(), m.trades, m.levels, m.ordersPerSec,
                all.front().ordersPerSec, all.back().ordersPerSec, m.mean, m.p50, m.p99, m.p999, m.max);
}

// Cancel benchmark: after each real order, issue k cancels so that cancels make up `share` of messages.
// Each cancel targets a random id among the last 1,000 orders sent (recent orders are the ones most
// likely to still be resting). A cancel of an already-filled order is a miss, still a full lookup.
static void benchCancel(const std::string &day, const std::vector<Order> &orders, double share, int runs)
{
    int k = static_cast<int>(share / (1.0 - share) + 0.5);
    std::vector<double> rates, hitMeans, hitP99s;
    double hitRate = 0;
    for (int run = 0; run < runs; run++)
    {
        OrderBookFast book;
        std::mt19937 gen(42 + run);
        std::vector<double> hitLat;
        size_t hits = 0, cancels = 0, msgs = 0;
        auto t0 = Clock::now();
        for (const auto &o : orders)
        {
            book.addOrder(o);
            msgs++;
            for (int c = 0; c < k; c++)
            {
                int lo = std::max(1, o.id - 999);
                int id = std::uniform_int_distribution<int>(lo, o.id)(gen);
                auto cs = Clock::now();
                bool hit = book.cancel(id);
                auto ce = Clock::now();
                if (hit) { hitLat.push_back(std::chrono::duration<double, std::micro>(ce - cs).count()); hits++; }
                cancels++;
                msgs++;
            }
        }
        auto t1 = Clock::now();
        rates.push_back(msgs / std::chrono::duration<double>(t1 - t0).count());
        if (!hitLat.empty())
        {
            RunStats h = summarize(hitLat, 1.0, hitLat.size());
            hitMeans.push_back(h.mean);
            hitP99s.push_back(h.p99);
        }
        hitRate = cancels ? 100.0 * hits / cancels : 0;
    }
    auto med = [](std::vector<double> v) { if (v.empty()) return 0.0; std::sort(v.begin(), v.end()); return v[v.size() / 2]; };
    std::printf("cancel,%-10s,%.0f%%,%zu,%.0f,%.4f,%.4f,%.1f\n", day.c_str(), share * 100,
                orders.size() * (k + 1), med(rates), med(hitMeans), med(hitP99s), hitRate);
}

int main(int argc, char **argv)
{
    size_t rows = 52735;
    int runs = 7;
    std::vector<std::string> files;
    for (int i = 1; i < argc; i++)
    {
        if (!std::strcmp(argv[i], "--rows") && i + 1 < argc) rows = std::stoul(argv[++i]);
        else if (!std::strcmp(argv[i], "--runs") && i + 1 < argc) runs = std::stoi(argv[++i]);
        else files.push_back(argv[i]);
    }
    if (files.empty())
    {
        std::cerr << "usage: bench_real [--rows N] [--runs R] file.csv ...\n";
        return 1;
    }

    // timer overhead: cost of two back-to-back clock reads
    std::vector<double> ov;
    for (int i = 0; i < 100000; i++)
    {
        auto a = Clock::now();
        auto b = Clock::now();
        ov.push_back(std::chrono::duration<double, std::micro>(b - a).count());
    }
    std::sort(ov.begin(), ov.end());
    std::printf("# steady_clock overhead per measurement: median %.4f us\n", pct(ov, 0.5));

    std::printf("engine,day,orders,trades,levels_left,orders_per_s,min_rate,max_rate,mean_us,p50_us,p99_us,p999_us,max_us\n");
    std::vector<std::vector<Order>> loaded;
    for (const auto &f : files)
    {
        auto orders = loadCsv(f, rows);
        std::string day = f.substr(f.find_last_of("/\\") + 1);
        day = day.substr(0, day.find(".csv"));
        bench<OrderBook>("vector", day, orders, runs);
        bench<OrderBookMap>("map", day, orders, runs);
        bench<OrderBookFast>("fast", day, orders, runs);
        loaded.push_back(orders);
    }

    std::printf("\ncancel,day,cancel_share,messages,msgs_per_s,cancel_hit_mean_us,cancel_hit_p99_us,cancel_hit_%%\n");
    std::string day0 = files[0].substr(files[0].find_last_of("/\\") + 1);
    day0 = day0.substr(0, day0.find(".csv"));
    for (double share : {0.0, 0.5, 0.9}) benchCancel(day0, loaded[0], share, runs);
    return 0;
}
