#include "tt02_vehicle_interface/command_logic.hpp"

#include <gtest/gtest.h>

using autoware_vehicle_msgs::msg::GearCommand;
using tt02_vehicle_interface::limit_speed_by_gear;
using tt02_vehicle_interface::step_speed;
using tt02_vehicle_interface::step_steering;

TEST(CommandLogic, GearLimitsDirection)
{
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(0.5, GearCommand::DRIVE), 0.5);
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(-0.5, GearCommand::DRIVE), 0.0);
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(-0.5, GearCommand::REVERSE), -0.5);
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(0.5, GearCommand::REVERSE), 0.0);
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(0.5, GearCommand::PARK), 0.0);
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(0.5, GearCommand::NEUTRAL), 0.0);
  EXPECT_DOUBLE_EQ(limit_speed_by_gear(0.5, GearCommand::NONE), 0.0);
}

TEST(CommandLogic, SpeedLimits)
{
  EXPECT_NEAR(step_speed(0.0, 0.5, 1.0, 2.0, 0.1), 0.1, 1e-9);
  EXPECT_NEAR(step_speed(0.0, -0.5, 1.0, 2.0, 0.1), -0.1, 1e-9);
  EXPECT_NEAR(step_speed(0.5, 0.0, 1.0, 2.0, 0.1), 0.3, 1e-9);
  EXPECT_NEAR(step_speed(-0.5, 0.0, 1.0, 2.0, 0.1), -0.3, 1e-9);
  EXPECT_NEAR(step_speed(0.1, 0.0, 1.0, 2.0, 0.1), 0.0, 1e-9);
  EXPECT_NEAR(step_speed(0.45, 0.5, 1.0, 2.0, 0.1), 0.5, 1e-9);
}

TEST(CommandLogic, DirectionChangeStopsFirst)
{
  EXPECT_NEAR(step_speed(0.1, -0.5, 1.0, 2.0, 0.1), 0.0, 1e-9);
  EXPECT_NEAR(step_speed(-0.1, 0.5, 1.0, 2.0, 0.1), 0.0, 1e-9);
}

TEST(CommandLogic, SteeringEstimate)
{
  EXPECT_NEAR(step_steering(0.0, 0.1, 0.1, 10.0, 0.1), 0.1 * (1.0 - std::exp(-1.0)), 1e-9);
  EXPECT_NEAR(step_steering(0.0, 0.4, 0.0, 3.0, 0.1), 0.3, 1e-9);
  EXPECT_NEAR(step_steering(0.0, -0.1, 0.0, 3.0, 0.1), -0.1, 1e-9);
}
