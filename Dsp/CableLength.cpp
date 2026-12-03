#include "CableLength.h"

#include "Fft.h"
#include "TimeDomain.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

// The slow part of the trace (cable loss rising with frequency, a filter
// skirt) is taken out with a cubic. A cubic can follow about a cycle and a
// half of ripple, which is why fewer than two ripples cannot be measured.
constexpr int kPolyTerms = 4;
constexpr int kMaxTerms = kPolyTerms + 2;

constexpr int    kMinPoints = 16;
constexpr double kMinRipples = 2.0;
constexpr int    kZeroPad = 16;
// The ripple must stand this far above the rest of the spectrum, and explain
// this share of what the cubic left over. Noise alone reaches about 3 and
// 0.02 on a 600-point sweep.
constexpr double kMinPeakToMedian = 5.0;
constexpr double kMinExplained = 0.1;
constexpr double kMinRippleDb = 0.01;
// With fewer ripples than this, a strongly bent trend is taken to be the
// ripple itself. Further up, what leaks from a bend is too small to matter.
constexpr double kFewRipples = 8.0;
constexpr double kMaxBendToRipple = 4.0;

// Least-squares fit of y by the columns of `basis`. Returns the sum of squared
// residuals, or a negative value if the columns are not independent.
double leastSquares(const std::vector<std::vector<double>>& basis, const std::vector<double>& y,
                    std::array<double, kMaxTerms>& coef)
{
    const size_t m = basis.size();
    const size_t n = y.size();
    std::array<std::array<double, kMaxTerms + 1>, kMaxTerms> a{};
    for (size_t r = 0; r < m; ++r) {
        for (size_t c = r; c < m; ++c) {
            double sum = 0.0;
            for (size_t i = 0; i < n; ++i)
                sum += basis[r][i] * basis[c][i];
            a[r][c] = a[c][r] = sum;
        }
        double sum = 0.0;
        for (size_t i = 0; i < n; ++i)
            sum += basis[r][i] * y[i];
        a[r][m] = sum;
    }

    // Gaussian elimination with partial pivoting.
    for (size_t col = 0; col < m; ++col) {
        size_t pivot = col;
        for (size_t r = col + 1; r < m; ++r)
            if (std::abs(a[r][col]) > std::abs(a[pivot][col]))
                pivot = r;
        if (std::abs(a[pivot][col]) < 1e-300)
            return -1.0;
        std::swap(a[col], a[pivot]);
        for (size_t r = col + 1; r < m; ++r) {
            const double k = a[r][col] / a[col][col];
            for (size_t c = col; c <= m; ++c)
                a[r][c] -= k * a[col][c];
        }
    }
    coef.fill(0.0);
    for (size_t r = m; r-- > 0;) {
        double v = a[r][m];
        for (size_t c = r + 1; c < m; ++c)
            v -= a[r][c] * coef[c];
        coef[r] = v / a[r][r];
    }

    double ss = 0.0;
    for (size_t i = 0; i < n; ++i) {
        double fit = 0.0;
        for (size_t r = 0; r < m; ++r)
            fit += coef[r] * basis[r][i];
        ss += (y[i] - fit) * (y[i] - fit);
    }
    return ss;
}

} // namespace

