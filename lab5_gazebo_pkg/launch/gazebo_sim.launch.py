import os
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument, IncludeLaunchDescription
from launch.conditions import IfCondition, UnlessCondition
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description():
    pkg_share = get_package_share_directory('lab5_gazebo_pkg')
    pkg_ros_gz_sim = get_package_share_directory('ros_gz_sim')
    world_file = os.path.join(pkg_share, 'worlds', 'diff_drive_world.sdf')

    gui_arg = DeclareLaunchArgument(
        'gui',
        default_value='false',
        description='Run Gazebo with GUI (true) or in headless server-only mode (false)'
    )
    gui = LaunchConfiguration('gui')

    # Запуск Gazebo у прихованому режимі (-s: server only, -r: run immediately)
    gz_sim_headless = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(pkg_ros_gz_sim, 'launch', 'gz_sim.launch.py')
        ),
        launch_arguments={'gz_args': f'-s -r {world_file}'}.items(),
        condition=UnlessCondition(gui)
    )

    # Запуск Gazebo з графічним інтерфейсом (якщо gui:=true)
    gz_sim_gui = IncludeLaunchDescription(
        PythonLaunchDescriptionSource(
            os.path.join(pkg_ros_gz_sim, 'launch', 'gz_sim.launch.py')
        ),
        launch_arguments={'gz_args': f'-r {world_file}'}.items(),
        condition=IfCondition(gui)
    )

    # Міст комунікації між ROS 2 та Gazebo (/cmd_vel та /odom)
    bridge = Node(
        package='ros_gz_bridge',
        executable='parameter_bridge',
        arguments=[
            '/cmd_vel@geometry_msgs/msg/Twist]gz.msgs.Twist',
            '/odom@nav_msgs/msg/Odometry[gz.msgs.Odometry'
        ],
        output='screen'
    )

    return LaunchDescription([
        gui_arg,
        gz_sim_headless,
        gz_sim_gui,
        bridge
    ])
