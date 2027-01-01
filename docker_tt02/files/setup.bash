# shellcheck shell=bash
# ROS environment of the TT-02 images
for _dir in "/opt/ros/${ROS_DISTRO}" /opt/autoware /opt/tt02_external /opt/tt02; do
    if [ -f "${_dir}/setup.bash" ]; then
        # shellcheck source=/dev/null
        source "${_dir}/setup.bash"
    fi
done
unset _dir
