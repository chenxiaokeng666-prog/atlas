#include <cmath>

#include <gtest/gtest.h>

#include "atlas/compute.hpp"
#include "atlas/core/error.hpp"

using namespace atlas;
using namespace atlas::compute;
using runtime::ThreadPool;

TEST(VectorOps, KnownValues) {
  const Vector x{1, 2, 3}, y{4, 5, 6};
  EXPECT_DOUBLE_EQ(dot(seq, x, y), 32.0);
  EXPECT_DOUBLE_EQ(norm1(seq, Vector{-3, 4, -5}), 12.0);
  EXPECT_DOUBLE_EQ(norm2(seq, Vector{3, 4}), 5.0);
  EXPECT_DOUBLE_EQ(norm_inf(seq, Vector{-7, 2}), 7.0);
  EXPECT_DOUBLE_EQ(sum(seq, x), 6.0);
  Vector z = y;
  axpy(seq, 2.0, x, z);
  EXPECT_EQ(z, (Vector{6, 9, 12}));
  xpby(seq, x, 0.5, z);  // z = x + 0.5 z
  EXPECT_EQ(z, (Vector{4, 6.5, 9}));
  scale(seq, 2.0, z);
  EXPECT_EQ(z, (Vector{8, 13, 18}));
  fill(seq, z, 1.5);
  EXPECT_EQ(z, (Vector{1.5, 1.5, 1.5}));
  copy(seq, x, z);
  EXPECT_EQ(z, x);
}

TEST(VectorOps, DimensionMismatchThrows) {
  const Vector a(3), b(4);
  try {
    (void)dot(seq, a, b);
    FAIL();
  } catch (const AtlasError& e) {
    EXPECT_EQ(e.code(), ErrorCode::dimension_mismatch);
  }
}

TEST(VectorOps, ParallelMatchesSequentialBitwise) {
  ThreadPool pool({.num_threads = 4});
  const ExecutionPolicy par(pool);
  const Vector x = random_vector(123457, 1), y = random_vector(123457, 2);
  EXPECT_EQ(dot(par, x, y), dot(seq, x, y));
  EXPECT_EQ(norm2(par, x), norm2(seq, x));
  EXPECT_DOUBLE_EQ(dot(seq, Vector{}, Vector{}), 0.0);
}

TEST(Matrix, ConstructionAndAccess) {
  const Matrix m = Matrix::from_rows({{1, 2, 3}, {4, 5, 6}});
  EXPECT_EQ(m.rows(), 2u);
  EXPECT_EQ(m.cols(), 3u);
  EXPECT_DOUBLE_EQ(m(1, 2), 6.0);
  EXPECT_THROW((void)m.at(2, 0), AtlasError);
  EXPECT_THROW(Matrix::from_rows({{1, 2}, {3}}), AtlasError);
  EXPECT_EQ(transpose(transpose(m)), m);
  EXPECT_DOUBLE_EQ(Matrix::identity(3)(1, 1), 1.0);
}

TEST(Gemv, MatchesHandComputation) {
  const Matrix a = Matrix::from_rows({{1, 2}, {3, 4}, {5, 6}});
  const Vector x{1, -1};
  Vector y{1, 1, 1};
  gemv(seq, a, x, y, 2.0, 1.0);  // y = 2 A x + y
  EXPECT_EQ(y, (Vector{-1, -1, -1}));
}

TEST(Gemm, MatchesReferenceForOddShapes) {
  ThreadPool pool({.num_threads = 4});
  for (auto [m, k, n] :
       {std::tuple{1u, 1u, 1u}, {7u, 13u, 5u}, {65u, 300u, 33u}, {128u, 64u, 270u}}) {
    const Matrix a = random_dense(m, k, 11), b = random_dense(k, n, 12);
    Matrix c(m, n, 0.5), ref(m, n, 0.5);
    gemm(ExecutionPolicy(pool), a, b, c, 1.5, -2.0);
    gemm_reference(a, b, ref, 1.5, -2.0);
    EXPECT_LT(max_abs_diff(c, ref), 1e-12 * static_cast<double>(k)) << m << "x" << k << "x" << n;
  }
}

TEST(Gemm, RejectsBadShapesAndAliasing) {
  Matrix a(2, 3), b(4, 2), c(2, 2);
  EXPECT_THROW(gemm(seq, a, b, c), AtlasError);
  Matrix sq(2, 2);
  EXPECT_THROW(gemm(seq, sq, sq, sq), AtlasError);
}

TEST(SolveDense, SolvesKnownSystem) {
  // 2x + y = 3, x + 3y = 5  ->  x = 0.8, y = 1.4
  const auto x = solve_dense(Matrix::from_rows({{2, 1}, {1, 3}}), std::vector<double>{3, 5});
  EXPECT_NEAR(x[0], 0.8, 1e-14);
  EXPECT_NEAR(x[1], 1.4, 1e-14);
}

TEST(SolveDense, NeedsPivotingAndDetectsSingular) {
  const auto x = solve_dense(Matrix::from_rows({{0, 1}, {1, 0}}), std::vector<double>{2, 3});
  EXPECT_DOUBLE_EQ(x[0], 3.0);
  EXPECT_DOUBLE_EQ(x[1], 2.0);
  EXPECT_THROW((void)solve_dense(Matrix::from_rows({{1, 2}, {2, 4}}), std::vector<double>{1, 2}),
               AtlasError);
}

TEST(VectorOps, Norm1MatchesSerialAndEmpty) {
  EXPECT_DOUBLE_EQ(norm1(seq, Vector{}), 0.0);

  const Vector x = random_vector(20000, 42);
  double serial = 0.0;
  for (double v : x) {
    serial += std::abs(v);
  }
  EXPECT_NEAR(norm1(seq, x), serial, 1e-11 * serial);
}

TEST(VectorOps, Norm1BitwiseIdenticalAcrossThreadCounts) {
  const Vector x = random_vector(123457, 7);
  const double baseline = norm1(seq, x);
  for (std::size_t threads : {1u, 2u, 3u, 4u}) {
    ThreadPool pool({.num_threads = threads});
    const ExecutionPolicy par(pool);
    EXPECT_EQ(norm1(par, x), baseline) << "threads=" << threads;
    EXPECT_DOUBLE_EQ(norm1(par, Vector{}), 0.0) << "threads=" << threads;
  }
}