namespace CableLength {

Result estimate(const std::vector<double>& f, const std::vector<Cplx>& s,
                double fLow, double fHigh, double velocityFactor)
{
    Result r;
    if (f.size() != s.size() || f.size() < 3) {
        r.error = QStringLiteral("No data");
        return r;
    }
    if (!(fHigh > fLow)) {
        fLow = f.front();
        fHigh = f.back();
    }

    // The points inside the span.
    const auto first = std::lower_bound(f.begin(), f.end(), fLow);
    const auto last = std::upper_bound(f.begin(), f.end(), fHigh);
    const std::vector<double> x(first, last);
    const size_t offset = size_t(first - f.begin());
    const size_t n = x.size();

    double df = 0.0;
    if (n < 3 || !TimeDomain::isUniform(x, df)) {
        r.error = n < 3 ? QStringLiteral("The span holds too few points")
                        : QStringLiteral("Needs a linear frequency sweep");
        return r;
    }
    r.fLow = x.front();
    r.fHigh = x.back();
    const double span = r.fHigh - r.fLow;
    r.minDelay = kMinRipples / (2.0 * span);
    r.maxDelay = 1.0 / (4.0 * df);
    if (n < size_t(kMinPoints)) {
        r.error = QStringLiteral("The span holds too few points");
        return r;
    }

    // Power, and the polynomial columns on u = -1..1.
    std::vector<double> power(n);
    double level = 0.0;
    for (size_t i = 0; i < n; ++i) {
        power[i] = std::norm(s[offset + i]);
        level += power[i];
    }
    level /= double(n);
    if (!(level > 0.0) || !std::isfinite(level)) {
        r.error = QStringLiteral("No signal");
        return r;
    }

    std::vector<std::vector<double>> basis(kMaxTerms, std::vector<double>(n));
    for (size_t i = 0; i < n; ++i) {
        const double u = 2.0 * double(i) / double(n - 1) - 1.0;
        basis[0][i] = 1.0;
        basis[1][i] = u;
        basis[2][i] = u * u;
        basis[3][i] = u * u * u;
    }
    std::array<double, kMaxTerms> coef{};
    basis.resize(kPolyTerms);
    const double ssPoly = leastSquares(basis, power, coef);
    basis.resize(kMaxTerms, std::vector<double>(n));
    if (ssPoly < 0.0) {
        r.error = QStringLiteral("No signal");
        return r;
    }

    // Spectrum of what the cubic left, to find the ripple roughly.
    const size_t padded = Fft::nextPow2(n * size_t(kZeroPad));
    std::vector<Cplx> spec(padded);
    for (size_t i = 0; i < n; ++i) {
        const double u = basis[1][i];
        const double slow = coef[0] + u * (coef[1] + u * (coef[2] + u * coef[3]));
        const double hann = 0.5 - 0.5 * std::cos(2.0 * M_PI * (double(i) + 0.5) / double(n));
        spec[i] = (power[i] - slow) * hann;
    }
    Fft::transform(spec, false);

    // Bin k is k * n / padded ripples across the span.
    const size_t kMin = size_t(std::ceil(kMinRipples * double(padded) / double(n)));
    const size_t kMax = padded / 2 - 1;
    std::vector<double> mag(kMax + 2);
    for (size_t k = 0; k < mag.size(); ++k)
        mag[k] = std::abs(spec[k]);

    size_t peak = 0;
    for (size_t k = kMin; k <= kMax; ++k)
        if (mag[k] >= mag[k - 1] && mag[k] > mag[k + 1] && (peak == 0 || mag[k] > mag[peak]))
            peak = k;
    const double below = *std::max_element(mag.begin() + 1, mag.begin() + std::ptrdiff_t(kMin));
    const QString noRipple = (peak == 0 || below > mag[peak])
        ? QStringLiteral("Fewer than two ripples in the span: widen the span")
        : QStringLiteral("No clear ripple found");
    if (peak == 0) {
        r.error = noRipple;
        return r;
    }

    std::vector<double> band(mag.begin() + std::ptrdiff_t(kMin), mag.begin() + std::ptrdiff_t(kMax) + 1);
    std::nth_element(band.begin(), band.begin() + std::ptrdiff_t(band.size() / 2), band.end());
    const double median = band[band.size() / 2];
    if (mag[peak] < kMinPeakToMedian * median) {
        r.error = noRipple;
        return r;
    }

    // Refine by fitting cubic + sinusoid directly. The spectrum's peak is
    // pulled about by the window and by the ripple's own mirror image when
    // there are only a few cycles; the fit is not. `t2` is the ripple's rate
    // in cycles per hertz, which is the round-trip delay.
    auto fitAt = [&](double t2, std::array<double, kMaxTerms>& out) {
        for (size_t i = 0; i < n; ++i) {
            const double phase = 2.0 * M_PI * t2 * (x[i] - x.front());
            basis[4][i] = std::cos(phase);
            basis[5][i] = std::sin(phase);
        }
        const double ss = leastSquares(basis, power, out);
        return ss < 0.0 ? ssPoly : ss;
    };

    const double coarse = double(peak) / (double(padded) * df);
    double lo = std::max(coarse - 0.5 / span, 0.5 * coarse);
    double hi = coarse + 0.5 / span;
    constexpr double kGolden = 0.6180339887498949;
    double a = hi - kGolden * (hi - lo), b = lo + kGolden * (hi - lo);
    double fa = fitAt(a, coef), fb = fitAt(b, coef);
    for (int i = 0; i < 50 && (hi - lo) > 1e-9 * coarse; ++i) {
        if (fa < fb) {
            hi = b; b = a; fb = fa;
            a = hi - kGolden * (hi - lo);
            fa = fitAt(a, coef);
        } else {
            lo = a; a = b; fa = fb;
            b = lo + kGolden * (hi - lo);
            fb = fitAt(b, coef);
        }
    }
    const double t2 = 0.5 * (lo + hi);
    const double ssFull = fitAt(t2, coef);
    const double amplitude = std::hypot(coef[4], coef[5]);

    const double explained = ssPoly > 0.0 ? 1.0 - ssFull / ssPoly : 0.0;
    const double rippleDb = 10.0 * std::log10((level + amplitude) / std::max(level - amplitude, 1e-6 * level));
    if (explained < kMinExplained || rippleDb < kMinRippleDb) {
        r.error = noRipple;
        return r;
    }

    // Less than a cycle of ripple is mostly taken up by the cubic, and what
    // is left of it looks just like two cycles of a much smaller ripple. The
    // give-away is a bend in the trend far larger than the ripple found.
    // (Variances of u^2 and u^3 on -1..1 with their straight-line part removed.)
    const double bend = coef[2] * coef[2] * 4.0 / 45.0 + coef[3] * coef[3] * 4.0 / 175.0;
    // So is more below the two-ripple limit than at the ripple itself.
    if (span * t2 < kFewRipples
        && (below > mag[peak] || bend > kMaxBendToRipple * 0.5 * amplitude * amplitude)) {
        r.error = QStringLiteral("Fewer than two ripples in the span: widen the span");
        return r;
    }

    r.valid = true;
    r.ripplePeriod = 1.0 / t2;
    r.delay = 0.5 * t2;
    r.length = r.delay * TimeDomain::kSpeedOfLight * std::clamp(velocityFactor, 0.01, 1.0);
    r.rippleDb = rippleDb;
    r.ripples = span * t2;
    r.lossDb = std::max(0.0, -10.0 * std::log10(level) / 2.0);

    // amplitude * cos(2 pi t2 f' - phi) peaks where the argument is 2 pi m.
    const double phi = std::atan2(coef[5], coef[4]);
    for (double m = std::ceil(-phi / (2.0 * M_PI));; m += 1.0) {
        const double at = (phi + 2.0 * M_PI * m) / (2.0 * M_PI * t2);
        if (at > span)
            break;
        r.crests.push_back(r.fLow + at);
    }
    return r;
}

} // namespace CableLength
