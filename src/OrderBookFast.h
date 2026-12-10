#pragma once
// Price-time priority engine with O(1) cancel.
//   price levels: std::map keyed by integer cents (sorted, best price at begin/rbegin)
//   each level:   std::list<Order> FIFO queue (erase from the front is O(1), unlike std::vector)
//   order index:  unordered_map<id, location> so cancel is one hash lookup + one list erase
#include <cmath>
#include <functional>
#include <list>
#include <map>
#include <unordered_map>
#include "Order.h"
#include "Trade.h"

class OrderBookFast
{
public:
    void addOrder(Order order)
    {
        long long px = std::llround(order.price * 100.0);
        if (order.side == Side::BUY)
            match(order, px, sellLevels, [](long long in, long long lvl) { return in >= lvl; }, false);
        else
            match(order, px, buyLevels, [](long long in, long long lvl) { return in <= lvl; }, true);
        if (order.quantity > 0)
        {
            auto &levels = (order.side == Side::BUY) ? buyLevels : sellLevels;
            auto &q = levels[px];
            q.push_back(order);
            index[order.id] = {order.side, px, std::prev(q.end())};
        }
    }

    // Returns true if the order was resting and is now removed.
    bool cancel(int id)
    {
        auto it = index.find(id);
        if (it == index.end()) return false;
        auto &levels = (it->second.side == Side::BUY) ? buyLevels : sellLevels;
        auto lvl = levels.find(it->second.price);
        lvl->second.erase(it->second.pos);
        if (lvl->second.empty()) levels.erase(lvl);
        index.erase(it);
        return true;
    }

    size_t tradeCount() const { return trades; }
    size_t levelCount() const { return buyLevels.size() + sellLevels.size(); }
    size_t restingCount() const { return index.size(); }

private:
    using Level = std::list<Order>;
    struct Loc { Side side; long long price; Level::iterator pos; };

    template <class Levels, class Cross>
    void match(Order &order, long long px, Levels &opp, Cross crosses, bool fromTop)
    {
        while (order.quantity > 0 && !opp.empty())
        {
            auto lvl = fromTop ? std::prev(opp.end()) : opp.begin(); // best opposite price
            if (!crosses(px, lvl->first)) break;
            Level &q = lvl->second;
            while (order.quantity > 0 && !q.empty())
            {
                Order &rest = q.front();
                int qty = std::min(order.quantity, rest.quantity);
                Trade t{order.side == Side::BUY ? order.id : rest.id,
                        order.side == Side::SELL ? order.id : rest.id,
                        lvl->first / 100.0, qty};
                (void)t;
                trades++;
                order.quantity -= qty;
                rest.quantity -= qty;
                if (rest.quantity == 0) { index.erase(rest.id); q.pop_front(); }
            }
            if (q.empty()) opp.erase(lvl);
        }
    }

    std::map<long long, Level> buyLevels, sellLevels;
    std::unordered_map<int, Loc> index;
    size_t trades = 0;
};
