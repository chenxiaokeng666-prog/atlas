#include "atlas/compute/vector_ops.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

#include "atlas/core/error.hpp"

namespace atlas::compute {
namespace {

void check_same_size(std::size_t a, std::size_t b, const char* what) {
  require(a == b, ErrorCode::dimension_mismatch,
          std::string(what) + ": vector lengths differ (" + std::to_string(a) + " vs " +
              std::to_string(b) + ")");
}

}  // namespace

double dot(const ExecutionPolicy& policy, std::span<const double> x, std::span<const double> y) {
  check_same_size(x.size(), y.size(), "dot");
  return runtime::parallel_reduce(
      with_min_grain(policy, min_elementwise_grain), 0, x.size(), 0.0,
      [&](std::size_t b, std::size_t e, double acc) {
        for (std::size_t i = b; i < e; ++i) {
          acc += x[i] * y[i];
        }
        return acc;
      },
      std::plus<>{});
}

double norm1(const ExecutionPolicy& policy, std::span<const double> x) {
  return runtime::parallel_reduce(
      with_min_grain(policy, min_elementwise_grain), 0, x.size(), 0.0,
      [&](std::size_t b, std::size_t e, double acc) {
        for (std::size_t i = b; i < e; ++i) {
          acc += std::abs(x[i]);
        }
        return acc;
      },
      std::plus<>{});
}

double norm2(const ExecutionPolicy& policy, std::span<const double> x) {
  return std::sqrt(dot(policy, x, x));
}

double norm_inf(const ExecutionPolicy& policy, std::span<const double> x) {
  return runtime::parallel_reduce(
      with_min_grain(policy, min_elementwise_grain), 0, x.size(), 0.0,
      [&](std::size_t b, std::size_t e, double acc) {
        for (std::size_t i = b; i < e; ++i) {
          acc = std::max(acc, std::abs(x[i]));
        }
        return acc;
      },
      [](double a, double b) { return std::max(a, b); });
}

double sum(const ExecutionPolicy& policy, std::span<const double> x) {
  return runtime::parallel_reduce(
      with_min_grain(policy, min_elementwise_grain), 0, x.size(), 0.0,
      [&](std::size_t b, std::size_t e, double acc) {
        for (std::size_t i = b; i < e; ++i) {
          acc += x[i];
        }
        return acc;
      },
      std::plus<>{});
}

void axpy(const ExecutionPolicy& policy, double a, std::span<const double> x, std::span<double> y) {
  check_same_size(x.size(), y.size(), "axpy");
  runtime::parallel_for_range(with_min_grain(policy, min_elementwise_grain), 0, x.size(),
                              [&](std::size_t b, std::size_t e) {
                                for (std::size_t i = b; i < e; ++i) {
                                  y[i] += a * x[i];
                                }
                              });
}

void xpby(const ExecutionPolicy& policy, std::span<const double> x, double b, std::span<double> y) {
  check_same_size(x.size(), y.size(), "xpby");
  runtime::parallel_for_range(with_min_grain(policy, min_elementwise_grain), 0, x.size(),
                              [&](std::size_t lo, std::size_t hi) {
                                for (std::size_t i = lo; i < hi; ++i) {
                                  y[i] = x[i] + b * y[i];
                                }
                              });
}

void scale(const ExecutionPolicy& policy, double a, std::span<double> x) {
  runtime::parallel_for_range(with_min_grain(policy, min_elementwise_grain), 0, x.size(),
                              [&](std::size_t b, std::size_t e) {
                                for (std::size_t i = b; i < e; ++i) {
                                  x[i] *= a;
                                }
                              });
}

void fill(const ExecutionPolicy& policy, std::span<double> x, double value) {
  runtime::parallel_for_range(with_min_grain(policy, min_elementwise_grain), 0, x.size(),
                              [&](std::size_t b, std::size_t e) {
                                std::fill(x.begin() + static_cast<std::ptrdiff_t>(b),
                                          x.begin() + static_cast<std::ptrdiff_t>(e), value);
                              });
}

void copy(const ExecutionPolicy& policy, std::span<const double> x, std::span<double> y) {
  check_same_size(x.size(), y.size(), "copy");
  runtime::parallel_for_range(with_min_grain(policy, min_elementwise_grain), 0, x.size(),
                              [&](std::size_t b, std::size_t e) {
                                std::copy(x.begin() + static_cast<std::ptrdiff_t>(b),
                                          x.begin() + static_cast<std::ptrdiff_t>(e),
                                          y.begin() + static_cast<std::ptrdiff_t>(b));
                              });
}

}  // namespace atlas::compute
