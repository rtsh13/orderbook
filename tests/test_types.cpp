#include "ob/types.hpp"

#include <gtest/gtest.h>

TEST(TypesTest, L3EventIsCacheLineSized) {
    EXPECT_EQ(sizeof(ob::L3Event), 64u);
}

TEST(TypesTest, L3EventIsTriviallyCopyable) {
    EXPECT_TRUE(std::is_trivially_copyable_v<ob::L3Event>);
}

TEST(TypesTest, SideValuesDistinct) {
    EXPECT_NE(static_cast<int>(ob::Side::Bid), static_cast<int>(ob::Side::Ask));
}

TEST(TypesTest, KindFitsInUint8) {
    EXPECT_EQ(sizeof(ob::L3Event::Kind), 1u);
}
