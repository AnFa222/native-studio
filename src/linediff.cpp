#include "linediff.h"

#include <algorithm>

namespace LineDiff {

namespace {
constexpr qint64 kMaxCells = 3'000'000;   // beyond this the changed middle is treated as one modified block
}

Result compute(const QStringList &base, const QStringList &current)
{
    Result result;
    const int n = static_cast<int>(current.size());
    const int m = static_cast<int>(base.size());
    result.states.fill(LineState::Unchanged, n);
    result.baseLine.fill(-1, n);

    int prefix = 0;
    while (prefix < n && prefix < m && current.at(prefix) == base.at(prefix)) {
        result.baseLine[prefix] = prefix;
        ++prefix;
    }
    int suffix = 0;
    while (suffix < n - prefix && suffix < m - prefix
           && current.at(n - 1 - suffix) == base.at(m - 1 - suffix)) {
        result.baseLine[n - 1 - suffix] = m - 1 - suffix;
        ++suffix;
    }
    const int cn = n - prefix - suffix;   // changed middle of the current text
    const int bm = m - prefix - suffix;   // changed middle of the committed text
    if (cn == 0 && bm == 0) return result;
    if (cn == 0) { result.deletedBefore.insert(prefix); return result; }
    if (bm == 0) {
        for (int i = 0; i < cn; ++i) result.states[prefix + i] = LineState::Added;
        return result;
    }

    // Hunk marking: `removed` committed lines replaced by `added` current lines starting at `at`.
    const auto markHunk = [&result](int at, int removed, int added) {
        const int modified = std::min(removed, added);
        for (int i = 0; i < added; ++i)
            result.states[at + i] = i < modified ? LineState::Modified : LineState::Added;
        if (removed > added) result.deletedBefore.insert(at + added);
    };

    if (static_cast<qint64>(cn) * bm > kMaxCells) {
        markHunk(prefix, bm, cn);
        return result;
    }

    // Longest common subsequence of the middles.
    const int width = cn + 1;
    QVector<int> table((bm + 1) * width, 0);
    for (int i = bm - 1; i >= 0; --i)
        for (int j = cn - 1; j >= 0; --j)
            table[i * width + j] = base.at(prefix + i) == current.at(prefix + j)
                ? table[(i + 1) * width + j + 1] + 1
                : std::max(table[(i + 1) * width + j], table[i * width + j + 1]);

    int i = 0;
    int j = 0;
    while (i < bm || j < cn) {
        if (i < bm && j < cn && base.at(prefix + i) == current.at(prefix + j)) {
            result.baseLine[prefix + j] = prefix + i;
            ++i; ++j;
            continue;
        }
        const int startI = i;
        const int startJ = j;
        while ((i < bm || j < cn) && !(i < bm && j < cn && base.at(prefix + i) == current.at(prefix + j))) {
            if (j >= cn) ++i;
            else if (i >= bm) ++j;
            else if (table[(i + 1) * width + j] >= table[i * width + j + 1]) ++i;
            else ++j;
        }
        markHunk(prefix + startJ, i - startI, j - startJ);
    }
    return result;
}

} // namespace LineDiff
