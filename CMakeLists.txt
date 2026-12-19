# SPDX-License-Identifier: Apache-2.0
#
# espos-relay-board: relays on an ESP32 as Signal K switches. WiFi, config,
# the web UI, Signal K discovery, token and PUT, and signed OTA come from the
# espOS submodule (espos/); this project drives the relays.
#
# Build:  . <IDF in .idf-version>/export.sh
#         scripts/build.sh -B build-esp32 -DSDKCONFIG=build-esp32/sdkconfig -DIDF_TARGET=esp32 build
cmake_minimum_required(VERSION 3.22)

# espOS's default 4mb.csv: the LC-Relay boards carry 4 MB. A device keeps the
# table it was first flashed with; OTA never rewrites it.
include("${CMAKE_CURRENT_LIST_DIR}/espos/cmake/espos_project.cmake")
espos_project_prologue(NAME "relay-board")

project(relay_board)

# The committed espOS web UI -> LittleFS "storage" image. No Node step.
espos_project_ui_partition(NAME "relay-board")
