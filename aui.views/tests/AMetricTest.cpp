// SPDX-License-Identifier: MPL-2.0
#include <AUI/Util/AMetric.h>
#include <gtest/gtest.h>

TEST(AMetricTest, FractionalTypographyPointsScaleLikeLayoutMetrics) {
    constexpr auto label = 10.5_pt;
    static_assert(label.getUnit() == AMetric::T_PT);
    static_assert(label.getRawValue() == 10.5f);
    EXPECT_FLOAT_EQ(label.getValueDp(), 14.f);
    EXPECT_FLOAT_EQ(label.getValuePx(), (14_dp).getValuePx());
    EXPECT_FLOAT_EQ(AMetric::fromPxToMetric(label.getValuePx(), AMetric::T_PT), label.getRawValue());
    EXPECT_FLOAT_EQ((12_pt).getValueDp(), 16.f);
}
