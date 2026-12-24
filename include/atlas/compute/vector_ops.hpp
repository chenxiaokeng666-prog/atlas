#pragma once

/// @file vector_ops.hpp
/// Level-1 dense vector operations on double precision data.
///
/// All functions take an ExecutionPolicy as the first argument (sequential
/// by default) and throw AtlasError(dimension_mismatch) when vector lengths
/// disagree. Reductions (dot, norm2, sum) use runtime::parallel_reduce and
/// are therefore bitwise reproducible across thread counts.

#include <span>

#include "atlas/memory/aligned.hpp"
#include "atlas/runtime/parallel.hpp"

namespace atlas::compute {

using runtime::ExecutionPolicy;
using runtime::seq;

/// Minimum elements per task for memory-bound level-1 kernels. Below this,
/// task overhead exceeds the work (docs/performance/audit.md, finding P-3).
inline constexpr std::size_t min_elementwise_grain = 4096;

/// Returns `policy` with grain raised to `min_grain` when the caller left
/// the grain automatic (0). Partitioning remains independent of the
/// number of threads.
[[nodiscard]] inline ExecutionPolicy with_min_grain(const ExecutionPolicy& policy,
                                                    std::size_t min_grain) {
  return policy.options().grain == 0 ? policy.with_grain(min_grain) : policy;
}

/// Cache-line aligned vector of doubles.
using Vector = memory::aligned_vector<double>;

/// Returns sum_i x[i] * y[i].                       O(n)
[[nodiscard]] double dot(const ExecutionPolicy& policy, std::span<const double> x,
                         std::span<const double> y);
/// L1 norm, sum_i |x[i]|.                           O(n)
[[nodiscard]] double norm1(const ExecutionPolicy& policy, std::span<const double> x);
/// Euclidean norm, computed as sqrt(dot(x, x)).     O(n)
[[nodiscard]] double norm2(const ExecutionPolicy& policy, std::span<const double> x);
/// max_i |x[i]|                                     O(n)
[[nodiscard]] double norm_inf(const ExecutionPolicy& policy, std::span<const double> x);
/// sum_i x[i]                                       O(n)
[[nodiscard]] double sum(const ExecutionPolicy& policy, std::span<const double> x);

/// y = a*x + y                                      O(n)
void axpy(const ExecutionPolicy& policy, double a, std::span<const double> x, std::span<double> y);
/// y = x + b*y                                      O(n)
void xpby(const ExecutionPolicy& policy, std::span<const double> x, double b, std::span<double> y);
/// x = a*x                                          O(n)
void scale(const ExecutionPolicy& policy, double a, std::span<double> x);
/// x[i] = value                                     O(n)
void fill(const ExecutionPolicy& policy, std::span<double> x, double value);
/// y = x                                            O(n)
void copy(const ExecutionPolicy& policy, std::span<const double> x, std::span<double> y);

}  // namespace atlas::compute
