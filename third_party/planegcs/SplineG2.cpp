// SPDX-License-Identifier: LGPL-2.1-or-later
// Additional constraint for the OpenCAD/occcube sketch solver.

#include "SplineG2.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace GCS
{
namespace
{
//! Знаковая кривизна в начале clamped B-сплайна по полюсам и узлам.
//! Используются первые три полюса и первые четыре узла.
double curvatureAtStart(const std::vector<double>& theX,
                        const std::vector<double>& theY,
                        const std::vector<double>& theKnots, int theDegree)
{
    if (theDegree < 2 || theX.size() < 3 || theY.size() < 3
        || theKnots.size() < static_cast<std::size_t>(theDegree + 3))
    {
        return 0.0;
    }
    const std::size_t p = static_cast<std::size_t>(theDegree);
    const double u1 = theKnots[1];
    const double u2 = theKnots[2];
    const double up1 = theKnots[p + 1];
    const double up2 = theKnots[p + 2];
    const double aDenom1 = up1 - u1;
    const double aDenom2 = up2 - u2;
    if (std::abs(aDenom1) <= 1.0e-12 || std::abs(aDenom2) <= 1.0e-12)
    {
        return 0.0;
    }

    const double aP0x = theX[0];
    const double aP0y = theY[0];
    const double aP1x = theX[1];
    const double aP1y = theY[1];
    const double aP2x = theX[2];
    const double aP2y = theY[2];

    const double aC1x = static_cast<double>(theDegree) * (aP1x - aP0x) / aDenom1;
    const double aC1y = static_cast<double>(theDegree) * (aP1y - aP0y) / aDenom1;
    const double aC2x =
        static_cast<double>(theDegree * (theDegree - 1))
        * ((aP2x - aP1x) / aDenom2 - (aP1x - aP0x) / aDenom1) / aDenom1;
    const double aC2y =
        static_cast<double>(theDegree * (theDegree - 1))
        * ((aP2y - aP1y) / aDenom2 - (aP1y - aP0y) / aDenom1) / aDenom1;

    const double aSpeed2 = aC1x * aC1x + aC1y * aC1y;
    if (aSpeed2 <= 1.0e-20)
    {
        return 0.0;
    }
    return (aC1x * aC2y - aC1y * aC2x) / (aSpeed2 * std::sqrt(aSpeed2));
}
} // namespace

ConstraintEqualCurvatureAtBSplineEnds::ConstraintEqualCurvatureAtBSplineEnds(
    BSpline& theFirst, bool theFirstAtEnd, BSpline& theSecond, bool theSecondAtEnd)
    : myFirstPoleCount(theFirst.poles.size())
    , mySecondPoleCount(theSecond.poles.size())
    , myFirstDegree(theFirst.degree)
    , mySecondDegree(theSecond.degree)
    , myFirstKnots(theFirst.flattenedknots)
    , mySecondKnots(theSecond.flattenedknots)
    , myFirstAtEnd(theFirstAtEnd)
    , mySecondAtEnd(theSecondAtEnd)
{
    for (const Point& aPole : theFirst.poles)
    {
        pvec.push_back(aPole.x);
        pvec.push_back(aPole.y);
    }
    for (const Point& aPole : theSecond.poles)
    {
        pvec.push_back(aPole.x);
        pvec.push_back(aPole.y);
    }
    origpvec = pvec;
    rescale();
}

ConstraintType ConstraintEqualCurvatureAtBSplineEnds::getTypeId()
{
    return EqualCurvatureAtBSplineEnds;
}

double ConstraintEqualCurvatureAtBSplineEnds::poleX(bool theFirst,
                                                    std::size_t theIndex) const
{
    const std::size_t anOffset = theFirst ? 0 : 2 * myFirstPoleCount;
    return *pvec[anOffset + 2 * theIndex];
}

double ConstraintEqualCurvatureAtBSplineEnds::poleY(bool theFirst,
                                                    std::size_t theIndex) const
{
    const std::size_t anOffset = theFirst ? 0 : 2 * myFirstPoleCount;
    return *pvec[anOffset + 2 * theIndex + 1];
}

double ConstraintEqualCurvatureAtBSplineEnds::curvature(bool theFirst,
                                                       bool theAtEnd) const
{
    const std::size_t aPoleCount = theFirst ? myFirstPoleCount : mySecondPoleCount;
    const int aDegree = theFirst ? myFirstDegree : mySecondDegree;
    const std::vector<double>& aKnots =
        theFirst ? myFirstKnots : mySecondKnots;
    if (aPoleCount < 3 || aKnots.empty())
    {
        return 0.0;
    }

    std::vector<double> aX(aPoleCount);
    std::vector<double> aY(aPoleCount);
    for (std::size_t i = 0; i < aPoleCount; ++i)
    {
        const std::size_t anIndex = theAtEnd ? aPoleCount - 1 - i : i;
        aX[i] = poleX(theFirst, anIndex);
        aY[i] = poleY(theFirst, anIndex);
    }

    std::vector<double> aReversedKnots = aKnots;
    if (theAtEnd)
    {
        const double aLast = aKnots.back();
        for (std::size_t i = 0; i < aKnots.size(); ++i)
        {
            aReversedKnots[i] = aLast - aKnots[aKnots.size() - 1 - i];
        }
    }

    return curvatureAtStart(aX, aY, aReversedKnots, aDegree);
}

double ConstraintEqualCurvatureAtBSplineEnds::error()
{
    return scale * (curvature(true, myFirstAtEnd) - curvature(false, mySecondAtEnd));
}

double ConstraintEqualCurvatureAtBSplineEnds::grad(double* param)
{
    if (findParamInPvec(param) == -1)
    {
        return 0.0;
    }
    const double aValue = *param;
    const double aStep = 1.0e-6 * std::max(1.0, std::abs(aValue));

    *param = aValue + aStep;
    const double aPlus = error();
    *param = aValue - aStep;
    const double aMinus = error();
    *param = aValue;

    return (aPlus - aMinus) / (2.0 * aStep);
}
} // namespace GCS
