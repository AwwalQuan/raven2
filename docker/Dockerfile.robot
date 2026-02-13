# Dockerfile for Raven 2 Robot Controller with Authentication
FROM ubuntu:20.04

# Avoid interactive prompts
ENV DEBIAN_FRONTEND=noninteractive

# Install ROS Noetic dependencies and setup
RUN apt-get update && apt-get install -y \
    curl \
    gnupg2 \
    lsb-release \
    ca-certificates \
    && rm -rf /var/lib/apt/lists/*

# Add ROS Noetic repository (using modern method)
RUN curl -sSL https://raw.githubusercontent.com/ros/rosdistro/master/ros.key -o /usr/share/keyrings/ros-archive-keyring.gpg && \
    echo "deb [arch=amd64,arm64,armhf signed-by=/usr/share/keyrings/ros-archive-keyring.gpg] http://packages.ros.org/ros/ubuntu focal main" | tee /etc/apt/sources.list.d/ros-noetic.list > /dev/null

# Install dependencies including ROS
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    libssl-dev \
    openssl \
    ros-noetic-desktop-full \
    python3-rosdep \
    python3-rosinstall \
    python3-rosinstall-generator \
    python3-wstool \
    && rm -rf /var/lib/apt/lists/*

# Set up ROS environment
RUN rosdep init || true

# Create workspace
WORKDIR /catkin_ws

# Copy source code
COPY . /catkin_ws/src/raven_2/

# Initialize ROS workspace
RUN /bin/bash -c "source /opt/ros/noetic/setup.bash && \
    cd /catkin_ws && \
    catkin_make"

# Create directory for device keys
RUN mkdir -p /etc/raven2 && \
    chmod 755 /etc/raven2

# Set up entrypoint
COPY docker/robot_entrypoint.sh /entrypoint.sh
RUN chmod +x /entrypoint.sh

# Expose network port
EXPOSE 36000/udp

# Set environment
ENV ROS_MASTER_URI=http://localhost:11311

ENTRYPOINT ["/entrypoint.sh"]
CMD ["rosrun", "raven_2", "r2_control"]

