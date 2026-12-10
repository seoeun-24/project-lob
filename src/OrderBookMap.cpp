#include <iostream>
#include <algorithm>
#include <iterator>
#include "OrderBookMap.h"

void OrderBookMap::addOrder(Order order)
{
    if (order.side == Side::BUY)
    {
        // Match against sell levels, starting from the lowest price (best for buyer).
        auto it = sellLevels.begin();
        while (it != sellLevels.end() && order.quantity > 0)
        {
            double levelPrice = it->first;
            if (order.price < levelPrice)
                break; // no more crossable levels

            std::vector<Order> &ordersAtLevel = it->second;
            size_t i = 0;
            while (i < ordersAtLevel.size() && order.quantity > 0)
            {
                Order &restingOrder = ordersAtLevel[i];
                int tradeQty = std::min(order.quantity, restingOrder.quantity);

                Trade trade{order.id, restingOrder.id, levelPrice, tradeQty};
                (void)trade;
                trades++;

                order.quantity -= tradeQty;
                restingOrder.quantity -= tradeQty;

                if (restingOrder.quantity == 0)
                {
                    ordersAtLevel.erase(ordersAtLevel.begin() + i);
                }
                else
                {
                    i++;
                }
            }

            if (ordersAtLevel.empty())
            {
                it = sellLevels.erase(it); // remove empty price level, advances iterator
            }
            else
            {
                ++it;
            }
        }

        if (order.quantity > 0)
        {
            buyLevels[order.price].push_back(order);
        }
    }
    else
    {
        // SELL: match against buy levels, starting from the highest price (best for seller).
        auto it = buyLevels.rbegin();
        while (it != buyLevels.rend() && order.quantity > 0)
        {
            double levelPrice = it->first;
            if (order.price > levelPrice)
                break;

            std::vector<Order> &ordersAtLevel = it->second;
            size_t i = 0;
            while (i < ordersAtLevel.size() && order.quantity > 0)
            {
                Order &restingOrder = ordersAtLevel[i];
                int tradeQty = std::min(order.quantity, restingOrder.quantity);

                Trade trade{restingOrder.id, order.id, levelPrice, tradeQty};
                (void)trade;
                trades++;

                order.quantity -= tradeQty;
                restingOrder.quantity -= tradeQty;

                if (restingOrder.quantity == 0)
                {
                    ordersAtLevel.erase(ordersAtLevel.begin() + i);
                }
                else
                {
                    i++;
                }
            }

            if (ordersAtLevel.empty())
            {
                // erase via reverse_iterator requires converting to a forward iterator
                it = std::map<double, std::vector<Order>>::reverse_iterator(
                    buyLevels.erase(std::next(it).base()));
            }
            else
            {
                ++it;
            }
        }

        if (order.quantity > 0)
        {
            sellLevels[order.price].push_back(order);
        }
    }
}

void OrderBookMap::printBook() const
{
    int buyCount = 0, sellCount = 0;
    for (const auto &[price, orders] : buyLevels)
        buyCount += orders.size();
    for (const auto &[price, orders] : sellLevels)
        sellCount += orders.size();

    std::cout << "\n--- Order Book (map-based) ---\n";
    std::cout << "BUY orders: " << buyCount << "\n";
    std::cout << "SELL orders: " << sellCount << "\n";
    std::cout << "------------------\n\n";
}

