#include "orderbook.hpp"

#include <chrono>
#include <iostream>
#include <memory>
#include <random>
#include <vector>
#include <optional>

int main(int argc, char **argv) {
  int seed = 42;
  if (argc > 1) seed = std::atoi(argv[1]);
  std::mt19937 rng(seed);
  std::uniform_int_distribution<int> side_d(0, 1);
  std::uniform_int_distribution<Price> price_d(990, 1010);
  std::uniform_int_distribution<Quantity> qty_d(1, 5);
  std::uniform_real_distribution<double> type_d(0.0, 1.0);

  std::vector<int> active_ids;
  std::vector<orderbook::Order> base_orders;
  uint32_t id_counter = 1;

  for (int i = 0; i < 1000; ++i) {
    orderbook::Side side = side_d(rng) == 0 ? orderbook::Side::BUY : orderbook::Side::SELL;
    orderbook::OrderType ot = orderbook::OrderType::Limit;
    Price price = price_d(rng);
    Quantity qty = qty_d(rng);
    base_orders.emplace_back(id_counter, ot, side, price, qty, 0);
    active_ids.push_back(id_counter);
    id_counter++;
  }

  orderbook::OrderBookLadder book(900, 1100);
  orderbook::BestBidAsk bba{};
  orderbook::TopOfBook tob;
  tob.seq.store(0);
  tob.best_bid_ask = orderbook::BestBidAsk{};
  std::vector<orderbook::TradeEvent> trades;

  for (auto &o : base_orders) {
    book.process_order(std::make_unique<orderbook::Order>(o), bba, trades);
    publish_top_of_book(tob, bba);
  }

  for (int i = 0; i < 4000; ++i) {
    double t = type_d(rng);
    if (t < 0.1 && !active_ids.empty()) {
      uint32_t to_cancel = active_ids[rng() % active_ids.size()];
      book.cancel_order(to_cancel, bba);
    } else if (t < 0.2 && !active_ids.empty()) {
      uint32_t to_amend = active_ids[rng() % active_ids.size()];
      std::optional<Price> new_price =
          (type_d(rng) < 0.5) ? std::optional<Price>(price_d(rng)) : std::nullopt;
      std::optional<Quantity> new_qty =
          (type_d(rng) < 0.5) ? std::optional<Quantity>(qty_d(rng)) : std::nullopt;
      book.amend_order(to_amend, new_price, new_qty, bba);
    } else {
      orderbook::Side side = side_d(rng) == 0 ? orderbook::Side::BUY : orderbook::Side::SELL;
      double tt = type_d(rng);
      orderbook::OrderType ot;
      if (tt < 0.05)
        ot = orderbook::OrderType::Market;
      else if (tt < 0.15)
        ot = orderbook::OrderType::IOC;
      else if (tt < 0.20)
        ot = orderbook::OrderType::FOK;
      else
        ot = orderbook::OrderType::Limit;
      Price price = price_d(rng);
      Quantity qty = qty_d(rng);
      orderbook::Order o(id_counter, ot, side, price, qty, 0);
      book.process_order(std::make_unique<orderbook::Order>(o), bba, trades);
      active_ids.push_back(id_counter);
      id_counter++;
    }
    publish_top_of_book(tob, bba);
  }

  std::cout << "Final best bid: " << bba.bid_price << " size=" << bba.bid_size << "\n";
  std::cout << "Final best ask: " << bba.ask_price << " size=" << bba.ask_size << "\n";
  std::cout << "Trades emitted: " << trades.size() << "\n";
  return 0;
}
