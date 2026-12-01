// SPDX-License-Identifier: LGPL-2.1-or-later
// Additional constraint for the OpenCAD/occcube sketch solver.

#pragma once

#include "Constraints.h"
#include "Geo.h"

#include <vector>

namespace GCS
{
//! Равенство кривизны двух B-сплайнов в выбранных концевых точках.
//! Используется для G2-гладкости вместе с обычным ограничением
//! параллельности касательных (G1).
class ConstraintEqualCurvatureAtBSplineEnds: public Constraint
{
public:
    ConstraintEqualCurvatureAtBSplineEnds(BSpline& theFirst, bool theFirstAtEnd,
                                          BSpline& theSecond, bool theSecondAtEnd);

    ConstraintType getTypeId() override;
    double error() override;
    double grad(double* param) override;

private:
    double curvature(bool theFirst, bool theAtEnd) const;
    double poleX(bool theFirst, std::size_t theIndex) const;
    double poleY(bool theFirst, std::size_t theIndex) const;

    std::size_t myFirstPoleCount = 0;
    std::size_t mySecondPoleCount = 0;
    int myFirstDegree = 0;
    int mySecondDegree = 0;
    std::vector<double> myFirstKnots;
    std::vector<double> mySecondKnots;
    bool myFirstAtEnd = false;
    bool mySecondAtEnd = false;
};
} // namespace GCS
