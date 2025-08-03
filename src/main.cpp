#include "orderbook.hpp"

#include <chrono>
#include <iostream>
#include <memory>
#include <random>
#include <vector>
#include <optional>

enum class CommandType { NEW_ORDER, CANCEL, AMEND };

struct Command {
  CommandType type;
  Order order;
  uint32_t cancel_id = 0;
  uint32_t amend_id = 0;
  std::optional<Price> new_price;
  std::optional<Quantity> new_quantity;

  static Command New(const Order &o) {
    Command c;
    c.type = CommandType::NEW_ORDER;
    c.order = o;
    return c;
  }
  static Command Cancel(uint32_t id) {
    Command c;
    c.type = CommandType::CANCEL;
    c.cancel_id = id;
    return c;
  }
  static Command Amend(uint32_t id, std::optional<Price> p,
                       std::optional<Quantity> q) {
    Command c;
    c.type = CommandType::AMEND;
    c.amend_id = id;
    c.new_price = p;
    c.new_quantity = q;
    return c;
  }
};

int main() {
  std::mt19937 rng(42);
  std::uniform_int_distribution<int> side_d(0, 1);
  std::uniform_int_distribution<Price> price_d(990, 1010);
  std::uniform_int_distribution<Quantity> qty_d(1, 5);
  std::uniform_real_distribution<double> type_d(0.0, 1.0);

  std::vector<Command> workload;
  uint32_t id_counter = 1;
  std::vector<uint32_t> active_ids;

  for (int i = 0; i < 1000; ++i) {
    Side side = side_d(rng) == 0 ? Side::BUY : Side::SELL;
    OrderType ot = OrderType::Limit;
    Price price = price_d(rng);
    Quantity qty = qty_d(rng);
    Order o(id_counter, ot, side, price, qty, 0);
    workload.push_back(Command::New(o));
    active_ids.push_back(id_counter);
    id_counter++;
  }

  for (int i = 0; i < 4000; ++i) {
    double t = type_d(rng);
    if (t < 0.1 && !active_ids.empty()) {
      uint32_t to_cancel = active_ids[rng() % active_ids.size()];
      workload.push_back(Command::Cancel(to_cancel));
    } else if (t < 0.2 && !active_ids.empty()) {
      uint32_t to_amend = active_ids[rng() % active_ids.size()];
      std::optional<Price> new_price =
          (type_d(rng) < 0.5) ? std::optional<Price>(price_d(rng)) : std::nullopt;
      std::optional<Quantity> new_qty =
          (type_d(rng) < 0.5) ? std::optional<Quantity>(qty_d(rng)) : std::nullopt;
      workload.push_back(Command::Amend(to_amend, new_price, new_qty));
    } else {
      Side side = side_d(rng) == 0 ? Side::BUY : Side::SELL;
      double tt = type_d(rng);
      OrderType ot;
      if (tt < 0.05)
        ot = OrderType::Market;
      else if (tt < 0.15)
        ot = OrderType::IOC;
      else if (tt < 0.20)
        ot = OrderType::FOK;
      else
        ot = OrderType::Limit;
      Price price = price_d(rng);
      Quantity qty = qty_d(rng);
      Order o(id_counter, ot, side, price, qty, 0);
      workload.push_back(Command::New(o));
      active_ids.push_back(id_counter);
      id_counter++;
    }
  }

  OrderBookLadder ladder_book(900, 1100);
  BestBidAsk bba{};
  TopOfBook tob;
  tob.seq.store(0);
  tob.best_bid_ask = BestBidAsk{};
  std::vector<TradeEvent> trades;

  auto start = std::chrono::high_resolution_clock::now();
  for (const auto &cmd : workload) {
    if (cmd.type == CommandType::NEW_ORDER) {
      ladder_book.process_order(std::make_unique<Order>(cmd.order), bba, trades);
      publish_top_of_book(tob, bba);
    } else if (cmd.type == CommandType::CANCEL) {
      ladder_book.cancel_order(cmd.cancel_id, bba);
      publish_top_of_book(tob, bba);
    } else if (cmd.type == CommandType::AMEND) {
      ladder_book.amend_order(cmd.amend_id, cmd.new_price, cmd.new_quantity, bba);
      publish_top_of_book(tob, bba);
    }
  }
  auto end = std::chrono::high_resolution_clock::now();
  double elapsed_ms =
      std::chrono::duration<double, std::milli>(end - start).count();
  size_t ops = workload.size();

  std::cout << "[BENCHMARK] total ops=" << ops
            << " time_ms=" << elapsed_ms
            << " throughput_ops_per_sec=" << (ops / (elapsed_ms / 1000.0))
            << " trades_emitted=" << trades.size() << "\n";

  BestBidAsk snapshot = read_top_of_book(tob);
  std::cout << "Final Top of Book: "
            << "bid=" << snapshot.bid_price << " size=" << snapshot.bid_size
            << " | ask=" << snapshot.ask_price << " size=" << snapshot.ask_size
            << "\n";

  return 0;
}
