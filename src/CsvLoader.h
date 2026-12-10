#pragma once
// Loads Binance aggTrades CSV rows (timestamp,price,qty,side) as limit orders.
// price: exact cent value (parsed as integer cents, stored as cents/100.0 so equal prices are bit-identical)
// quantity: integer lots of 0.00001 BTC (Binance BTCUSDT step size), so fills are exact
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include "Order.h"

inline long long toCents(const std::string &s) { return std::llround(std::stod(s) * 100.0); }
inline int toLots(const std::string &s) { return static_cast<int>(std::llround(std::stod(s) * 100000.0)); }

inline std::vector<Order> loadCsv(const std::string &path, size_t maxRows = SIZE_MAX)
{
    std::ifstream in(path);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<Order> orders;
    std::string line;
    std::getline(in, line); // header: timestamp,price,qty,side
    int nextId = 1;
    while (orders.size() < maxRows && std::getline(in, line))
    {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string ts, price, qty, side;
        std::getline(ss, ts, ',');
        std::getline(ss, price, ',');
        std::getline(ss, qty, ',');
        std::getline(ss, side, ',');
        if (!side.empty() && side.back() == '\r') side.pop_back();
        Order o;
        o.id = nextId++;
        o.side = (side == "buy") ? Side::BUY : Side::SELL;
        o.price = toCents(price) / 100.0;
        o.quantity = toLots(qty);
        orders.push_back(o);
    }
    return orders;
}
