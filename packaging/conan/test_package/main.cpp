#include "atlas/atlas.hpp"

int main() {
  atlas::runtime::ThreadPool pool({.num_threads = 2});
  return pool.submit([] { return 42; }).get() == 42 ? 0 : 1;
}
