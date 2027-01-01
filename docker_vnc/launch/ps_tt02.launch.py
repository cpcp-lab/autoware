"""Planning simulator for tt02_vehicle on a room-scale map.

The standard parameter files are not modified: at launch, each file listed in OVERRIDES is
read, only the listed values are replaced, and the result is passed as a temporary file.

Usage: ros2 launch /workspace/docker_vnc/launch/ps_tt02.launch.py [map_path:=<dir>]
Other arguments of planning_simulator.launch.xml (e.g. rviz:=false) can be given as well.

use_vehicle_interface:=true replaces the standard simulated vehicle by the nodes of the real car up to
the VESC, and a simulated car that receives the commands to the VESC (stage tt02 of docker_vnc/Dockerfile).
"""

import os
import tempfile

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.actions import GroupAction
from launch.actions import IncludeLaunchDescription
from launch.actions import OpaqueFunction
from launch.launch_description_sources import AnyLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
import yaml

PLANNING = "autoware_planning_config"
CONTROL = "autoware_control_config"
MAP = "autoware_map_config"
COMMON = "config/scenario_planning/common"
LANE_DRIVING = "config/scenario_planning/lane_driving"

MAX_VEL = 0.5  # [m/s]
# Length of the path kept behind the vehicle [m]. With the standard 5.0 m, the whole course stays
# in the path, and thus in RViz, after the vehicle has passed it.
BACKWARD_LENGTH = 0.5

# launch argument: (package, parameter file, {parameter: value}); "." separates nested keys
SIMULATOR_OVERRIDES = {
    # With the standard 5.0 m, the centerline of a short curved lane becomes a straight line.
    "lanelet2_map_loader_param_path": (
        MAP,
        "config/lanelet2_map_loader.param.yaml",
        {"center_line_resolution": 0.1, "use_waypoints": True},
    ),
    "common_param_path": (
        PLANNING,
        f"{COMMON}/common.param.yaml",
        {"max_vel": MAX_VEL},
    ),
    "velocity_smoother_param_path": (
        PLANNING,
        f"{COMMON}/autoware_velocity_smoother/velocity_smoother.param.yaml",
        {
            "extract_behind_dist": BACKWARD_LENGTH,
            "stop_dist_to_prohibit_engage": 0.1,
            "sparse_min_interval_distance": 0.1,
            "post_sparse_min_interval_distance": 0.1,
        },
    ),
    "behavior_path_planner_common_param_path": (
        PLANNING,
        f"{LANE_DRIVING}/behavior_planning/behavior_path_planner/behavior_path_planner.param.yaml",
        {
            "backward_path_length": BACKWARD_LENGTH,
            "input_path_interval": 0.1,
            "output_path_interval": 0.1,
            # Skip the smooth goal connection: it adds points fixed at 0.5 m and 1.0 m before the
            # goal, and crashes when resampling (0.2 m or more) reduces the number of points.
            "refine_goal_search_radius_range": 0.0,
        },
    ),
    "behavior_velocity_planner_param_path": (
        PLANNING,
        f"{LANE_DRIVING}/behavior_planning/behavior_velocity_planner/"
        "behavior_velocity_planner.param.yaml",
        {
            "backward_path_length": BACKWARD_LENGTH,
            "behavior_output_path_interval": 0.1,
        },
    ),
    "elastic_band_smoother_param_path": (
        PLANNING,
        f"{LANE_DRIVING}/motion_planning/path_smoother/elastic_band_smoother.param.yaml",
        {
            "common.output_backward_traj_length": BACKWARD_LENGTH,
            "common.output_delta_arc_length": 0.05,
            "elastic_band.common.delta_arc_length": 0.1,
            # lateral deviation allowed for smoothing; the lane margin is only about 0.05 m
            "elastic_band.clearance.clearance_for_joint": 0.02,
            "elastic_band.clearance.clearance_for_smooth": 0.02,
        },
    ),
    "path_optimizer_param_path": (
        PLANNING,
        f"{LANE_DRIVING}/motion_planning/autoware_path_optimizer/path_optimizer.param.yaml",
        {
            "common.output_backward_traj_length": BACKWARD_LENGTH,
            "common.output_delta_arc_length": 0.05,
            "mpt.common.delta_arc_length": 0.1,
        },
    ),
}

