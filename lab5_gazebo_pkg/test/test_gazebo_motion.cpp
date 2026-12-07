#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <csignal>
#include <memory>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

#include "geometry_msgs/msg/twist.hpp"
#include "nav_msgs/msg/odometry.hpp"
#include "rclcpp/rclcpp.hpp"

class GazeboMotionTestFixture : public ::testing::Test
{
protected:
  void SetUp() override
  {
    // Запускаємо Gazebo Sim у прихованому (headless) режимі (gui:=false) та ros_gz_bridge
    gz_pid_ = fork();
    ASSERT_GE(gz_pid_, 0) << "Не вдалося створити дочірній процес для Gazebo";

    if (gz_pid_ == 0) {
      setpgid(0, 0);
      execlp(
        "ros2", "ros2", "launch", "lab5_gazebo_pkg",
        "gazebo_sim.launch.py", "gui:=false", nullptr);
      _exit(1);
    }

    if (!rclcpp::ok()) {
      rclcpp::init(0, nullptr);
    }

    tester_node_ = std::make_shared<rclcpp::Node>("gazebo_motion_tester");
    cmd_pub_ = tester_node_->create_publisher<geometry_msgs::msg::Twist>("/cmd_vel", 10);
    odom_sub_ = tester_node_->create_subscription<nav_msgs::msg::Odometry>(
      "/odom", 10,
      [this](const nav_msgs::msg::Odometry::SharedPtr msg) {
        latest_x_ = msg->pose.pose.position.x;
        latest_sim_time_ =
          static_cast<double>(msg->header.stamp.sec) +
          static_cast<double>(msg->header.stamp.nanosec) * 1e-9;
        has_odom_ = true;
      });
  }

  void TearDown() override
  {
    odom_sub_.reset();
    cmd_pub_.reset();
    tester_node_.reset();

    if (rclcpp::ok()) {
      rclcpp::shutdown();
    }

    // Коректно завершуємо групу процесів Gazebo та мосту
    if (gz_pid_ > 0) {
      kill(-gz_pid_, SIGINT);
      int status = 0;
      waitpid(gz_pid_, &status, 0);
    }
  }

  pid_t gz_pid_{-1};
  std::shared_ptr<rclcpp::Node> tester_node_;
  rclcpp::Publisher<geometry_msgs::msg::Twist>::SharedPtr cmd_pub_;
  rclcpp::Subscription<nav_msgs::msg::Odometry>::SharedPtr odom_sub_;

  bool has_odom_{false};
  double latest_x_{0.0};
  double latest_sim_time_{0.0};
};

TEST_F(GazeboMotionTestFixture, RobotMovesForwardByExpectedDistanceInHeadlessMode)
{
  rclcpp::executors::SingleThreadedExecutor executor;
  executor.add_node(tester_node_);

  // 1. Чекаємо дані з /odom та встановлення DDS-з'єднання з ros_gz_bridge на /cmd_vel
  auto wall_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
  while ((!has_odom_ || cmd_pub_->get_subscription_count() == 0) &&
    std::chrono::steady_clock::now() < wall_deadline)
  {
    executor.spin_some();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  ASSERT_TRUE(has_odom_) << "Тайм-аут очікування даних одометрії з /odom";
  ASSERT_GT(cmd_pub_->get_subscription_count(), 0u) << "Міст ros_gz_bridge не підключився до /cmd_vel";

  // Прогріваємо міст нульовою швидкістю, щоб ініціалізувати канал Gazebo Transport до старту відліку
  geometry_msgs::msg::Twist zero_cmd;
  for (int i = 0; i < 6; ++i) {
    cmd_pub_->publish(zero_cmd);
    executor.spin_some();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }

  // Фіксуємо початкову позицію X та час симуляції перед початком руху
  const double x_init = latest_x_;
  const double t_start = latest_sim_time_;

  // 2. Публікуємо команду лінійної швидкості v = 0.2 м/с у /cmd_vel протягом 3.0 секунд
  geometry_msgs::msg::Twist move_cmd;
  move_cmd.linear.x = 0.2;

  while ((latest_sim_time_ - t_start) < 3.0) {
    cmd_pub_->publish(move_cmd);
    executor.spin_some();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  // Зупиняємо робота після завершення 3-секундного інтервалу
  cmd_pub_->publish(zero_cmd);
  for (int i = 0; i < 5; ++i) {
    executor.spin_some();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }

  // 3. Перевіряємо, що робот перемістився на 0.2 м/с * 3.0 с = 0.6 м з похибкою <= 0.05 м
  const double x_new = latest_x_;
  EXPECT_NEAR(x_new, x_init + 0.6, 0.05);
}

int main(int argc, char ** argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
