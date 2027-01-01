// Calculations of the vehicle interface that do not depend on the node.

#ifndef TT02_VEHICLE_INTERFACE__COMMAND_LOGIC_HPP_
#define TT02_VEHICLE_INTERFACE__COMMAND_LOGIC_HPP_

#include <autoware_vehicle_msgs/msg/gear_command.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace tt02_vehicle_interface
{

/// Speed allowed by the gear: forward only in DRIVE and LOW, backward only in REVERSE, otherwise 0.
inline double limit_speed_by_gear(const double speed, const uint8_t gear)
{
  using Gear = autoware_vehicle_msgs::msg::GearCommand;
  if ((gear >= Gear::DRIVE && gear <= Gear::DRIVE_18) || gear == Gear::LOW || gear == Gear::LOW_2) {
    return std::max(speed, 0.0);
  }
  if (gear == Gear::REVERSE || gear == Gear::REVERSE_2) {
    return std::min(speed, 0.0);
  }
  return 0.0;
}

/// Move the speed toward the target. max_accel applies while the magnitude increases, max_decel
/// while it decreases. A change of direction goes through 0.
inline double step_speed(
  const double current, const double target, const double max_accel, const double max_decel,
  const double dt)
{
  const bool decelerating = current * target < 0.0 || std::abs(target) < std::abs(current);
  if (decelerating) {
    const double goal = current * target < 0.0 ? 0.0 : target;
    const double step = max_decel * dt;
    return current > goal ? std::max(current - step, goal) : std::min(current + step, goal);
  }
  const double step = max_accel * dt;
  return current + std::clamp(target - current, -step, step);
}

/// Estimate the steering angle from the command: first-order lag with a limited rate.
inline double step_steering(
  const double current, const double command, const double time_constant, const double max_rate,
  const double dt)
{
  const double ratio = time_constant > 0.0 ? 1.0 - std::exp(-dt / time_constant) : 1.0;
  const double step = max_rate * dt;
  return current + std::clamp((command - current) * ratio, -step, step);
}

}  // namespace tt02_vehicle_interface

#endif  // TT02_VEHICLE_INTERFACE__COMMAND_LOGIC_HPP_
