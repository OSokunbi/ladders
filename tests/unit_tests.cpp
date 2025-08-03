#include "orderbook.hpp"

#include <cassert>
#include <iostream>
#include <memory>
#include <vector>

void run_unit_tests() {
  {
    OrderBookLadder ob(900, 1100);
    BestBidAsk bba{};
    std::vector<TradeEvent> trades;
    Order o1(1, OrderType::Limit, Side::SELL, 1000, 10, 0);
    ob.process_order(std::make_unique<Order>(o1), bba, trades);
    assert(bba.ask_price == 1000);
    Order o2(2, OrderType::IOC, Side::BUY, 1000, 5, 0);
    ob.process_order(std::make_unique<Order>(o2), bba, trades);
    assert(bba.bid_size == 0);
    assert(bba.ask_size == 5);
  }
  {
    OrderBookLadder ob(900, 1100);
    BestBidAsk bba{};
    std::vector<TradeEvent> trades;
    Order o1(1, OrderType::Limit, Side::SELL, 1000, 3, 0);
    ob.process_order(std::make_unique<Order>(o1), bba, trades);
    Order o2(2, OrderType::FOK, Side::BUY, 1000, 5, 0);
    ob.process_order(std::make_unique<Order>(o2), bba, trades);
    assert(bba.ask_price == 1000 && bba.ask_size == 3);
  }
  {
    OrderBookLadder ob(900, 1100);
    BestBidAsk bba{};
    std::vector<TradeEvent> trades;
    Order o1(1, OrderType::Limit, Side::BUY, 1000, 10, 0);
    ob.process_order(std::make_unique<Order>(o1), bba, trades);
    assert(bba.bid_price == 1000);
    ob.amend_order(1, 1010, std::nullopt, bba);
    assert(bba.bid_price == 1010);
  }
  {
    OrderBookLadder ob(900, 1100);
    BestBidAsk bba{};
    std::vector<TradeEvent> trades;
    Order o1(1, OrderType::Limit, Side::BUY, 1000, 10, 0);
    ob.process_order(std::make_unique<Order>(o1), bba, trades);
    assert(bba.bid_price == 1000);
    ob.cancel_order(1, bba);
    assert(bba.bid_size == 0);
  }

  std::cout << "[UNIT TESTS] all passed\n";
}

int main() {
  run_unit_tests();
  return 0;
}
