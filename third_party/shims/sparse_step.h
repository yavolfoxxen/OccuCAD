// SPDX-License-Identifier: LGPL-2.1-or-later
// One step of the pull in System::solve (GCS.cpp), for a large sketch. Our own code.
// It gives the same step as qp_eq(): the minimum of 0.5 x^T B x + g^T x with A x + c = 0. qp_eq() makes a dense QR decomposition of A.
// In a sketch, each row of A has only some values that are not zero. Thus a sparse Cholesky decomposition of A A^T is much quicker.
// B starts as the identity matrix, and each step adds two vectors to it. Thus this class keeps only these vectors.
#pragma once
#include <Eigen/Dense>
#include <Eigen/Sparse>
#include <Eigen/SparseCholesky>
#include <cmath>
namespace GCS {
class SparseStep {
    using Vector = Eigen::VectorXd; using Matrix = Eigen::MatrixXd; using Sparse = Eigen::SparseMatrix<double>;
    Sparse A, At; Eigen::SimplicialLDLT<Sparse> normal;
    Vector scale;                                        // A has rows with the length 1. This is 1 / the initial length.
    Matrix U; Vector s; Eigen::Index n = 0, used = 0;   // B = I + U diag(s) U^T, with the first "used" columns. s is 1 or -1.
    Matrix toRows(const Matrix& v) const { return At * normal.solve(A * v); }   // The part of v in the space of the rows of A
public:
    explicit SparseStep(Eigen::Index size): n(size) {}
    Vector timesB(const Vector& v) const {
        if (!used) return v;
        return v + U.leftCols(used) * (U.leftCols(used).transpose() * v).cwiseProduct(s.head(used));
    }
    Matrix dense() const {
        Matrix b = Matrix::Identity(n, n);
        for (Eigen::Index i = 0; i < used; ++i) b.noalias() += U.col(i) * U.col(i).transpose() * s[i];
        return b;
    }
    // The BFGS change of B
    void change(const Vector& y, const Vector& h) {
        const double a = y.dot(h); const Vector b = timesB(h); const double c = h.dot(b);
        if (a == 0 || c == 0) return;
        if (used + 2 > U.cols()) { U.conservativeResize(n, used + 16); s.conservativeResize(used + 16); }
        auto add = [&](const Vector& v, double size) { U.col(used) = v / std::sqrt(std::fabs(size)); s[used++] = size > 0 ? 1 : -1; };
        add(y, a); add(b, -c);
    }
    // False: the rows of A are almost dependent. Then qp_eq() must do the work, because A A^T squares the condition number.
    bool set(const Matrix& a) {
        A = a.sparseView(); scale = a.rowwise().norm(); if (!scale.size() || !(scale.minCoeff() > 0)) return false;
        scale = scale.cwiseInverse(); A = scale.asDiagonal() * A;   // Lengths and angles have different units. Without this, the rows seem dependent.
        At = A.transpose(); normal.compute(Sparse(A * At));
        if (normal.info() != Eigen::Success) return false;
        const Vector d = normal.vectorD(); return d.size() > 0 && d.minCoeff() > 1e-6 * d.maxCoeff();
    }
    Vector least(const Vector& c) const { return At * normal.solve(scale.cwiseProduct(c)); }   // The smallest x with A x = c
    Vector multipliers(const Vector& v) const { return scale.cwiseProduct(normal.solve(A * v)); }
    bool step(const Vector& g, const Vector& c, Vector& x) const {
        x = toRows(g) - g - least(c);
        if (used) {   // Woodbury: the effect of the vectors in U
            const auto u = U.leftCols(used); const Matrix p = u - toRows(u); Matrix k = u.transpose() * p; k.diagonal() += s.head(used);
            x -= p * k.fullPivLu().solve(u.transpose() * x);
        }
        x -= At * normal.solve(A * x + scale.cwiseProduct(c));   // Removes the rounding error.
        return x.allFinite();
    }
};
}
