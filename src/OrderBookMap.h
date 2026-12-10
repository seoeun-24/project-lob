#pragma once
// std::map-based engine from MainmapVer.cpp, refactored to use the shared Order.h / Trade.h.
// Matching logic is unchanged; only counters were added for the benchmark report.
#include <map>
#include <vector>
#include "Order.h"
#include "Trade.h"

class OrderBookMap
{
public:
    void addOrder(Order order);
    void printBook() const;
    size_t tradeCount() const { return trades; }
    size_t levelCount() const { return buyLevels.size() + sellLevels.size(); }

private:
    std::map<double, std::vector<Order>> buyLevels;
    std::map<double, std::vector<Order>> sellLevels;
    size_t trades = 0;
};
