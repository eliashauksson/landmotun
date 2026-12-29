#!/bin/bash
# jet.sh NAME cruise shape_drag pull roll nose : builds sharp-NAME from today's flight with a jet's numbers
set -e
cd "$(dirname "$0")"; n=$1; mkdir -p $n/core; A=../app
cp $A/src/core/flight.cpp $n/flight.cpp; cp $A/src/core/flight.hpp $n/core/flight.hpp
set_() { sed -i -E "s|(constexpr double $1 = )[^;]+;|\1$2;|" $n/core/flight.hpp; grep -qF "$1 = $2;" $n/core/flight.hpp; }
if [ $n != small ]; then
set_ flight_mass_kg 12000.0; set_ flight_wing_m2 27.87; set_ flight_most_thrust_n 76300.0; set_ flight_full_power_w 1e12
set_ motor_at_start 0.5; set_ cruise_speed_m_s $2; set_ flight_shape_drag $3; set_ pull_load $4; set_ flight_lift_drag 0.12
set_ key_roll_rad_s "$5 * radians_per_degree"; fi
L=$A/build/release/src
for m in flight6 check; do g++ -std=c++20 -O2 -fopenmp -I$n -I$A/src $m.cpp $n/flight.cpp $L/session/liblm_session.a $L/detail/liblm_detail.a $L/io/liblm_io.a $L/sim/liblm_sim.a $L/core/liblm_core.a $A/build/release/third_party/stb/liblm_stb.a -o $n/$m; done