CONTROL_OVERRIDES = {
    "lat_controller_param_path": (
        CONTROL,
        "config/trajectory_follower/lateral/mpc.param.yaml",
        {
            "curvature_smoothing_num_traj": 3,
            "curvature_smoothing_num_ref_steer": 3,
            "mpc_min_prediction_length": 1.0,
            # With the standard 1.0, errors of several centimeters are hardly corrected.
            "mpc_weight_lat_error": 30.0,
            "mpc_weight_terminal_lat_error": 30.0,
            # Do not enter the stop state, in which steering is frozen, just because a stop point
            # is within 1.0 m (fixed in the controller).
            "stop_state_entry_target_speed": 0.0,
        },
    ),
    "lon_controller_param_path": (
        CONTROL,
        "config/trajectory_follower/longitudinal/pid.param.yaml",
        {
            "drive_state_stop_dist": 0.05,
            "drive_state_offset_stop_dist": 0.05,
            "stopping_state_stop_dist": 0.04,
            # The steering is never reported as converged with a stop point within 1.0 m.
            "enable_keep_stopped_until_steer_convergence": False,
        },
    ),
}

# RViz display name: {property: value}; "." separates nested properties
RVIZ_OVERRIDES = {
    # A translucent vehicle (0.3 by default) is overdrawn by the trajectory.
    "VehicleModel": {"Alpha": 1.0},
    "GoalPose": {"Axes Length": 0.15, "Axes Radius": 0.02},
    # The axes are shown at the map origin until the first message is received.
    "ModifiedGoal": {"Enabled": False, "Value": False},
}
# The same settings for all the displays of these classes
RVIZ_CLASS_OVERRIDES = {
    "rviz_plugins/Path": {
        "Color Border Vel Max": MAX_VEL,
        "View Drivable Area.Value": True,
        # wider than the lane boundaries of the map, which are fixed at 0.1 m and drawn on top
        "View Drivable Area.Width": 0.15,
    },
    "rviz_plugins/Trajectory": {"Color Border Vel Max": MAX_VEL},
}


def rewrite(overrides, output_dir):
    """Write the overridden parameter files and return {launch argument: file path}."""
    paths = {}
    for arg_name, (package, relative_path, values) in overrides.items():
        source = os.path.join(get_package_share_directory(package), relative_path)
        with open(source) as f:
            data = yaml.safe_load(f)
        for key, value in values.items():
            *parents, leaf = key.split(".")
            node = data["/**"]["ros__parameters"]
            for parent in parents:
                node = node[parent]
            if leaf not in node:
                raise KeyError(f"{key} is not in {source}")
            node[leaf] = value
        paths[arg_name] = os.path.join(output_dir, os.path.basename(source))
        with open(paths[arg_name], "w") as f:
            yaml.safe_dump(data, f, sort_keys=False)
    return paths


def rewrite_rviz_config(output_dir):
    """Write the overridden RViz config and return its path."""
    source = os.path.join(get_package_share_directory("autoware_launch"), "rviz/autoware.rviz")
    with open(source) as f:
        data = yaml.safe_load(f)
    found = set()

    def visit(displays):
        for display in displays:
            values = {
                **RVIZ_CLASS_OVERRIDES.get(display["Class"], {}),
                **RVIZ_OVERRIDES.get(display["Name"], {}),
            }
            found.update((display["Class"], display["Name"]))
            for key, value in values.items():
                *parents, leaf = key.split(".")
                node = display
                for parent in parents:
                    node = node.setdefault(parent, {})
                node[leaf] = value
            visit(display.get("Displays") or [])

    visit(data["Visualization Manager"]["Displays"])
    missing = (RVIZ_OVERRIDES.keys() | RVIZ_CLASS_OVERRIDES.keys()) - found
    if missing:
        raise KeyError(f"{sorted(missing)} not in {source}")
    path = os.path.join(output_dir, os.path.basename(source))
    with open(path, "w") as f:
        yaml.safe_dump(data, f, sort_keys=False)
    return path


