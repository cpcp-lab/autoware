# tt02_vehicle_interface

Interface between Autoware and the VESC of the TT-02 car. It runs on the car, in the same container
as Autoware.

```text
/control/command/control_cmd -> tt02_vehicle_interface -> drive -> ackermann_mux -> ackermann_to_vesc_node
                                                 joystick: teleop -^                  |
/vehicle/status/*            <- tt02_vehicle_interface <- sensors/core <-  vesc_driver_node <-> VESC
```

The topics on the side of the VESC are in the namespace `/vesc`.

## Usage

```bash
ros2 launch tt02_vehicle_interface vehicle_interface.launch.xml
```

`launch_vesc_driver:=false` starts everything except the driver, to test without the VESC.

The car starts in the manual mode. To drive, enable "Autoware Control" in the AutowareStatePanel of
RViz, and select "Auto".

## Behavior

| Situation | Reaction |
| --- | --- |
| No control command for 0.3 s, or emergency | Stop. Resume when commands come back |
| Joystick message on `/vesc/teleop` | Manual mode. Autoware has to be enabled again |
| Joystick released or lost | Stop, and stay in the manual mode |
| No data from the VESC for 0.3 s, or a fault | Stop, `NOT_READY`. Autoware has to be enabled again |
| Speed against the gear, e.g. negative in DRIVE | Stop |

"Stop" decelerates at `max_decel` and keeps the steering angle. The speed, acceleration and steering
angle of the commands are limited by `config/vehicle_interface.param.yaml`. The acceleration commanded
by Autoware is not used.

If this node or the computer dies, it cannot stop the car. **Set the timeout of the VESC in VESC Tool**,
and keep an emergency stop that does not depend on the computer.

`/vehicle/status/steering_status` is an estimate from the command, because the servo does not report its
angle. The gear and the lights, which the car does not have, are reported as commanded.

## Calibration

The values marked PROVISIONAL in `config/` are not those of the TT-02. Measure them, with the wheels off
the ground first:

- `vesc.param.yaml`: speed to ERPM, steering angle to servo position, and range of the servo. With the
  provisional values, the steering angle is limited to about -0.26 to 0.31 rad by the range of the servo.
  In simulation, this is not enough for the curves of the map `ishii_room_wide`: the car left the path and
  did not reach the goal. The node prints a warning at startup if the range is smaller than
  `max_steering_angle`.
- `vehicle_interface.param.yaml`: time constant and maximum rate of the steering

## Not done yet

- Joystick node that publishes `/vesc/teleop`. Do not use the joystick of f1tenth_system as it is: it
  publishes zeros also when no button is pressed, which keeps the car in the manual mode.
- Call from `vehicle_interface.launch.xml` of `tt02_vehicle_launch`
- Test with the VESC
