cmake_minimum_required(VERSION 3.20.0)

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(upm_zephyr_project)

target_include_directories(app PRIVATE include)
target_sources(app PRIVATE
    src/main.c
    src/app/tracker_status.c
    src/app/eco.c
    src/app/power.c
    src/app/board_ui.c
    src/app/output.c
    src/telemetry/human_report.c
    src/telemetry/simu_frame.c
    src/build_checks.c
    src/drivers/light.c
    src/drivers/imu.c
    src/drivers/environment.c
    src/algorithms/imu_calibration.c
    src/algorithms/motion.c
    src/algorithms/estimator.c
    src/algorithms/statistics.c
    src/acquisition/acquisition.c
    src/acquisition/acquisition_imu.c
    src/acquisition/acquisition_light.c
    src/acquisition/acquisition_environment.c
    src/gps/gps.c
    src/gps/nmea.c
)

target_link_libraries(app PRIVATE m)