def include(package, relative_path, arguments):
    path = os.path.join(get_package_share_directory(package), relative_path)
    return IncludeLaunchDescription(
        AnyLaunchDescriptionSource(path), launch_arguments=arguments.items()
    )


def launch_setup(context):
    output_dir = tempfile.mkdtemp(prefix="tt02_params_")
    vehicle_model = LaunchConfiguration("vehicle_model")
    stop_outside_lane = LaunchConfiguration("stop_outside_lane").perform(context) == "true"
    use_vehicle_interface = (
        LaunchConfiguration("use_vehicle_interface").perform(context) == "true"
    )
    SIMULATOR_OVERRIDES["path_optimizer_param_path"][2][
        "option.enable_outside_drivable_area_stop"
    ] = stop_outside_lane

    simulator = GroupAction(
        [
            include(
                "autoware_launch",
                "launch/planning_simulator.launch.xml",
                {
                    "map_path": LaunchConfiguration("map_path"),
                    "vehicle_model": vehicle_model,
                    "sensor_model": LaunchConfiguration("sensor_model"),
                    # component_control.launch.xml fixes the path of pid.param.yaml,
                    # so the control pipeline is launched separately below.
                    "launch_control": "false",
                    "launch_dummy_vehicle": "false" if use_vehicle_interface else "true",
                    "rviz_config": rewrite_rviz_config(output_dir),
                    **rewrite(SIMULATOR_OVERRIDES, output_dir),
                },
            )
        ]
    )
    control = GroupAction(
        [
            include(
                "autoware_global_parameter_loader",
                "launch/global_params.launch.py",
                {"use_sim_time": "false", "vehicle_model": vehicle_model},
            ),
            include(
                "autoware_control_launch",
                "launch/control.launch.xml",
                {
                    "vehicle_model": vehicle_model,
                    **rewrite(CONTROL_OVERRIDES, output_dir),
                },
            ),
        ]
    )
    actions = [simulator, control]
    if use_vehicle_interface:
        # Always given: the empty value of this file would hide the default of the included one.
        vesc_param_file = LaunchConfiguration("vesc_param_file").perform(context) or os.path.join(
            get_package_share_directory("tt02_vehicle_simulator"), "config/vesc.param.yaml"
        )
        vehicle = include(
            "tt02_vehicle_simulator",
            "launch/vehicle_simulator.launch.xml",
            {"vesc_param_file": vesc_param_file},
        )
        actions.append(GroupAction([vehicle]))
    return actions


def generate_launch_description():
    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "map_path", default_value="/home/aw/autoware_data/maps/ishii_room_wide"
            ),
            DeclareLaunchArgument("vehicle_model", default_value="tt02_vehicle"),
            DeclareLaunchArgument("sensor_model", default_value="simple_sensor_kit"),
            DeclareLaunchArgument(
                "stop_outside_lane",
                default_value="true",
                choices=["true", "false"],
                description="stop before the vehicle footprint leaves the drivable area",
            ),
            DeclareLaunchArgument(
                "use_vehicle_interface",
                default_value="false",
                choices=["true", "false"],
                description="simulate the car with tt02_vehicle_interface and the nodes for the VESC",
            ),
            DeclareLaunchArgument(
                "vesc_param_file",
                default_value="",
                description="parameters of the VESC with use_vehicle_interface:=true "
                "(default: the file of tt02_vehicle_simulator)",
            ),
            OpaqueFunction(function=launch_setup),
        ]
    )
