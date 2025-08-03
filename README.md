order matching engine

in-memory order matching engine in c++ using a fixed-price-range ladder.
limit, market, ioc, and fok orders with cancel/amend semantics and seqlock-protected top-of-book snapshots.

```sh
mkdir -p build
cd build
cmake ..
cmake --build . --parallel
