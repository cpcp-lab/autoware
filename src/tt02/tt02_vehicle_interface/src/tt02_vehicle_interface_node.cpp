// Interface between Autoware and the VESC of the TT-02 car. See README.md.

#include "tt02_vehicle_interface/command_logic.hpp"

#include <rclcpp/rclcpp.hpp>

#include <ackermann_msgs/msg/ackermann_drive_stamped.hpp>
#include <autoware_control_msgs/msg/control.hpp>
#include <autoware_vehicle_msgs/msg/control_mode_report.hpp>
#include <autoware_vehicle_msgs/msg/gear_command.hpp>
#include <autoware_vehicle_msgs/msg/gear_report.hpp>
#include <autoware_vehicle_msgs/msg/hazard_lights_command.hpp>
#include <autoware_vehicle_msgs/msg/hazard_lights_report.hpp>
#include <autoware_vehicle_msgs/msg/steering_report.hpp>
#include <autoware_vehicle_msgs/msg/turn_indicators_command.hpp>
#include <autoware_vehicle_msgs/msg/turn_indicators_report.hpp>
#include <autoware_vehicle_msgs/msg/velocity_report.hpp>
#include <autoware_vehicle_msgs/srv/control_mode_command.hpp>
#include <std_msgs/msg/float64.hpp>
#include <tier4_vehicle_msgs/msg/vehicle_emergency_stamped.hpp>
#include <vesc_msgs/msg/vesc_state_stamped.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace tt02_vehicle_interface
{

using ackermann_msgs::msg::AckermannDriveStamped;
using autoware_control_msgs::msg::Control;
using autoware_vehicle_msgs::msg::ControlModeReport;
using autoware_vehicle_msgs::msg::GearCommand;
using autoware_vehicle_msgs::msg::GearReport;
using autoware_vehicle_msgs::msg::HazardLightsCommand;
using autoware_vehicle_msgs::msg::HazardLightsReport;
using autoware_vehicle_msgs::msg::SteeringReport;
using autoware_vehicle_msgs::msg::TurnIndicatorsCommand;
using autoware_vehicle_msgs::msg::TurnIndicatorsReport;
using autoware_vehicle_msgs::msg::VelocityReport;
using autoware_vehicle_msgs::srv::ControlModeCommand;
using std_msgs::msg::Float64;
using tier4_vehicle_msgs::msg::VehicleEmergencyStamped;
using vesc_msgs::msg::VescStateStamped;

// Ages are measured with the steady clock, so that they do not depend on the time of the messages.
using SteadyClock = std::chrono::steady_clock;

class VehicleInterface : public rclcpp::Node
{
public:
  VehicleInterface() : Node("tt02_vehicle_interface")
  {
    erpm_gain_ = positive("speed_to_erpm_gain", true);
    erpm_offset_ = declare_parameter<double>("speed_to_erpm_offset");
    servo_gain_ = positive("steering_angle_to_servo_gain", true);
    servo_offset_ = declare_parameter<double>("steering_angle_to_servo_offset");
    wheel_base_ = positive("wheel_base");
    max_speed_ = positive("max_speed");
    max_accel_ = positive("max_accel");
    max_decel_ = positive("max_decel");
    max_steering_angle_ = positive("max_steering_angle");
    steering_time_constant_ = declare_parameter<double>("steering_time_constant");
    max_steering_rate_ = positive("max_steering_rate");
    command_timeout_ = positive("command_timeout");
    telemetry_timeout_ = positive("telemetry_timeout");
    manual_timeout_ = positive("manual_timeout");
    const double rate = positive("rate");

    // The driver clips the servo position, so the car may turn less than Autoware expects.
    const double angle_a = (declare_parameter<double>("servo_min") - servo_offset_) / servo_gain_;
    const double angle_b = (declare_parameter<double>("servo_max") - servo_offset_) / servo_gain_;
    const double right = std::min(angle_a, angle_b);
    const double left = std::max(angle_a, angle_b);
    if (right > -max_steering_angle_ || left < max_steering_angle_) {
      RCLCPP_WARN(
        get_logger(), "The servo range allows steering from %.2f to %.2f rad only, not +-%.2f rad",
        right, left, max_steering_angle_);
    }

    // To the VESC
    pub_drive_ = create_publisher<AckermannDriveStamped>("drive", 1);

    // To Autoware
    pub_velocity_ = create_publisher<VelocityReport>("/vehicle/status/velocity_status", 1);
    pub_steering_ = create_publisher<SteeringReport>("/vehicle/status/steering_status", 1);
    pub_mode_ = create_publisher<ControlModeReport>("/vehicle/status/control_mode", 1);
    pub_gear_ = create_publisher<GearReport>("/vehicle/status/gear_status", 1);
    pub_turn_ =
      create_publisher<TurnIndicatorsReport>("/vehicle/status/turn_indicators_status", 1);
    pub_hazard_ = create_publisher<HazardLightsReport>("/vehicle/status/hazard_lights_status", 1);

    // From Autoware. The publishers are transient local, but the last command sent before this node
    // started must not be executed, so the subscription is volatile.
    sub_control_ = create_subscription<Control>(
      "/control/command/control_cmd", 1,
      [this](const Control::ConstSharedPtr msg) { on_control(*msg); });
    sub_gear_ = create_subscription<GearCommand>(
      "/control/command/gear_cmd", 1,
      [this](const GearCommand::ConstSharedPtr msg) { gear_ = msg->command; });
    sub_emergency_ = create_subscription<VehicleEmergencyStamped>(
      "/control/command/emergency_cmd", rclcpp::QoS{1}.transient_local(),
      [this](const VehicleEmergencyStamped::ConstSharedPtr msg) { emergency_ = msg->emergency; });
    sub_turn_ = create_subscription<TurnIndicatorsCommand>(
      "/control/command/turn_indicators_cmd", 1,
      [this](const TurnIndicatorsCommand::ConstSharedPtr msg) { turn_ = msg->command; });
    sub_hazard_ = create_subscription<HazardLightsCommand>(
      "/control/command/hazard_lights_cmd", 1,
      [this](const HazardLightsCommand::ConstSharedPtr msg) { hazard_ = msg->command; });
    srv_mode_ = create_service<ControlModeCommand>(
      "/control/control_mode_request",
      [this](
        const ControlModeCommand::Request::SharedPtr request,
        ControlModeCommand::Response::SharedPtr response) {
        response->success = change_mode(request->mode);
      });

    // From the VESC and the joystick
    sub_vesc_ = create_subscription<VescStateStamped>(
      "sensors/core", 10, [this](const VescStateStamped::ConstSharedPtr msg) { on_vesc(*msg); });
    sub_servo_ = create_subscription<Float64>(
      "sensors/servo_position_command", 10, [this](const Float64::ConstSharedPtr msg) {
        servo_angle_ = (msg->data - servo_offset_) / servo_gain_;
      });
    sub_teleop_ = create_subscription<AckermannDriveStamped>(
      "teleop", 1,
      [this](const AckermannDriveStamped::ConstSharedPtr) { teleop_time_ = SteadyClock::now(); });

    last_tick_ = SteadyClock::now();
    timer_ = create_wall_timer(
      std::chrono::duration<double>(1.0 / rate), [this]() { on_timer(); });
  }

private:
  double positive(const std::string & name, const bool allow_negative = false)
  {
    const double value = declare_parameter<double>(name);
    if (!std::isfinite(value) || value == 0.0 || (value < 0.0 && !allow_negative)) {
      throw std::invalid_argument("invalid value of the parameter " + name);
    }
    return value;
  }

  static bool is_recent(
    const std::optional<SteadyClock::time_point> & time, const double timeout)
  {
    return time && std::chrono::duration<double>(SteadyClock::now() - *time).count() < timeout;
  }

  bool is_vesc_ready() const
  {
    return is_recent(vesc_time_, telemetry_timeout_) && fault_code_ == 0;
  }

  bool is_manual_operation() const { return is_recent(teleop_time_, manual_timeout_); }

  void on_control(const Control & msg)
  {
    const double speed = msg.longitudinal.velocity;
    const double angle = msg.lateral.steering_tire_angle;
    if (!std::isfinite(speed) || !std::isfinite(angle)) {
      RCLCPP_ERROR_THROTTLE(get_logger(), *get_clock(), 1000, "Ignored a command that is not finite");
      return;
    }
    target_speed_ = std::clamp(speed, -max_speed_, max_speed_);
    target_angle_ = std::clamp(angle, -max_steering_angle_, max_steering_angle_);
    control_time_ = SteadyClock::now();
  }

  void on_vesc(const VescStateStamped & msg)
  {
    const auto now = SteadyClock::now();
    if (msg.state.fault_code != fault_code_ && msg.state.fault_code != 0) {
      RCLCPP_ERROR(get_logger(), "Fault of the VESC: code %d", msg.state.fault_code);
    }
    fault_code_ = msg.state.fault_code;
    speed_ = (msg.state.speed - erpm_offset_) / erpm_gain_;

    if (vesc_time_) {
      const double dt = std::chrono::duration<double>(now - *vesc_time_).count();
      steering_angle_ =
        step_steering(steering_angle_, servo_angle_, steering_time_constant_, max_steering_rate_, dt);
    }
    vesc_time_ = now;

    // Not published without telemetry, so that Autoware can detect the loss.
    VelocityReport velocity;
    velocity.header.stamp = this->now();
    velocity.header.frame_id = "base_link";
    velocity.longitudinal_velocity = static_cast<float>(speed_);
    velocity.heading_rate = static_cast<float>(speed_ * std::tan(steering_angle_) / wheel_base_);
    pub_velocity_->publish(velocity);

    SteeringReport steering;
    steering.stamp = velocity.header.stamp;
    steering.steering_tire_angle = static_cast<float>(steering_angle_);
    pub_steering_->publish(steering);
  }

  bool change_mode(const uint8_t mode)
  {
    if (mode == ControlModeCommand::Request::MANUAL) {
      set_autonomous(false, "requested");
      return true;
    }
    if (mode != ControlModeCommand::Request::AUTONOMOUS) {
      return false;  // steering or velocity alone is not supported
    }
    if (is_manual_operation()) {
      RCLCPP_WARN(get_logger(), "Autonomous mode refused: the joystick is in use");
      return false;
    }
    if (!is_vesc_ready()) {
      RCLCPP_WARN(get_logger(), "Autonomous mode refused: no telemetry, or a fault of the VESC");
      return false;
    }
    set_autonomous(true, "requested");
    return true;
  }

  void set_autonomous(const bool autonomous, const char * reason)
  {
    if (autonomous != autonomous_) {
      RCLCPP_INFO(get_logger(), "%s mode: %s", autonomous ? "Autonomous" : "Manual", reason);
    }
    autonomous_ = autonomous;
  }

  void on_timer()
  {
    const auto now = SteadyClock::now();
    const double dt =
      std::min(std::chrono::duration<double>(now - last_tick_).count(), max_time_step);
    last_tick_ = now;

    if (autonomous_ && is_manual_operation()) {
      set_autonomous(false, "the joystick is in use");
    }
    if (autonomous_ && !is_vesc_ready()) {
      set_autonomous(false, "no telemetry, or a fault of the VESC");
    }

    // Unless everything is fine, the target is 0. It is sent continuously, so that the car also
    // stops when the joystick, which has priority in ackermann_mux, is released or lost.
    double target = 0.0;
    if (autonomous_) {
      if (!is_recent(control_time_, command_timeout_)) {
        RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 5000, "Stopping: no control command");
      } else if (emergency_) {
        RCLCPP_WARN_THROTTLE(get_logger(), *get_clock(), 1000, "Stopping: emergency");
      } else {
        target = limit_speed_by_gear(target_speed_, gear_);
        command_angle_ = target_angle_;
      }
    }
    if (is_manual_operation()) {
      command_speed_ = std::clamp(speed_, -max_speed_, max_speed_);  // start from the actual speed
    }
    command_speed_ = step_speed(command_speed_, target, max_accel_, max_decel_, dt);

    AckermannDriveStamped drive;
    drive.header.stamp = this->now();
    drive.header.frame_id = "base_link";
    drive.drive.speed = static_cast<float>(command_speed_);
    drive.drive.steering_angle = static_cast<float>(command_angle_);
    pub_drive_->publish(drive);

    publish_status(drive.header.stamp);
  }

  void publish_status(const builtin_interfaces::msg::Time & stamp)
  {
    ControlModeReport mode;
    mode.stamp = stamp;
    mode.mode = !is_vesc_ready() ? ControlModeReport::NOT_READY
                : autonomous_    ? ControlModeReport::AUTONOMOUS
                                 : ControlModeReport::MANUAL;
    pub_mode_->publish(mode);

    // The car has neither gears nor lights: report the commands as executed.
    GearReport gear;
    gear.stamp = stamp;
    gear.report = gear_;
    pub_gear_->publish(gear);
    TurnIndicatorsReport turn;
    turn.stamp = stamp;
    turn.report = turn_;
    pub_turn_->publish(turn);
    HazardLightsReport hazard;
    hazard.stamp = stamp;
    hazard.report = hazard_;
    pub_hazard_->publish(hazard);
  }

  // Longest time step [s], so that the command does not jump after a pause of the process
  static constexpr double max_time_step = 0.1;

  // Parameters
  double erpm_gain_, erpm_offset_, servo_gain_, servo_offset_, wheel_base_;
  double max_speed_, max_accel_, max_decel_;
  double max_steering_angle_, steering_time_constant_, max_steering_rate_;
  double command_timeout_, telemetry_timeout_, manual_timeout_;

  // Commands from Autoware
  double target_speed_{0.0};
  double target_angle_{0.0};
  uint8_t gear_{GearCommand::NONE};
  uint8_t turn_{TurnIndicatorsReport::DISABLE};
  uint8_t hazard_{HazardLightsReport::DISABLE};
  bool emergency_{false};
  std::optional<SteadyClock::time_point> control_time_;

  // State of the car
  double speed_{0.0};
  double servo_angle_{0.0};     // commanded to the servo
  double steering_angle_{0.0};  // estimated
  int32_t fault_code_{0};
  std::optional<SteadyClock::time_point> vesc_time_;
  std::optional<SteadyClock::time_point> teleop_time_;

  // Commands to the VESC
  bool autonomous_{false};
  double command_speed_{0.0};
  double command_angle_{0.0};
  SteadyClock::time_point last_tick_;

  rclcpp::Publisher<AckermannDriveStamped>::SharedPtr pub_drive_;
  rclcpp::Publisher<VelocityReport>::SharedPtr pub_velocity_;
  rclcpp::Publisher<SteeringReport>::SharedPtr pub_steering_;
  rclcpp::Publisher<ControlModeReport>::SharedPtr pub_mode_;
  rclcpp::Publisher<GearReport>::SharedPtr pub_gear_;
  rclcpp::Publisher<TurnIndicatorsReport>::SharedPtr pub_turn_;
  rclcpp::Publisher<HazardLightsReport>::SharedPtr pub_hazard_;
  rclcpp::Subscription<Control>::SharedPtr sub_control_;
  rclcpp::Subscription<GearCommand>::SharedPtr sub_gear_;
  rclcpp::Subscription<VehicleEmergencyStamped>::SharedPtr sub_emergency_;
  rclcpp::Subscription<TurnIndicatorsCommand>::SharedPtr sub_turn_;
  rclcpp::Subscription<HazardLightsCommand>::SharedPtr sub_hazard_;
  rclcpp::Subscription<VescStateStamped>::SharedPtr sub_vesc_;
  rclcpp::Subscription<Float64>::SharedPtr sub_servo_;
  rclcpp::Subscription<AckermannDriveStamped>::SharedPtr sub_teleop_;
  rclcpp::Service<ControlModeCommand>::SharedPtr srv_mode_;
  rclcpp::TimerBase::SharedPtr timer_;
};

}  // namespace tt02_vehicle_interface

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<tt02_vehicle_interface::VehicleInterface>());
  rclcpp::shutdown();
  return 0;
}
