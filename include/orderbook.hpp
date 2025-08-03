#pragma once

#include <cstdint>
#include <optional>
#include <vector>
#include <atomic>
#include <memory>

using Price = uint32_t;
using Quantity = uint32_t;

enum class Side { BUY, SELL };

enum class OrderType {
  GTC,    // Good Till Cancelled
  IOC,    // Immediate Or Cancel
  FOK,    // Fill Or Kill
  Market, // Market orders
  Limit   // Limit orders
};

struct BestBidAsk {
  Price bid_price = 0;
  Quantity bid_size = 0;
  Price ask_price = 0;
  Quantity ask_size = 0;
  uint64_t timestamp = 0;
};

struct TopOfBook {
  std::atomic<uint64_t> seq;
  BestBidAsk best_bid_ask;
};

struct Order {
  uint32_t id;
  OrderType type;
  Side side;
  Price price; // igonred for market orders
  Quantity initial_quantity;
  Quantity remaining_quantity;
  uint64_t timestamp;

  Order() = default;
  Order(uint32_t id, OrderType type, Side side, Price price,
        Quantity initial_quantity, uint64_t timestamp)
      : id(id),
        type(type),
        side(side),
        price(price),
        initial_quantity(initial_quantity),
        remaining_quantity(initial_quantity),
        timestamp(timestamp) {}
};

struct TradeEvent {
  uint32_t buy_order_id;
  uint32_t sell_order_id;
  Price price;
  Quantity quantity;
  uint64_t timestamp;
};

void publish_top_of_book(TopOfBook &tob, const BestBidAsk &bba);
BestBidAsk read_top_of_book(const TopOfBook &tob);

class OrderBookLadder {
public:
  OrderBookLadder(Price min_p, Price max_p);
  ~OrderBookLadder(); 

  OrderBookLadder(const OrderBookLadder&) = delete;
  OrderBookLadder& operator=(const OrderBookLadder&) = delete;
  OrderBookLadder(OrderBookLadder&&) noexcept = default;
  OrderBookLadder& operator=(OrderBookLadder&&) noexcept = default;

  void process_order(std::unique_ptr<Order> incoming, BestBidAsk &out_snapshot,
                     std::vector<TradeEvent> &trades);
  bool cancel_order(uint32_t id, BestBidAsk &out_snapshot);
  bool amend_order(uint32_t id, std::optional<Price> new_price,
                   std::optional<Quantity> new_qty, BestBidAsk &out_snapshot);

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
