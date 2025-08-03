#include "orderbook.hpp"

#include <algorithm>
#include <chrono>
#include <list>
#include <unordered_map>

void publish_top_of_book(TopOfBook &tob, const BestBidAsk &bba) {
  tob.seq.fetch_add(1, std::memory_order_acq_rel);
  tob.best_bid_ask = bba;
  tob.seq.fetch_add(1, std::memory_order_acq_rel);
}

BestBidAsk read_top_of_book(const TopOfBook &tob) {
  while (true) {
    uint64_t before = tob.seq.load(std::memory_order_acquire);
    if (before & 1)
      continue;
    BestBidAsk copy = tob.best_bid_ask;
    uint64_t after = tob.seq.load(std::memory_order_acquire);
    if (before == after && !(after & 1))
      return copy;
  }
}

struct OrderLocator {
  Side side;
  Price price;
  std::list<std::unique_ptr<Order>>::iterator it;
};

struct PriceLevel {
  std::list<std::unique_ptr<Order>> orders;
  Quantity total_quantity = 0;
};

struct OrderBookLadder::Impl {
  Price min_price;
  Price max_price;
  size_t levels;

  struct Level {
    PriceLevel pl;
  };
  std::vector<Level> bid_levels;
  std::vector<Level> ask_levels;
  std::unordered_map<uint32_t, OrderLocator> order_map;

  Impl(Price min_p, Price max_p)
      : min_price(min_p), max_price(max_p),
        levels(static_cast<size_t>(max_price - min_price + 1)),
        bid_levels(levels), ask_levels(levels) {}

  inline size_t price_to_bid_index(Price p) const {
    if (p < min_price || p > max_price)
      return levels;
    return static_cast<size_t>(max_price - p);
  }
  inline size_t price_to_ask_index(Price p) const {
    if (p < min_price || p > max_price)
      return levels;
    return static_cast<size_t>(p - min_price);
  }

  bool can_fill_fok_ladder(Order *incoming, bool is_buy) {
    Quantity need = incoming->remaining_quantity;
    if (is_buy) {
      for (Price p = min_price; p <= max_price && need > 0; ++p) {
        size_t idx = price_to_ask_index(p);
        if (idx >= levels)
          break;
        if (incoming->type != OrderType::Market && p > incoming->price)
          break;
        auto &pl = ask_levels[idx].pl;
        if (pl.total_quantity >= need)
          return true;
        need -= pl.total_quantity;
      }
    } else {
      for (Price p = max_price; p >= min_price && need > 0; --p) {
        size_t idx = price_to_bid_index(p);
        if (idx >= levels)
          break;
        if (incoming->type != OrderType::Market && p < incoming->price)
          break;
        auto &pl = bid_levels[idx].pl;
        if (pl.total_quantity >= need)
          return true;
        need -= pl.total_quantity;
        if (p == min_price)
          break;
      }
    }
    return need == 0;
  }

  void match_limit_or_market_ladder(std::unique_ptr<Order> incoming,
                                    bool is_buy,
                                    std::vector<TradeEvent> &trades,
                                    bool ignore_price = false) {
    if (is_buy) {
      for (Price p = min_price;
           incoming->remaining_quantity > 0 && p <= max_price;) {
        if (!ignore_price && incoming->type != OrderType::Market &&
            p > incoming->price)
          break;
        size_t idx = price_to_ask_index(p);
        if (idx >= levels)
          break;
        auto &pl = ask_levels[idx].pl;
        if (pl.orders.empty()) {
          ++p;
          continue;
        }
        auto resting_it = pl.orders.begin();
        Order *resting = resting_it->get();
        Quantity trade_qty =
            std::min(incoming->remaining_quantity, resting->remaining_quantity);
        incoming->remaining_quantity -= trade_qty;
        resting->remaining_quantity -= trade_qty;
        pl.total_quantity -= trade_qty;

        TradeEvent te;
        te.buy_order_id = incoming->id;
        te.sell_order_id = resting->id;
        te.price = resting->price;
        te.quantity = trade_qty;
        te.timestamp = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count());
        trades.push_back(te);

        if (resting->remaining_quantity == 0) {
          order_map.erase(resting->id);
          pl.orders.erase(resting_it);
        }
        if (incoming->type == OrderType::IOC &&
            incoming->remaining_quantity > 0) {
          incoming->remaining_quantity = 0;
          break;
        }
      }

      if (incoming->remaining_quantity > 0 &&
          (incoming->type == OrderType::Limit ||
           incoming->type == OrderType::GTC)) {
        size_t idx = price_to_bid_index(incoming->price);
        if (idx < levels) {
          auto &pl = bid_levels[idx].pl;
          pl.orders.emplace_back(std::move(incoming));
          pl.total_quantity += pl.orders.back()->remaining_quantity;
          auto order_it = std::prev(pl.orders.end());
          order_map[order_it->get()->id] = OrderLocator{
              order_it->get()->side, order_it->get()->price, order_it};
        }
      }
    } else {
      for (Price p = max_price; incoming->remaining_quantity > 0;) {
        if (!ignore_price && incoming->type != OrderType::Market &&
            p < incoming->price)
          break;
        size_t idx = price_to_bid_index(p);
        if (idx >= levels)
          break;
        auto &pl = bid_levels[idx].pl;
        if (pl.orders.empty()) {
          if (p == min_price)
            break;
          --p;
          continue;
        }
        auto resting_it = pl.orders.begin();
        Order *resting = resting_it->get();
        Quantity trade_qty =
            std::min(incoming->remaining_quantity, resting->remaining_quantity);
        incoming->remaining_quantity -= trade_qty;
        resting->remaining_quantity -= trade_qty;
        pl.total_quantity -= trade_qty;

        TradeEvent te;
        te.buy_order_id = resting->id;
        te.sell_order_id = incoming->id;
        te.price = resting->price;
        te.quantity = trade_qty;
        te.timestamp = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::chrono::steady_clock::now().time_since_epoch())
                .count());
        trades.push_back(te);

