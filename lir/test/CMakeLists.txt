#
# Lir - The Message Broker
#
# Copyright (C) 2026 Tom Cully <mail@tomcully.com>
# Licensed under the GNU GPLv3 - see <https://www.gnu.org/licenses/gpl-3.0.html>
#

add_executable(lir_tests
  admin_client_routes_test.cpp
  admin_cluster_source_test.cpp
  admin_node_client_calls_test.cpp
  admin_node_routes_test.cpp
  admin_retained_routes_test.cpp
  auth_anonymous_test.cpp
  broker_client_ids_test.cpp
  broker_client_registry_test.cpp
  broker_delivery_test.cpp
  broker_late_data_test.cpp
  broker_link_test.cpp
  broker_retained_admin_test.cpp
  broker_majority_test.cpp
  broker_opening_test.cpp
  broker_retained_test.cpp
  client_test.cpp
  edge_admin_test.cpp
  edge_server_test.cpp
  edge_settings_test.cpp
  edge_test.cpp
  edge_websocket_test.cpp
  fuzz_smoke_test.cpp
  interop_mosquitto_test.cpp
  mqtt_packet_test.cpp
  mqtt_properties_test.cpp
  mqtt_topic_test.cpp
  mqtt_wire_test.cpp
  scenario_liveness_test.cpp
  system_views_test.cpp
  version_test.cpp
  # The fuzz targets, smoked by fuzz_smoke_test.cpp.
  ../fuzz/packet_fuzz.cpp
  ../fuzz/properties_fuzz.cpp
  ../fuzz/topic_fuzz.cpp
)
target_link_libraries(lir_tests PRIVATE lir lir_client dagda::test_fixtures dannan::testing GTest::gtest_main lir_warnings)
if(LIR_LUGH)
  target_sources(lir_tests PRIVATE auth_lugh_test.cpp)
  target_link_libraries(lir_tests PRIVATE lir_lugh)
endif()
target_compile_definitions(lir_tests PRIVATE LIR_FUZZ_CORPUS="${PROJECT_SOURCE_DIR}/lir/fuzz/corpus")
# Dannan's fixtures (temp_dir.h) write only inside Lir's build tree.
target_compile_definitions(lir_tests PRIVATE DANNAN_TEST_TEMP_ROOT="${PROJECT_BINARY_DIR}/test-tmp")

# A real MQTT client (the maintainer, 2026-11-20: "You will test with a real MQTT
# client"): the mosquitto command-line clients, required, never skipped.
find_program(LIR_MOSQUITTO_PUB mosquitto_pub REQUIRED)
find_program(LIR_MOSQUITTO_SUB mosquitto_sub REQUIRED)
target_compile_definitions(lir_tests PRIVATE LIR_MOSQUITTO_PUB="${LIR_MOSQUITTO_PUB}" LIR_MOSQUITTO_SUB="${LIR_MOSQUITTO_SUB}")
# Dannan's child-process fixture uses a pseudo-terminal: libutil on Linux.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_libraries(lir_tests PRIVATE util)
endif()
