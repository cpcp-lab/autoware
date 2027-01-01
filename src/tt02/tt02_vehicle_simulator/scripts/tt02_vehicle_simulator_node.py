#!/usr/bin/env python3
"""Simulated TT-02 car: a bicycle model driven by the commands to the VESC.

It replaces both vesc_driver_node and simple_planning_simulator: it receives the commands that
vesc_driver_node would send to the VESC, and publishes the state of the VESC and the true pose.
"""

from collections import deque
import math

from geometry_msgs.msg import AccelWithCovarianceStamped
from geometry_msgs.msg import PoseWithCovarianceStamped
from geometry_msgs.msg import TransformStamped
from nav_msgs.msg import Odometry
import rclpy
from rclpy.node import Node
from sensor_msgs.msg import Imu
from std_msgs.msg import Float64
from tf2_msgs.msg import TFMessage
from vesc_msgs.msg import VescStateStamped

PERIOD = 0.02  # [s], as the polling of vesc_driver_node
GRAVITY = 9.81


def clip(value, lower, upper):
    return min(max(value, lower), upper)


class Lag:
    """First-order lag with a dead time."""

    def __init__(self, time_constant, delay):
        self.ratio = 1.0 - math.exp(-PERIOD / time_constant) if time_constant > 0.0 else 1.0
        self.queue = deque([0.0] * round(delay / PERIOD))
        self.value = 0.0

    def step(self, command):
        self.queue.append(command)
        self.value += (self.queue.popleft() - self.value) * self.ratio
        return self.value


class VehicleSimulator(Node):
    def __init__(self):
        super().__init__("tt02_vehicle_simulator")

        def param(name):
            return float(self.declare_parameter(name, rclpy.Parameter.Type.DOUBLE).value)

        # The same parameters as vesc_driver_node and ackermann_to_vesc_node
        self.erpm_gain = param("speed_to_erpm_gain")
        self.erpm_offset = param("speed_to_erpm_offset")
        self.servo_gain = param("steering_angle_to_servo_gain")
        self.servo_offset = param("steering_angle_to_servo_offset")
        self.erpm_range = (param("speed_min"), param("speed_max"))
        self.servo_range = (param("servo_min"), param("servo_max"))
        # Car
        self.wheel_base = param("wheel_base")
        self.motor = Lag(param("speed_time_constant"), param("speed_delay"))
        self.steering = Lag(param("steering_time_constant"), param("steering_delay"))
        self.timeout = param("vesc_timeout")

        self.command_speed = 0.0
        self.command_angle = 0.0
        self.command_time = None
        self.pose = None  # x, y, z, yaw; unknown until the initial pose is given

        self.pub_vesc = self.create_publisher(VescStateStamped, "sensors/core", 10)
        self.pub_servo = self.create_publisher(Float64, "sensors/servo_position_command", 10)
        self.pub_odom = self.create_publisher(Odometry, "/localization/kinematic_state", 1)
        self.pub_accel = self.create_publisher(
            AccelWithCovarianceStamped, "/localization/acceleration", 1
        )
        self.pub_imu = self.create_publisher(Imu, "/sensing/imu/imu_data", 1)
        self.pub_tf = self.create_publisher(TFMessage, "/tf", 1)

        self.create_subscription(Float64, "commands/motor/speed", self.on_speed, 10)
        self.create_subscription(Float64, "commands/servo/position", self.on_servo, 10)
        self.create_subscription(
            PoseWithCovarianceStamped, "/initialpose3d", self.on_initial_pose, 1
        )
        self.create_timer(PERIOD, self.on_timer)

    def on_speed(self, msg):
        erpm = clip(msg.data, *self.erpm_range)
        self.command_speed = (erpm - self.erpm_offset) / self.erpm_gain
        self.command_time = self.get_clock().now()

    def on_servo(self, msg):
        position = clip(msg.data, *self.servo_range)
        self.command_angle = (position - self.servo_offset) / self.servo_gain
        self.pub_servo.publish(Float64(data=position))

    def on_initial_pose(self, msg):
        p, q = msg.pose.pose.position, msg.pose.pose.orientation
        yaw = math.atan2(2.0 * (q.w * q.z + q.x * q.y), 1.0 - 2.0 * (q.y**2 + q.z**2))
        self.pose = [p.x, p.y, p.z, yaw]
        self.get_logger().info(f"Initial pose: x {p.x:.2f}, y {p.y:.2f}, yaw {yaw:.2f}")

    def on_timer(self):
        now = self.get_clock().now()
        # The VESC releases the motor when the commands stop; here the car just slows down.
        if self.command_time and (now - self.command_time).nanoseconds * 1e-9 > self.timeout:
            self.command_speed = 0.0

        last_speed = self.motor.value
        speed = self.motor.step(self.command_speed)
        yaw_rate = speed * math.tan(self.steering.step(self.command_angle)) / self.wheel_base
        acceleration = (speed - last_speed) / PERIOD
        stamp = now.to_msg()

        vesc = VescStateStamped()
        vesc.header.stamp = stamp
        vesc.state.speed = speed * self.erpm_gain + self.erpm_offset
        self.pub_vesc.publish(vesc)

        imu = Imu()
        imu.header.stamp = stamp
        imu.header.frame_id = "base_link"
        imu.angular_velocity.z = yaw_rate
        imu.linear_acceleration.x = acceleration
        imu.linear_acceleration.y = speed * yaw_rate
        imu.linear_acceleration.z = GRAVITY
        if self.pose is not None:
            # Move along the average direction of the step
            direction = self.pose[3] + yaw_rate * PERIOD / 2.0
            self.pose[0] += speed * math.cos(direction) * PERIOD
            self.pose[1] += speed * math.sin(direction) * PERIOD
            self.pose[3] += yaw_rate * PERIOD
            imu.orientation.z = math.sin(self.pose[3] / 2.0)
            imu.orientation.w = math.cos(self.pose[3] / 2.0)
            self.publish_pose(stamp, speed, yaw_rate, acceleration)
        self.pub_imu.publish(imu)

    def publish_pose(self, stamp, speed, yaw_rate, acceleration):
        x, y, z, yaw = self.pose
        odom = Odometry()
        odom.header.stamp = stamp
        odom.header.frame_id = "map"
        odom.child_frame_id = "base_link"
        odom.pose.pose.position.x = x
        odom.pose.pose.position.y = y
        odom.pose.pose.position.z = z
        odom.pose.pose.orientation.z = math.sin(yaw / 2.0)
        odom.pose.pose.orientation.w = math.cos(yaw / 2.0)
        odom.twist.twist.linear.x = speed
        odom.twist.twist.angular.z = yaw_rate
        self.pub_odom.publish(odom)

        accel = AccelWithCovarianceStamped()
        accel.header.stamp = stamp
        accel.header.frame_id = "base_link"
        accel.accel.accel.linear.x = acceleration
        accel.accel.accel.linear.y = speed * yaw_rate
        self.pub_accel.publish(accel)

        transform = TransformStamped()
        transform.header = odom.header
        transform.child_frame_id = "base_link"
        transform.transform.translation.x = x
        transform.transform.translation.y = y
        transform.transform.translation.z = z
        transform.transform.rotation = odom.pose.pose.orientation
        self.pub_tf.publish(TFMessage(transforms=[transform]))


def main():
    rclpy.init()
    try:
        rclpy.spin(VehicleSimulator())
    except (KeyboardInterrupt, rclpy.executors.ExternalShutdownException):
        pass


if __name__ == "__main__":
    main()