        if (resting->remaining_quantity == 0) {
          order_map.erase(resting->id);
          pl.orders.erase(resting_it);
        }
        if (incoming->type == OrderType::IOC &&
            incoming->remaining_quantity > 0) {
          incoming->remaining_quantity = 0;
          break;
        }
        if (p == min_price)
          break;
        --p;
      }

      if (incoming->remaining_quantity > 0 &&
          (incoming->type == OrderType::Limit ||
           incoming->type == OrderType::GTC)) {
        size_t idx = price_to_ask_index(incoming->price);
        if (idx < levels) {
          auto &pl = ask_levels[idx].pl;
          pl.orders.emplace_back(std::move(incoming));
          pl.total_quantity += pl.orders.back()->remaining_quantity;
          auto order_it = std::prev(pl.orders.end());
          order_map[order_it->get()->id] = OrderLocator{
              order_it->get()->side, order_it->get()->price, order_it};
        }
      }
    }
  }

  void compute_best(BestBidAsk &bba) {
    bool found = false;
    for (Price p = max_price; p >= min_price; --p) {
      size_t idx = price_to_bid_index(p);
      if (idx >= levels)
        continue;
      auto &pl = bid_levels[idx].pl;
      if (!pl.orders.empty()) {
        bba.bid_price = p;
        bba.bid_size = pl.total_quantity;
        found = true;
        break;
      }
      if (p == min_price)
        break;
    }
    if (!found) {
      bba.bid_price = 0;
      bba.bid_size = 0;
    }

    found = false;
    for (Price p = min_price; p <= max_price; ++p) {
      size_t idx = price_to_ask_index(p);
      if (idx >= levels)
        continue;
      auto &pl = ask_levels[idx].pl;
      if (!pl.orders.empty()) {
        bba.ask_price = p;
        bba.ask_size = pl.total_quantity;
        found = true;
        break;
      }
    }
    if (!found) {
      bba.ask_price = 0;
      bba.ask_size = 0;
    }

    bba.timestamp = static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            std::chrono::steady_clock::now().time_since_epoch())
            .count());
  }

  void process_order(std::unique_ptr<Order> incoming, BestBidAsk &out_snapshot,
                     std::vector<TradeEvent> &trades) {
    bool is_buy = (incoming->side == Side::BUY);

    if (incoming->type == OrderType::FOK) {
      bool can_fill = is_buy ? can_fill_fok_ladder(incoming.get(), true)
                             : can_fill_fok_ladder(incoming.get(), false);
      if (!can_fill) {
        compute_best(out_snapshot);
        return;
      }
    }

    if (incoming->type == OrderType::Market) {
      match_limit_or_market_ladder(std::move(incoming), is_buy, trades, true);
    } else {
      match_limit_or_market_ladder(std::move(incoming), is_buy, trades);
    }

    compute_best(out_snapshot);
  }

  bool cancel_order(uint32_t id, BestBidAsk &out_snapshot) {
    auto it = order_map.find(id);
    if (it == order_map.end())
      return false;
    OrderLocator loc = it->second;
    Price price = loc.price;
    Side side = loc.side;
    if (side == Side::BUY) {
      size_t idx = price_to_bid_index(price);
      if (idx < levels) {
        auto &pl = bid_levels[idx].pl;
        Quantity rem = loc.it->get()->remaining_quantity;
        pl.total_quantity -= rem;
        pl.orders.erase(loc.it);
      }
    } else {
      size_t idx = price_to_ask_index(price);
      if (idx < levels) {
        auto &pl = ask_levels[idx].pl;
        Quantity rem = loc.it->get()->remaining_quantity;
        pl.total_quantity -= rem;
        pl.orders.erase(loc.it);
      }
    }
    order_map.erase(it);
    compute_best(out_snapshot);
    return true;
  }

  bool amend_order(uint32_t id, std::optional<Price> new_price,
                   std::optional<Quantity> new_qty, BestBidAsk &out_snapshot) {
    auto it = order_map.find(id);
    if (it == order_map.end())
      return false;
    OrderLocator loc = it->second;
    Order *o = loc.it->get();
    Side side = loc.side;
    Quantity target_qty = new_qty.value_or(o->remaining_quantity);
    Price target_price = new_price.value_or(o->price);
    uint64_t ts = o->timestamp;
    cancel_order(id, out_snapshot);
    Order amended(id, OrderType::Limit, side, target_price, target_qty, ts);
    amended.remaining_quantity = target_qty;
    std::vector<TradeEvent> dummy;
    process_order(std::make_unique<Order>(amended), out_snapshot, dummy);
    return true;
  }
};

OrderBookLadder::OrderBookLadder(Price min_p, Price max_p)
    : impl_(std::make_unique<Impl>(min_p, max_p)) {}

OrderBookLadder::~OrderBookLadder() = default;

void OrderBookLadder::process_order(std::unique_ptr<Order> incoming,
                                    BestBidAsk &out_snapshot,
                                    std::vector<TradeEvent> &trades) {
  impl_->process_order(std::move(incoming), out_snapshot, trades);
}

bool OrderBookLadder::cancel_order(uint32_t id, BestBidAsk &out_snapshot) {
  return impl_->cancel_order(id, out_snapshot);
}

bool OrderBookLadder::amend_order(uint32_t id, std::optional<Price> new_price,
                                  std::optional<Quantity> new_qty,
                                  BestBidAsk &out_snapshot) {
  return impl_->amend_order(id, new_price, new_qty, out_snapshot);
}
