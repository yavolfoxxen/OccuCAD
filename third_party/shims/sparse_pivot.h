// SPDX-License-Identifier: LGPL-2.1-or-later
// The matrix decompositions with full pivoting for GCS.cpp. Our own code. The steps are the same as in Eigen: the same pivots, the same result.
// Most values in the matrix of a sketch are zero. Eigen examines and changes all values in each step. These functions examine and change
// only the columns that the step changes. After a change, they search the largest value only in that column.
#pragma once
#include <Eigen/LU>
#include <Eigen/QR>
#include <vector>
namespace GCS {
class Pivots {
    using Matrix = Eigen::MatrixXd; using Index = Eigen::Index;
    Matrix& m; std::vector<double> best; std::vector<Index> row;
public:
    std::vector<Index> rows;   // The rows below the diagonal that are not zero in the column of the pivot
    explicit Pivots(Matrix& matrix): m(matrix), best((size_t)m.cols()), row((size_t)m.cols()) { for (Index j = 0; j < m.cols(); ++j) search(0, j); }
    // The largest value of column j from row k. If some are equal, the first one, as in Eigen.
    void search(Index k, Index j) {
        const double* p = m.col(j).data(); const Index n = m.rows(); double b = 0; Index r = k;
        if (k < n) { b = m.col(j).tail(n - k).cwiseAbs().maxCoeff(); while (r + 1 < n && std::fabs(p[r]) != b) ++r; }
        best[(size_t)j] = b; row[(size_t)j] = r;
    }
    double find(Index k, Index& r, Index& c) const {
        c = k; for (Index j = k + 1; j < m.cols(); ++j) if (best[(size_t)j] > best[(size_t)c]) c = j;
        r = row[(size_t)c]; return best[(size_t)c];
    }
    // Moves the pivot to (k, k). "all": also the values before column k in the rows.
    void move(Index k, Index r, Index c, bool all) {
        if (r != k) for (Index j = all ? 0 : k; j < m.cols(); ++j) std::swap(m.coeffRef(k, j), m.coeffRef(r, j));
        if (c != k) { m.col(k).swap(m.col(c)); std::swap(best[(size_t)k], best[(size_t)c]); std::swap(row[(size_t)k], row[(size_t)c]); }
        rows.clear(); for (Index i = k + 1; i < m.rows(); ++i) if (m.coeff(i, k) != 0) rows.push_back(i);
    }
    // After the step: true if the largest value of column j is not known now. Row k is complete, and row r has the values that were in row k.
    bool changed(Index k, Index r, Index j) const { return m.coeff(k, j) != 0 || m.coeff(r, j) != 0 || row[(size_t)j] == k; }
    bool dense(Index k) const { return rows.size() * 2 > size_t(m.rows() - k); }
};
class QuickLU: public Eigen::FullPivLU<Eigen::MatrixXd> {
public:
    explicit QuickLU(const Eigen::MatrixXd& matrix) {
        m_lu = matrix; const Eigen::Index rows = m_lu.rows(), cols = m_lu.cols(), size = m_lu.diagonalSize(); auto& m = m_lu;
        m_l1_norm = m.cwiseAbs().colwise().sum().maxCoeff(); m_rowsTranspositions.resize(rows); m_colsTranspositions.resize(cols);
        m_nonzero_pivots = size; m_maxpivot = 0; int odd = 0; Pivots p(m);
        for (Eigen::Index k = 0; k < size; ++k) {
            Eigen::Index r, c; const double b = p.find(k, r, c);
            if (b == 0) { m_nonzero_pivots = k; for (Eigen::Index i = k; i < size; ++i) { m_rowsTranspositions[i] = (int)i; m_colsTranspositions[i] = (int)i; } break; }
            m_maxpivot = std::max(m_maxpivot, b); m_rowsTranspositions[k] = (int)r; m_colsTranspositions[k] = (int)c; odd += (r != k) + (c != k);
            p.move(k, r, c, true);
            const double pivot = m(k, k); for (auto i : p.rows) m(i, k) /= pivot;
            const bool dense = p.dense(k);
            for (Eigen::Index j = k + 1; j < cols; ++j) {
                const double f = m(k, j); const bool search = p.changed(k, r, j);
                if (f != 0) { if (dense) m.col(j).tail(rows - k - 1) -= f * m.col(k).tail(rows - k - 1); else for (auto i : p.rows) m(i, j) -= f * m(i, k); }
                if (search) p.search(k + 1, j);
            }
        }
        m_p.setIdentity(rows); for (Eigen::Index k = size - 1; k >= 0; --k) m_p.applyTranspositionOnTheRight(k, m_rowsTranspositions[k]);
        m_q.setIdentity(cols); for (Eigen::Index k = 0; k < size; ++k) m_q.applyTranspositionOnTheRight(k, m_colsTranspositions[k]);
        m_det_pq = odd % 2 ? -1 : 1; m_isInitialized = true;
    }
};
class QuickQR: public Eigen::FullPivHouseholderQR<Eigen::MatrixXd> {
public:
    explicit QuickQR(const Eigen::MatrixXd& matrix) {
        m_qr = matrix; const Eigen::Index rows = m_qr.rows(), cols = m_qr.cols(), size = std::min(rows, cols); auto& m = m_qr;
        m_hCoeffs.resize(size); m_temp.resize(cols); m_precision = Eigen::NumTraits<double>::epsilon() * double(size);
        m_rows_transpositions.resize(size); m_cols_transpositions.resize(size); m_nonzero_pivots = size; m_maxpivot = 0; double first = 0; int odd = 0; Pivots p(m);
        for (Eigen::Index k = 0; k < size; ++k) {
            Eigen::Index r, c; const double b = p.find(k, r, c); if (k == 0) first = b;
            if (b <= first * m_precision) { m_nonzero_pivots = k; for (Eigen::Index i = k; i < size; ++i) { m_rows_transpositions[i] = (int)i; m_cols_transpositions[i] = (int)i; m_hCoeffs[i] = 0; } break; }
            m_rows_transpositions[k] = (int)r; m_cols_transpositions[k] = (int)c; odd += (r != k) + (c != k);
            p.move(k, r, c, false);
            double beta; m.col(k).tail(rows - k).makeHouseholderInPlace(m_hCoeffs[k], beta); m(k, k) = beta; m_maxpivot = std::max(m_maxpivot, std::fabs(beta));
            const double tau = m_hCoeffs[k]; const bool dense = p.dense(k); const auto v = m.col(k).tail(rows - k - 1);
            for (Eigen::Index j = k + 1; j < cols; ++j) {
                bool search = p.changed(k, r, j); double f = m(k, j);
                if (dense) f += v.dot(m.col(j).tail(rows - k - 1)); else for (auto i : p.rows) f += m(i, k) * m(i, j);
                f *= tau;
                if (f != 0) { m(k, j) -= f; if (dense) m.col(j).tail(rows - k - 1) -= f * v; else for (auto i : p.rows) m(i, j) -= f * m(i, k); search = true; }
                if (search) p.search(k + 1, j);
            }
        }
        m_cols_permutation.setIdentity(cols); for (Eigen::Index k = 0; k < size; ++k) m_cols_permutation.applyTranspositionOnTheRight(k, m_cols_transpositions[k]);
        m_det_pq = odd % 2 ? -1 : 1; m_isInitialized = true;
    }
};
}
