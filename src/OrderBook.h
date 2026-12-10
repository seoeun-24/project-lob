#pragma once

#include <set>
#include <vector>
#include "Order.h"

class OrderBook
{
public:
    void addOrder(Order order);
    void printBook() const;
    size_t tradeCount() const { return trades; }
    size_t levelCount() const // distinct resting prices, for comparison with the map engine
    {
        std::set<double> b, s;
        for (const auto &o : buyOrders) b.insert(o.price);
        for (const auto &o : sellOrders) s.insert(o.price);
        return b.size() + s.size();
    }

private:
    std::vector<Order> buyOrders;
    std::vector<Order> sellOrders;
    size_t trades = 0;
};