#pragma once

#include "Instrument/VnaTypes.h"

#include <QString>

#include <vector>

// Cable length from the ripple in a magnitude trace.
//
// Two reflections a delay apart beat against each other as the frequency
// sweeps, so |S| ripples with a period of 1 / (2 * tau), where tau is the
// one-way delay between them. That holds for a reflection trace (connector
// and far end of a cable) and for a transmission trace (the direct path and
// the path that bounces once off each end). What is measured is therefore the
// spacing of the two strongest reflections, which is the cable's length when
// one of them is at the calibration plane.
//
// The delay needs no velocity factor; only the length does. So a wrong
// velocity factor never spoils a delay handed on to port extension.
//
// The estimate works on |S|^2 because two reflections make that an exact
// sinusoid over frequency (plus a constant), where |S| itself has harmonics.

namespace CableLength {

struct Result
{
    bool    valid = false;
    QString error;              // why not, when !valid

    double fLow = 0, fHigh = 0; // the span that was analysed, Hz

    double ripplePeriod = 0;    // Hz
    double delay = 0;           // one-way, seconds
    double length = 0;          // metres, delay * c * velocity factor
    double rippleDb = 0;        // peak-to-peak
    double ripples = 0;         // ripple periods inside the span

    // One-way loss, dB, from the mean level. Only meaningful for a reflection
    // trace whose far end reflects everything (open or short).
    double lossDb = 0;

    // What this sweep is able to measure: fewer than two ripples in the span
    // cannot be told from slope, and a ripple shorter than two points aliases.
    // Filled in whenever the frequency grid is usable, valid or not.
    double minDelay = 0, maxDelay = 0;

    // Frequencies where the fitted ripple has its maxima. Drawn over the
    // trace, they show at a glance whether the fit follows the real ripple.
    std::vector<double> crests;
};

// Analyses the points of `f` inside fLow..fHigh (pass fLow >= fHigh for the
// whole sweep). `f` must be a linear frequency sweep.
Result estimate(const std::vector<double>& f, const std::vector<Cplx>& s,
                double fLow, double fHigh, double velocityFactor);

} // namespace CableLength
