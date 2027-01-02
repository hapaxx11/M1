# Host-side unit test build
#
# Builds and runs tests on the host (x86/x64) using the Unity test framework.
# Only pure-logic modules with no hardware dependencies are included.
#
# Usage:
#   cmake -B build-tests -S tests
#   cmake --build build-tests
#   ctest --test-dir build-tests --output-on-failure

cmake_minimum_required(VERSION 3.16)
project(m1_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# ------------------------------------------------------------------
# Options
# ------------------------------------------------------------------
option(ENABLE_SANITIZERS "Enable ASan + UBSan" ON)

# ------------------------------------------------------------------
# Sanitizers (ASan + UBSan) — catches memory bugs at test time
# Uses an INTERFACE library so flags are applied per-target, not globally.
# ------------------------------------------------------------------
if(ENABLE_SANITIZERS AND NOT MSVC)
    add_library(sanitizers INTERFACE)
    target_compile_options(sanitizers INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(sanitizers INTERFACE -fsanitize=address,undefined)
    message(STATUS "Address Sanitizer + UBSan enabled")
endif()

# Warnings (compiler-specific)
if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror=return-type)
endif()

# ------------------------------------------------------------------
# Unity test framework (vendored — single-file drop-in)
# ------------------------------------------------------------------
add_library(unity STATIC unity/unity.c stubs/freertos_stubs.c)
target_include_directories(unity PUBLIC unity ${CMAKE_CURRENT_SOURCE_DIR}/stubs)

# ------------------------------------------------------------------
# Source root
# ------------------------------------------------------------------
set(M1_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(STUBS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/stubs")

# ------------------------------------------------------------------
# Module under test: bit_util
# Pure functions — CRC, parity, byte manipulation. Zero dependencies.
# ------------------------------------------------------------------
add_executable(test_bit_util
    test_bit_util.c
    ${M1_ROOT}/m1_csrc/bit_util.c
)
target_include_directories(test_bit_util PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_bit_util PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_bit_util PRIVATE sanitizers)
endif()

add_executable(test_m1_float_format
    test_m1_float_format.c
    ${M1_ROOT}/m1_csrc/m1_float_format.c
)
target_include_directories(test_m1_float_format PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_m1_float_format PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_m1_float_format PRIVATE sanitizers)
endif()

# ------------------------------------------------------------------
# Module under test: m1_logdb_growth (header-only pure-logic buffer-growth
# decision extracted from m1_log_debug.c's m1_logdb_dyn_vsprintf())
# ------------------------------------------------------------------
add_executable(test_logdb_growth
    test_logdb_growth.c
)
target_include_directories(test_logdb_growth PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_logdb_growth PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_logdb_growth PRIVATE sanitizers)
endif()

# ------------------------------------------------------------------
# CTest registration
# ------------------------------------------------------------------
enable_testing()
add_test(NAME bit_util COMMAND test_bit_util)
add_test(NAME m1_float_format COMMAND test_m1_float_format)
add_test(NAME logdb_growth COMMAND test_logdb_growth)

# ------------------------------------------------------------------
# Module under test: battery percentage text width
#
# Regression guard for the battery indicator bug: u8g2_GetStrWidth() returns a
# wide u8g2_uint_t, and a narrower uint8_t would truncate widths above 255 px.
# ------------------------------------------------------------------
add_executable(test_battery_text_width
    test_battery_text_width.c
)
target_include_directories(test_battery_text_width PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Drivers/u8g2_csrc
)
target_link_libraries(test_battery_text_width PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_battery_text_width PRIVATE sanitizers)
endif()
add_test(NAME battery_text_width COMMAND test_battery_text_width)

# ------------------------------------------------------------------
# Module under test: m1_esp32_caps (parse payload + capability bits + AT+CMD? parser)
#
# Tests the static-inline helpers in m1_esp32_caps.h which have zero hardware
# dependencies:
#   - m1_esp32_caps_parse_payload(): raw bytes → M1_ESP32_CAP_* bitmap + fw_name
#   - m1_esp32_caps_parse_at_cmd_list(): AT+CMD? response → M1_ESP32_CAP_* bits
#   - m1_esp32_caps_at_cmd_response_valid(): sanity-checks the AT+CMD? response
# No firmware source file is compiled — only the header is exercised.
# Verifies:
#   - Valid SiN360 payload parses correctly via binary path
#   - Short / wrong-proto-version payloads are rejected
#   - fw_name is always null-terminated
#   - All cap bit constants are unique powers-of-two
#   - Composite profile macros contain the expected bit sets
#   - Bitmap is decoded little-endian
#   - AT+CMD? response parsing: stock/bedge-dag/neddy299 responses,
#     quoted-substring anchoring, empty/NULL inputs, unordered commands,
#     validity detector
# ------------------------------------------------------------------
add_executable(test_esp32_caps
    test_esp32_caps.c
)
target_include_directories(test_esp32_caps PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_caps PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_caps PRIVATE sanitizers)
endif()
add_test(NAME esp32_caps COMMAND test_esp32_caps)

# ------------------------------------------------------------------
# Module under test: esp32_feature_map (feature classifier)
#
# Pure-logic module: given a capability bitmap (uint64_t), classifies
# which firmware features are available and identifies the firmware class
# (SiN360 vs. AT).  Zero HAL / RTOS / display dependencies.
# Verifies:
#   - esp32_feature_required_caps(): each feature ID maps to correct M1_ESP32_CAP_* bit
#   - esp32_feature_label(): non-empty labels for all valid feature IDs
#   - esp32_feature_supported(): zero bitmap, all-ones, exact-required, missing-bit
#   - esp32_firmware_is_sin360(): SiN360 profile, AT profile, edge bitmaps
#   - ESP32_FEATURE_COUNT equals the current table size (regression guard)
# ------------------------------------------------------------------
add_executable(test_esp32_feature_map
    test_esp32_feature_map.c
    ${M1_ROOT}/m1_csrc/esp32_feature_map.c
)
target_include_directories(test_esp32_feature_map PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_feature_map PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_feature_map PRIVATE sanitizers)
endif()
add_test(NAME esp32_feature_map COMMAND test_esp32_feature_map)

# ------------------------------------------------------------------
# Module under test: m1_esp32_rpc (CD3 M1_RPC compatibility layer)
#
# Reusable M1_RPC client + transport classifier.  The SPI-HD transport
# (spi_AT_send_recv_bin) and capability cache (m1_esp32_caps_get_bitmap) are
# stubbed in the test so the pure request/response + framing logic runs on the
# host.  Verifies:
#   - m1_esp32_rpc_call(): REQ build -> RESP/NAK decode, payload copy/truncation,
#     transport failure, msg_id mismatch, oversize-request guard
#   - m1_esp32_rpc_decode_resp(): bad magic/CRC/short-buffer, empty-NAK status
#   - esp32_firmware_transport() / m1_esp32_active_transport(): NONE / RPC (brain
#     CD3) / BINARY_SPI (SiN360) / AT (generic AT + legacy CD3-AT) classification
# ------------------------------------------------------------------
add_executable(test_esp32_rpc
    test_esp32_rpc.c
    ${M1_ROOT}/m1_csrc/m1_esp32_rpc.c
    ${M1_ROOT}/m1_csrc/esp32_feature_map.c
)
target_include_directories(test_esp32_rpc PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_rpc PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_rpc PRIVATE sanitizers)
endif()
add_test(NAME esp32_rpc COMMAND test_esp32_rpc)

# ------------------------------------------------------------------
# Module under test: m1_esp32_native (MtkCore "Native M1 SPI v1" transport)
#
# Pure-logic frame codec + client for the canonical native transport (magic
# "M1S1", 1024-byte cells, 40-byte header, CRC32C, service+opcode addressing,
# fragment reassembly, paginated GET_CAPABILITIES).  The 1024-byte SPI exchange
# primitive is injected as a fake canned-cell queue, so the HELLO handshake and
# request/response reassembly run entirely on the host.  Verifies:
#   - mtk_crc32c(): anchored to the CRC-32C/iSCSI check value (0xE3069283)
#   - header serialize/parse at exact little-endian byte offsets
#   - cell build/verify: zero-padding, bad magic/version/flags/CRC/length
#   - fragment reassembly: multi-cell assembly, offset-gap / BUSY / ceiling
#   - PING / GET_API_IDENTITY / GET_CAPABILITIES payload decoders + pagination
#   - mtk_native_call(): single + multi-cell response, NAK status, timeout,
#     transport error, uncorrelated-cell skipping; HELLO handshake ok/timeout
# ------------------------------------------------------------------
add_executable(test_esp32_native
    test_esp32_native.c
    ${M1_ROOT}/m1_csrc/m1_esp32_native.c
)
target_include_directories(test_esp32_native PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_native PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_native PRIVATE sanitizers)
endif()
add_test(NAME esp32_native COMMAND test_esp32_native)

# ------------------------------------------------------------------
# Module under test: wifi_pcapng (pure-logic PCAPNG + radiotap encoder)
#
# The file-format half of MonstaShark-equivalent WiFi capture: turns raw
# 802.11 frames + per-frame RSSI/channel into a Wireshark-openable PCAPNG byte
# stream (SHB/IDB/EPB blocks, LINKTYPE_IEEE802_11_RADIOTAP).  Verifies:
#   - channel->frequency mapping and the fixed radiotap header layout
#   - SHB / IDB / EPB little-endian byte offsets, trailers and 32-bit padding
#   - wifi_pcapng_build_epb_radiotap() radiotap+frame assembly + bounds checks
# ------------------------------------------------------------------
add_executable(test_wifi_pcapng
    test_wifi_pcapng.c
    ${M1_ROOT}/m1_csrc/wifi_pcapng.c
)
target_include_directories(test_wifi_pcapng PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_pcapng PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_pcapng PRIVATE sanitizers)
endif()
add_test(NAME wifi_pcapng COMMAND test_wifi_pcapng)

# ------------------------------------------------------------------
# Module under test: m1_esp32_capture (Native M1 SPI v1 CAPTURE service)
#
# Codec + client driver for MonstaShark-equivalent 802.11 capture over the
# native transport (service 0x0004).  The 1024-byte SPI exchange primitive is
# injected as a fake canned-cell queue, so START / POLL_READ / STOP run on the
# host.  Verifies:
#   - CAPTURE_START / POLL_READ / STOP request body byte layouts
#   - START token + POLL_READ record parsers (EMPTY / RECORD / MALFORMED)
#   - the GET_CAPABILITIES capability gate for CAPTURE_START
#   - record->EPB (radiotap) PCAPNG glue
#   - the mtk_capture_start/poll/stop driver over mtk_native_call()
# ------------------------------------------------------------------
add_executable(test_esp32_capture
    test_esp32_capture.c
    ${M1_ROOT}/m1_csrc/m1_esp32_capture.c
    ${M1_ROOT}/m1_csrc/m1_esp32_native.c
    ${M1_ROOT}/m1_csrc/wifi_pcapng.c
)
target_include_directories(test_esp32_capture PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_capture PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_capture PRIVATE sanitizers)
endif()
add_test(NAME esp32_capture COMMAND test_esp32_capture)

# ------------------------------------------------------------------
# Module under test: m1_pcap_capture (SD PCAPNG capture session)
#
# On-target glue that streams the pure-logic PCAPNG blocks (wifi_pcapng.c) to a
# FatFS file, one radiotap EPB per raw 802.11 frame, for the WiFi sniffers.
# FatFS calls run through the stdio-backed stub (stubs/ff.h), so the whole
# on-SD byte layout is validated by reading the produced file back.  Verifies:
#   - the capture/sniffNNN.pcapng filename formatter + bounds
#   - SHB/IDB header + per-frame radiotap EPB layout round-trip
#   - snap-length truncation (captured vs original length)
#   - closed-session and auto-index open behaviour
# ------------------------------------------------------------------
add_executable(test_pcap_capture
    test_pcap_capture.c
    ${M1_ROOT}/m1_csrc/m1_pcap_capture.c
    ${M1_ROOT}/m1_csrc/wifi_pcapng.c
)
target_include_directories(test_pcap_capture PRIVATE
    ${M1_ROOT}/m1_csrc
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
)
target_link_libraries(test_pcap_capture PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pcap_capture PRIVATE sanitizers)
endif()
add_test(NAME pcap_capture COMMAND test_pcap_capture)

# ------------------------------------------------------------------
# Module under test: m1_esp32_rpc_features (per-feature M1_RPC action layer)
#
# Builds on the m1_esp32_rpc client to provide one action wrapper per
# WiFi / BLE / 802.15.4 feature plus the feature -> opcode map.  The SPI-HD
# transport is stubbed with a fake that captures the outgoing REQ frame and
# replays a canned RESP/NAK, so every wrapper runs on the host.  Verifies:
#   - esp32_feature_rpc_opcode(): known mappings, unmapped features, out-of-range
#   - trigger / scalar / struct payload encoders build the right opcode + bytes
#   - wifi_scan / zb_sniff_get response decoders (count, cap-to-max, NAK)
#   - argument validation + NAK / transport-failure propagation
# ------------------------------------------------------------------
add_executable(test_esp32_rpc_features
    test_esp32_rpc_features.c
    ${M1_ROOT}/m1_csrc/m1_esp32_rpc_features.c
    ${M1_ROOT}/m1_csrc/m1_esp32_rpc.c
    ${M1_ROOT}/m1_csrc/esp32_feature_map.c
)
target_include_directories(test_esp32_rpc_features PRIVATE
    ${M1_ROOT}/m1_csrc
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
)
target_link_libraries(test_esp32_rpc_features PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_rpc_features PRIVATE sanitizers)
endif()
add_test(NAME esp32_rpc_features COMMAND test_esp32_rpc_features)

# ------------------------------------------------------------------
# Module under test: native CD3 streaming HTTP client. Fake RPC responses
# exercise release JSON, binary SD downloads, error mapping, and cleanup.
# ------------------------------------------------------------------
add_executable(test_esp32_rpc_http
    test_esp32_rpc_http.c
    ${M1_ROOT}/m1_csrc/m1_esp32_rpc_http.c
    ${M1_ROOT}/m1_csrc/m1_esp32_rpc.c
    ${M1_ROOT}/m1_csrc/esp32_feature_map.c
)
target_include_directories(test_esp32_rpc_http PRIVATE
    ${M1_ROOT}/m1_csrc
    ${CMAKE_CURRENT_SOURCE_DIR}/stubs
)
target_link_libraries(test_esp32_rpc_http PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_rpc_http PRIVATE sanitizers)
endif()
add_test(NAME esp32_rpc_http COMMAND test_esp32_rpc_http)

# ------------------------------------------------------------------
# Module under test: m1_esp32_m1link (full-duplex "M1 Link" transport helper)
#
# The pure framing/pipelining logic of the 512-byte full-duplex spi_slave
# transport used by the native brain CD3 firmware.  A fake single-transaction
# exchange primitive replays a scripted queue of slave frames so the helper's
# request/poll loop runs on the host.  Verifies:
#   - reply pipelined onto a later transaction (poll loop + IDLE fillers)
#   - IDLE / EVENT / wrong-msg_id frames are skipped
#   - multi-FRAG responses are reassembled into a single decodable RESP
#   - NAK frames are matched and surfaced via decode_resp
#   - poll-budget timeout, transport-error propagation, argument validation
# ------------------------------------------------------------------
add_executable(test_esp32_m1link
    test_esp32_m1link.c
    ${M1_ROOT}/m1_csrc/m1_esp32_rpc.c
    ${M1_ROOT}/m1_csrc/esp32_feature_map.c
)
target_include_directories(test_esp32_m1link PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_m1link PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_m1link PRIVATE sanitizers)
endif()
add_test(NAME esp32_m1link COMMAND test_esp32_m1link)

# ------------------------------------------------------------------
# Module under test: battery_soc_estimate
# Pure piecewise-linear voltage → SoC mapping. Zero hardware deps.
# Bug context: "Asian M1" fuel gauge reports 0% SoC while device is
# still functional; voltage-based correction provides a realistic floor.
# ------------------------------------------------------------------
add_executable(test_battery_soc
    test_battery_soc.c
    ${M1_ROOT}/Battery/battery_soc_estimate.c
)
target_include_directories(test_battery_soc PRIVATE
    ${M1_ROOT}/Battery
)
target_link_libraries(test_battery_soc PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_battery_soc PRIVATE sanitizers)
endif()
add_test(NAME battery_soc COMMAND test_battery_soc)

# ------------------------------------------------------------------
# Module under test: BLE spam packet-count helper
# Pure helper verifies the Google Fast Pair "All" cycle advert count
# stays aligned with the UI packet counter.
# ------------------------------------------------------------------
add_executable(test_bt_spam_counts
    test_bt_spam_counts.c
)
target_include_directories(test_bt_spam_counts PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_bt_spam_counts PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_bt_spam_counts PRIVATE sanitizers)
endif()
add_test(NAME bt_spam_counts COMMAND test_bt_spam_counts)

# ------------------------------------------------------------------
# Module under test: pure BLE signal-finder target matching and RSSI strength
# ------------------------------------------------------------------
add_executable(test_ble_signal_finder
    test_ble_signal_finder.c
)
target_include_directories(test_ble_signal_finder PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_ble_signal_finder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ble_signal_finder PRIVATE sanitizers)
endif()
add_test(NAME ble_signal_finder COMMAND test_ble_signal_finder)

# ------------------------------------------------------------------
# Module under test: pure BLE detector name and advertisement signatures
# ------------------------------------------------------------------
add_executable(test_ble_detector
    test_ble_detector.c
)
target_include_directories(test_ble_detector PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_ble_detector PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ble_detector PRIVATE sanitizers)
endif()
add_test(NAME ble_detector COMMAND test_ble_detector)

add_executable(test_ble_findmy
    test_ble_findmy.c
    ${M1_ROOT}/m1_csrc/ble_findmy.c
)
target_include_directories(test_ble_findmy PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_ble_findmy PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ble_findmy PRIVATE sanitizers)
endif()
add_test(NAME ble_findmy COMMAND test_ble_findmy)

add_executable(test_wifi_pmkid_capture
    test_wifi_pmkid_capture.c
    ${M1_ROOT}/m1_csrc/wifi_pmkid_capture.c
)
target_include_directories(test_wifi_pmkid_capture PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_pmkid_capture PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_pmkid_capture PRIVATE sanitizers)
endif()
add_test(NAME wifi_pmkid_capture COMMAND test_wifi_pmkid_capture)

add_executable(test_esp32_ota_route
    test_esp32_ota_route.c
    ${M1_ROOT}/m1_csrc/esp32_ota_route.c
)
target_include_directories(test_esp32_ota_route PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_ota_route PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_ota_route PRIVATE sanitizers)
endif()
add_test(NAME esp32_ota_route COMMAND test_esp32_ota_route)

# ------------------------------------------------------------------
# Module under test: bq27421_init pure-logic helpers
#
# Regression for v0.9.0.166 crash: bq27421_init() entered the full
# CFGUPDATE path for the first time (taper rate change + new
# DEFAULT_DESIGN_CAP check), revealing two bugs:
#   1. Checksum comparison casts the wrong operand, always returning
#      false even when the block write succeeded.
#   2. BQ27421 left in CFGUPMODE indefinitely on the false-return path.
#
# The test does NOT link against m1_bq27421.c (too many I2C/HAL deps).
# It tests only the static inline pure helpers declared in m1_bq27421.h.
# ------------------------------------------------------------------
add_executable(test_bq27421_init
    test_bq27421_init.c
)
target_include_directories(test_bq27421_init PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_bq27421_init PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_bq27421_init PRIVATE sanitizers)
endif()
add_test(NAME bq27421_init COMMAND test_bq27421_init)

# ------------------------------------------------------------------
# Module under test: watchdog boot-loop backup-domain guard
# Pure helper logic in m1_watchdog_boot_loop.h; verifies stale-signature
# invalidation of DR2 counter and threshold behavior.
# ------------------------------------------------------------------
add_executable(test_watchdog_boot_loop
    test_watchdog_boot_loop.c
)
target_include_directories(test_watchdog_boot_loop PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_watchdog_boot_loop PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_watchdog_boot_loop PRIVATE sanitizers)
endif()
add_test(NAME watchdog_boot_loop COMMAND test_watchdog_boot_loop)

# ------------------------------------------------------------------
# Module under test: watchdog per-task report decision
# Pure helper logic in m1_watchdog_decision.h; verifies OK/suspended/failure
# classification used by m1_wdt_system_check() (decision now made INSIDE the
# critical section, with logging/failure-handler moved OUTSIDE it).
# ------------------------------------------------------------------
add_executable(test_watchdog_decision
    test_watchdog_decision.c
)
target_include_directories(test_watchdog_decision PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_compile_definitions(test_watchdog_decision PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_watchdog_decision PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_watchdog_decision PRIVATE sanitizers)
endif()
add_test(NAME watchdog_decision COMMAND test_watchdog_decision)

# ------------------------------------------------------------------
# Module under test: m1_rfid_watchdog
#
# Regression coverage for the pet-scan watchdog kick decision: sustained
# message processing requires a direct kick, while idle iterations do not.
# ------------------------------------------------------------------
add_executable(test_rfid_watchdog
    test_rfid_watchdog.c
)
target_include_directories(test_rfid_watchdog PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rfid_watchdog PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rfid_watchdog PRIVATE sanitizers)
endif()
add_test(NAME rfid_watchdog COMMAND test_rfid_watchdog)

# ------------------------------------------------------------------
# Module under test: SD detection task self-heal decision
# Pure helper logic in m1_sdcard_selfheal.h; verifies the bounded SD
# detection task only re-drives recovery for a physically-present card
# stuck at SD_access_NotReady with no event already queued, and never for
# a removed card or the intentional SD_access_UnMounted USB-storage state.
# ------------------------------------------------------------------
add_executable(test_sdcard_selfheal
    test_sdcard_selfheal.c
)
target_include_directories(test_sdcard_selfheal PRIVATE
    ${STUBS_DIR}            # minimal m1_sdcard.h enum stub
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_sdcard_selfheal PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_sdcard_selfheal PRIVATE sanitizers)
endif()
add_test(NAME sdcard_selfheal COMMAND test_sdcard_selfheal)

# ------------------------------------------------------------------
# Module under test: RPC USB session epoch decision (C3.154)
# Pure helper logic in m1_rpc_usb_epoch.h; verifies that a host-side USB
# bus reset/disconnect (re-enumeration without an MCU reboot) discards ONLY
# stale old-session deferred-command / partial-file-write state, and never
# a command that legitimately arrived in the new session.
# ------------------------------------------------------------------
add_executable(test_rpc_usb_epoch
    test_rpc_usb_epoch.c
)
target_include_directories(test_rpc_usb_epoch PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rpc_usb_epoch PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_usb_epoch PRIVATE sanitizers)
endif()
add_test(NAME rpc_usb_epoch COMMAND test_rpc_usb_epoch)

# ------------------------------------------------------------------
# Module under test: RPC GPIO/I2C scan request and response encoding.
# Pure protocol helpers; hardware scanning remains in the HAL-backed drivers.
# ------------------------------------------------------------------
add_executable(test_rpc_scan_protocol
    test_rpc_scan_protocol.c
)
target_include_directories(test_rpc_scan_protocol PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rpc_scan_protocol PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_scan_protocol PRIVATE sanitizers)
endif()
add_test(NAME rpc_scan_protocol COMMAND test_rpc_scan_protocol)

# ------------------------------------------------------------------
# Module under test: RPC transport routing/admission decisions.
# ------------------------------------------------------------------
add_executable(test_rpc_transport
    test_rpc_transport.c
)
target_include_directories(test_rpc_transport PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rpc_transport PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_transport PRIVATE sanitizers)
endif()
add_test(NAME rpc_transport COMMAND test_rpc_transport)

add_executable(test_rpc_stream_state
    test_rpc_stream_state.c
)
target_include_directories(test_rpc_stream_state PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_compile_definitions(test_rpc_stream_state PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_rpc_stream_state PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_stream_state PRIVATE sanitizers)
endif()
add_test(NAME rpc_stream_state COMMAND test_rpc_stream_state)

add_executable(test_rpc_file_list
    test_rpc_file_list.c
)
target_include_directories(test_rpc_file_list PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rpc_file_list PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_file_list PRIVATE sanitizers)
endif()
add_test(NAME rpc_file_list COMMAND test_rpc_file_list)

add_executable(test_sys_init_stack
    test_sys_init_stack.c
)
target_compile_definitions(test_sys_init_stack PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_sys_init_stack PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_sys_init_stack PRIVATE sanitizers)
endif()
add_test(NAME sys_init_stack COMMAND test_sys_init_stack)

# ------------------------------------------------------------------
# Module under test: persistent ESP32 background-owner decisions.
# ------------------------------------------------------------------
add_executable(test_esp32_bg_ownership
    test_esp32_bg_ownership.c
)
target_include_directories(test_esp32_bg_ownership PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_bg_ownership PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_bg_ownership PRIVATE sanitizers)
endif()
add_test(NAME esp32_bg_ownership COMMAND test_esp32_bg_ownership)

# ------------------------------------------------------------------
# Module under test: m1_json_mini
# Pure JSON parser — no hardware dependencies at all.
# Bug context: OTA firmware download always returned "No releases found"
# because the JSON parser had to handle GitHub API response format.
# ------------------------------------------------------------------
add_executable(test_json_mini
    test_json_mini.c
    ${M1_ROOT}/m1_csrc/m1_json_mini.c
)
target_include_directories(test_json_mini PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_json_mini PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_json_mini PRIVATE sanitizers)
endif()
add_test(NAME json_mini COMMAND test_json_mini)

# ------------------------------------------------------------------
# Module under test: flipper_subghz (preset + freq parsers)
# Stubs needed: m1_io_defs.h, m1_ring_buffer.h, stm32h5xx_hal.h, ff.h
# Bug context: 2FSK replay at all frequencies — case-insensitive preset
# matching was missing; ASK presets were unrecognized.
# ------------------------------------------------------------------
add_executable(test_flipper_subghz
    test_flipper_subghz.c
    ${M1_ROOT}/m1_csrc/flipper_subghz.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${M1_ROOT}/m1_csrc/subghz_saved_capture.c
    ${M1_ROOT}/Sub_Ghz/subghz_modem_profile.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v6.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v2_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_arf.c
    ${M1_ROOT}/Sub_Ghz/subghz_datsun_lada.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_rolling.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${M1_ROOT}/Sub_Ghz/subghz_alps_fwb1u545.c
    ${M1_ROOT}/Sub_Ghz/subghz_astrostart_2000.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_audiovox_pro_oe3b.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_toyota_foxfw.c
    ${M1_ROOT}/Sub_Ghz/subghz_audi_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_cas3.c
    ${M1_ROOT}/Sub_Ghz/subghz_suzuki_ts002.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/Sub_Ghz/subghz_saved_match.c
    ${STUBS_DIR}/fatfs_dir_posix.c
)
target_include_directories(test_flipper_subghz PRIVATE
    ${STUBS_DIR}            # ff.h, m1_io_defs.h, m1_ring_buffer.h stubs
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_flipper_subghz PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flipper_subghz PRIVATE sanitizers)
endif()
add_test(NAME flipper_subghz COMMAND test_flipper_subghz)

# ------------------------------------------------------------------
# Module under test: flipper_file (hex/int32 parsers + kv parser)
# Stubs needed: ff.h (FatFS types only — no actual I/O in test)
# Bug context: Flipper .sub/.rfid/.nfc/.ir file import had parsing
# edge cases with hex bytes, negative raw data values, whitespace.
# ------------------------------------------------------------------
add_executable(test_flipper_file
    test_flipper_file.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
)
target_include_directories(test_flipper_file PRIVATE
    ${STUBS_DIR}            # ff.h stub
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_flipper_file PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flipper_file PRIVATE sanitizers)
endif()
add_test(NAME flipper_file COMMAND test_flipper_file)

# ------------------------------------------------------------------
# Module under test: subghz_raw_capture_alloc
# Pure allocation-probe helper for Read Raw capture startup.
# Bug context: the capture ring buffer could greedily consume heap,
# leaving no room for the SD writer and causing "Record failed" even
# with a valid SD card.
# ------------------------------------------------------------------
add_executable(test_subghz_raw_capture_alloc
    test_subghz_raw_capture_alloc.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_capture_alloc.c
)
target_include_directories(test_subghz_raw_capture_alloc PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_raw_capture_alloc PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_raw_capture_alloc PRIVATE sanitizers)
endif()
add_test(NAME subghz_raw_capture_alloc COMMAND test_subghz_raw_capture_alloc)

# ------------------------------------------------------------------
# Module under test: subghz_read_raw_status
# Pure-logic mapping from a Read Raw start-error code to its on-screen
# status line.  Bug context (#610): a heap shortage (SD write-buffer
# alloc) and a genuine SD/FatFs fault both showed "SD card error",
# making field reports ambiguous.  These tests pin three distinct
# messages so the cause stays visible on-device.
# ------------------------------------------------------------------
add_executable(test_subghz_read_raw_status
    test_subghz_read_raw_status.c
    ${M1_ROOT}/Sub_Ghz/subghz_read_raw_status.c
)
target_include_directories(test_subghz_read_raw_status PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_read_raw_status PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_read_raw_status PRIVATE sanitizers)
endif()
add_test(NAME subghz_read_raw_status COMMAND test_subghz_read_raw_status)

# ------------------------------------------------------------------
# Module under test: m1_subghz_read_raw_state.h — TX repeat-mode helpers
# Covers subghz_raw_tx_should_repeat(), subghz_read_raw_state_is_tx(),
# subghz_read_raw_state_to_repeat(), and repeat-mode toggle logic.
# Pure inline helpers; no firmware .c file needed.
# ------------------------------------------------------------------
add_executable(test_subghz_tx_repeat_mode
    test_subghz_tx_repeat_mode.c
)
target_include_directories(test_subghz_tx_repeat_mode PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_tx_repeat_mode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_tx_repeat_mode PRIVATE sanitizers)
endif()
add_test(NAME subghz_tx_repeat_mode COMMAND test_subghz_tx_repeat_mode)

# ------------------------------------------------------------------
# Module under test: Sub_Ghz/subghz_rssi_bar.inc — RSSI geometry helper
# Tests subghz_rssi_fill_w() boundary values, clamping, and linear
# mapping.  Header-only; no firmware .c file needed.
# ------------------------------------------------------------------
add_executable(test_subghz_rssi
    test_subghz_rssi.c
)
target_include_directories(test_subghz_rssi PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_rssi PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_rssi PRIVATE sanitizers)
endif()
add_test(NAME subghz_rssi COMMAND test_subghz_rssi)

# ------------------------------------------------------------------
# Source invariant: ESP32 transport must be quiesced around Sub-GHz.
# Bug context: SiN360 ESP32 tools can leave SPI3/EXTI active; Sub-GHz
# Read/Read Raw depend on timing-sensitive SI4463/TIM1 capture.
# ------------------------------------------------------------------
add_executable(test_esp32_subghz_lifecycle
    test_esp32_subghz_lifecycle.c
)
target_compile_definitions(test_esp32_subghz_lifecycle PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_esp32_subghz_lifecycle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_subghz_lifecycle PRIVATE sanitizers)
endif()
add_test(NAME esp32_subghz_lifecycle COMMAND test_esp32_subghz_lifecycle)

# ------------------------------------------------------------------
# Source invariant: submenu model widget rollout.
# All BT, Settings, NFC, and WiFi scene menus must use m1_submenu_event
# + m1_submenu_draw (shared widget) and must NOT call m1_scene_menu_event
# (raw sel/scroll pair API).
# ------------------------------------------------------------------
add_executable(test_submenu_widget_rollout
    test_submenu_widget_rollout.c
)
target_compile_definitions(test_submenu_widget_rollout PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_submenu_widget_rollout PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_submenu_widget_rollout PRIVATE sanitizers)
endif()
add_test(NAME submenu_widget_rollout COMMAND test_submenu_widget_rollout)

add_executable(test_visual_ux
    test_visual_ux.c
    ${M1_ROOT}/m1_csrc/m1_display_data.c
)
target_compile_definitions(test_visual_ux PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_visual_ux PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_visual_ux PRIVATE sanitizers)
endif()
add_test(NAME visual_ux COMMAND test_visual_ux)

# ------------------------------------------------------------------
# Source invariant: esp32_main_deinit() releases all heap held by the
# legacy AT-over-SPI plumbing (task stack, trans_data, stream buffer,
# semaphores, device handle).
# Bug context: Sub-GHz Read Raw failed after any ESP32-dependent feature
# (Bad-BT, Zigbee scan, FW update) because esp32_main_init() allocated
# ~17 KB that was never freed, leaving insufficient heap for the 128 KB
# capture buffer + 28 KB SD-writer reserve.
# ------------------------------------------------------------------
add_executable(test_esp32_main_deinit_releases_legacy_task
    test_esp32_main_deinit_releases_legacy_task.c
)
target_compile_definitions(test_esp32_main_deinit_releases_legacy_task PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_esp32_main_deinit_releases_legacy_task PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_main_deinit_releases_legacy_task PRIVATE sanitizers)
endif()
add_test(NAME esp32_main_deinit_releases_legacy_task
    COMMAND test_esp32_main_deinit_releases_legacy_task)

# ------------------------------------------------------------------
# Source invariant: issue #719 Phase 1 — the brain-CD3 M1_RPC probe runs
# before the host AT task is started, and m1link_hal_xfer() takes the shared
# SPI3 mutex so it can never race spi_trans_control_task on SPI3.
# ------------------------------------------------------------------
add_executable(test_esp32_probe_ordering
    test_esp32_probe_ordering.c
)
target_compile_definitions(test_esp32_probe_ordering PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_esp32_probe_ordering PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_probe_ordering PRIVATE sanitizers)
endif()
add_test(NAME esp32_probe_ordering COMMAND test_esp32_probe_ordering)

# ------------------------------------------------------------------
# Source invariants: M1 Link SPI mutex must be created before first use
# (CD3 brain RPC regression — every transfer failed with the mutex NULL),
# and ESP32 probe-path waits must yield instead of busy-spinning in
# HAL_Delay (Bluetooth Direct boot freeze / watchdog starvation).
# ------------------------------------------------------------------
add_executable(test_esp32_link_lock_yield
    test_esp32_link_lock_yield.c
)
target_compile_definitions(test_esp32_link_lock_yield PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_esp32_link_lock_yield PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_link_lock_yield PRIVATE sanitizers)
endif()
add_test(NAME esp32_link_lock_yield COMMAND test_esp32_link_lock_yield)

# ------------------------------------------------------------------
# Module under test: wifi_scan_wait (brain-CD3 async scan wait decision)
# Pure header-only logic (wifi_scan_wait_decide) plus source invariants
# for the orphaned-job use-after-free guard in wifi_do_scan().
# ------------------------------------------------------------------
add_executable(test_wifi_scan_wait
    test_wifi_scan_wait.c
)
target_compile_definitions(test_wifi_scan_wait PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_include_directories(test_wifi_scan_wait PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_scan_wait PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_scan_wait PRIVATE sanitizers)
endif()
add_test(NAME wifi_scan_wait COMMAND test_wifi_scan_wait)

# ------------------------------------------------------------------
# Module under test: subghz_protocol_registry (lookup functions)
# Stubs needed: all decoder functions + HAL stubs
# Bug context: .sub file replay used fragile strstr() chains —
# Cham_Code, Marantec24, and all new static protocols were missed.
# Also links subghz_freq_presets.c so the registry test can verify
# that every protocol's band flags match the available freq presets.
# ------------------------------------------------------------------
add_executable(test_subghz_registry
    test_subghz_registry.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_registry.c
    ${M1_ROOT}/Sub_Ghz/subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
    ${M1_ROOT}/Sub_Ghz/subghz_signal_format.c
    ${M1_ROOT}/Sub_Ghz/subghz_signal_fields.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_princeton_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_came_atomo.c
    ${M1_ROOT}/Sub_Ghz/subghz_alutech_at_4n.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
    ${STUBS_DIR}/subghz_decode_stubs.c
)
target_include_directories(test_subghz_registry PRIVATE
    ${STUBS_DIR}            # HAL/FatFS stubs
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_registry PRIVATE unity)
target_compile_definitions(test_subghz_registry PRIVATE
    SUBGHZ_SIGNAL_FORMAT_REAL M1_TEST_REAL_PRINCETON_DECODE)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_registry PRIVATE sanitizers)
endif()
add_test(NAME subghz_registry COMMAND test_subghz_registry)

# ------------------------------------------------------------------
# Module under test: subghz_protocol_registry filtering helpers
# Pure-logic subset of the registry: modulation and frequency masks
# used by the Config scene to restrict choices to protocol-supported
# combinations.  Links the same registry + stubs as test_subghz_registry.
# ------------------------------------------------------------------
add_executable(test_subghz_registry_filter
    test_subghz_registry_filter.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_registry.c
    ${M1_ROOT}/Sub_Ghz/subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
    ${STUBS_DIR}/subghz_decode_stubs.c
)
target_include_directories(test_subghz_registry_filter PRIVATE
    ${STUBS_DIR}            # HAL/FatFS stubs
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_registry_filter PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_registry_filter PRIVATE sanitizers)
endif()
add_test(NAME subghz_registry_filter COMMAND test_subghz_registry_filter)

# ------------------------------------------------------------------
# Module under test: subghz_config_cycle (Config scene cycling logic)
# Pure mask-based cycling/wraparound helper extracted from
# m1_subghz_scene_config.c so unfiltered cycling, wraparound, and
# modulation-mask transitions can be regression-tested on the host.
# ------------------------------------------------------------------
add_executable(test_subghz_config_cycle
    test_subghz_config_cycle.c
    ${M1_ROOT}/m1_csrc/subghz_config_cycle.c
)
target_include_directories(test_subghz_config_cycle PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_config_cycle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_config_cycle PRIVATE sanitizers)
endif()
add_test(NAME subghz_config_cycle COMMAND test_subghz_config_cycle)

# ------------------------------------------------------------------
# Module under test: subghz_freq_presets
# Pure data — no HAL or RTOS dependencies; links nothing but the
# preset table itself.  Enforces structural invariants (count,
# sort order, range, no duplicates) and regression guards for
# specific frequencies (319.5 MHz, 315.0 MHz, 433.92 MHz, 868.35 MHz).
# Bug context: 319.5 MHz (Magellan/GE NA) was missing, causing
# M1 to receive nothing when Flipper emulated Magellan .sub files.
# ------------------------------------------------------------------
add_executable(test_subghz_freq_presets
    test_subghz_freq_presets.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
)
target_include_directories(test_subghz_freq_presets PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_freq_presets PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_freq_presets PRIVATE sanitizers)
endif()
add_test(NAME subghz_freq_presets COMMAND test_subghz_freq_presets)

# ------------------------------------------------------------------
# Module under test: subghz_history (signal history ring buffer)
# Pure data structure — no hardware dependencies at all.
# Tests add/get ordering, duplicate detection, circular overflow,
# and boundary conditions.
# ------------------------------------------------------------------
add_executable(test_subghz_history
    test_subghz_history.c
    ${STUBS_DIR}/subghz_history_impl.c
)
target_include_directories(test_subghz_history PRIVATE
    ${STUBS_DIR}            # stm32h5xx_hal.h, m1_io_defs.h, m1_ring_buffer.h stubs
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_history PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_history PRIVATE sanitizers)
endif()
add_test(NAME subghz_history COMMAND test_subghz_history)

# ------------------------------------------------------------------
# Module under test: subghz_key_encoder (KEY→RAW OOK PWM encoding)
# Extracted from sub_ghz_replay_flipper_file() — pure math + registry
# lookup.  Tests timing resolution, bit encoding, repetitions, and
# rejection of dynamic/weather/TPMS protocols.
# ------------------------------------------------------------------
add_executable(test_subghz_key_encoder
    test_subghz_key_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_key_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_x10_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_fzv.c
    ${M1_ROOT}/Sub_Ghz/subghz_nissan_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_lexus_ux.c
    ${M1_ROOT}/Sub_Ghz/subghz_rojaflex.c
    ${M1_ROOT}/Sub_Ghz/subghz_elero.c
    ${M1_ROOT}/Sub_Ghz/subghz_somfy_iohc.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_chrysler_car_remote.c
    ${M1_ROOT}/Sub_Ghz/subghz_code_alarm_frdpc2002.c
    ${M1_ROOT}/Sub_Ghz/subghz_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_auto_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v5.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_kr5v2x1x.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_mokka.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_nidec_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_polo.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_ducato_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_toyota_foxfw.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_ldv_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${M1_ROOT}/Sub_Ghz/subghz_mic6sc2.c
    ${M1_ROOT}/Sub_Ghz/subghz_siemens_5wy72xx.c
    ${M1_ROOT}/Sub_Ghz/subghz_alps_fwb1u545.c
    ${M1_ROOT}/Sub_Ghz/subghz_hcs.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_audi_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_cas3.c
    ${M1_ROOT}/Sub_Ghz/subghz_suzuki_ts002.c
    ${M1_ROOT}/Sub_Ghz/subghz_astrostart_2000.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_audiovox_pro_oe3b.c
    ${M1_ROOT}/Sub_Ghz/subghz_psa_two_button.c
    ${M1_ROOT}/Sub_Ghz/subghz_vw1.c
    ${M1_ROOT}/Sub_Ghz/subghz_ldv_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_lexus_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_proto_pirate.c
    ${M1_ROOT}/Sub_Ghz/subghz_ppa.c
    ${M1_ROOT}/Sub_Ghz/subghz_jlr_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_chamberlain_code.c
    ${M1_ROOT}/Sub_Ghz/subghz_rogue_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_home_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_prastel.c
    ${M1_ROOT}/Sub_Ghz/subghz_edge_s508.c
    ${M1_ROOT}/Sub_Ghz/subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_variants.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_porsche_cayenne.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_siemens.c
    ${M1_ROOT}/Sub_Ghz/subghz_sheriff_cfm.c
    ${M1_ROOT}/Sub_Ghz/subghz_mercedes_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_gm.c
    ${M1_ROOT}/Sub_Ghz/subghz_mercedes_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_tesla_charge.c
    ${M1_ROOT}/Sub_Ghz/subghz_hyundai_kia_rio.c
    ${M1_ROOT}/Sub_Ghz/subghz_marelli.c
    ${M1_ROOT}/Sub_Ghz/subghz_santa_fe.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_polo.c
    ${M1_ROOT}/Sub_Ghz/subghz_ducato_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v6.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v2_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_arf.c
    ${M1_ROOT}/Sub_Ghz/subghz_datsun_lada.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_rolling.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${STUBS_DIR}/subghz_sheriff_test_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s_table_builtin.c
    ${M1_ROOT}/Sub_Ghz/subghz_scher_khan.c
    ${M1_ROOT}/Sub_Ghz/subghz_fiat_v2.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${M1_ROOT}/Sub_Ghz/subghz_kia_v6_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_encoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_aut64.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_registry.c
    ${M1_ROOT}/Sub_Ghz/subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
    ${STUBS_DIR}/subghz_decode_stubs.c
    ${STUBS_DIR}/protopirate_keys_test_data.c
)
target_compile_definitions(test_subghz_key_encoder PRIVATE
    M1_TEST_REAL_FIAT_V1_DECODE M1_TEST_REAL_FIAT_V2_DECODE)
target_include_directories(test_subghz_key_encoder PRIVATE
    ${STUBS_DIR}            # HAL stubs
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_subghz_key_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_key_encoder PRIVATE sanitizers)
endif()
add_test(NAME subghz_key_encoder COMMAND test_subghz_key_encoder)

# ------------------------------------------------------------------
# Module under test: subghz_protocol_decode (encoder/decoder roundtrip)
# Tests verify that key encoder output is correctly decoded by the
# protocol-specific decoders:
#   - Magellan: inverted polarity + frame-header skip (PR fix)
#   - CAME 12-bit: standard 1:2 OOK PWM (verified correct)
#   - GateTX 24-bit: standard 1:2 OOK PWM (verified correct)
#   - Nice FLO 12-bit: standard 1:2 OOK PWM (verified correct)
#   - Weather framing: TX141THBv2, GT-WT03, Ambient, Solight, Nexus, GT-WT02
#   - Shared generic weather validation before a candidate is committed
# ------------------------------------------------------------------
add_executable(test_subghz_protocol_decode
    test_subghz_protocol_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_magellan_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_came_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_gate_tx_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_nice_flo_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_princeton_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_holtek_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ansonic_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_lacrosse_tx141thbv2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_gt_wt03_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ambient_weather_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_solight_te44_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_nexus_th_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_gt_wt02_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_generic_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_block_generic.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_parse.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
)
target_include_directories(test_subghz_protocol_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_protocol_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_protocol_decode PRIVATE sanitizers)
endif()
add_test(NAME subghz_protocol_decode COMMAND test_subghz_protocol_decode)

add_executable(test_subghz_manchester_protocols
    test_subghz_manchester_protocols.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_revers_rb2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_somfy_keytis_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_came_atomo_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_came_twee_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_honeywell_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_generic_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_block_generic.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_parse.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_manchester_protocols PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_manchester_protocols PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_manchester_protocols PRIVATE sanitizers)
endif()
add_test(NAME subghz_manchester_protocols COMMAND test_subghz_manchester_protocols)

add_executable(test_subghz_pwm_framing
    test_subghz_pwm_framing.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_doitrand_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_dooya_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_megacode_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_bresser_3ch_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_bresser_5in1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_bresser_6in1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_alutech_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_alutech_at_4n.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_generic_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_block_generic.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_parse.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_pwm_framing PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_pwm_framing PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_pwm_framing PRIVATE sanitizers)
endif()
add_test(NAME subghz_pwm_framing COMMAND test_subghz_pwm_framing)

add_executable(test_subghz_custom_waveforms
    test_subghz_custom_waveforms.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_linear_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_keeloq_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_hormann_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_marantec_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_starline_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_smc5326_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_power_smart_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ido_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_secplus_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_infactory_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_bin_raw_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_dickert_mahs_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_hollarm_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_holtek_base_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_intertechno_v3_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_seed_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_legrand_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_linear_delta3_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_marantec24_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_nero_sketch_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_phoenix_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_elplast_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_honeywell_wdb_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_keyfinder_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_x10_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_pocsag_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_acurite_592txr_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_acurite_986_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_acurite_5n1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_tx_8300_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_oregon_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_oregon3_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_jarolift_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_secplus_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_oregon_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_acurite_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_acurite_592txr_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_lacrosse_tx_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_faac_slh_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_somfy_telis_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_beninca_arc_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_hormann_bisecur_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_parse.c
    ${M1_ROOT}/Sub_Ghz/subghz_block_generic.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_custom_waveforms PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_custom_waveforms PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_custom_waveforms PRIVATE sanitizers)
endif()
add_test(NAME subghz_custom_waveforms COMMAND test_subghz_custom_waveforms)

add_executable(test_subghz_allstar_firefly
    test_subghz_allstar_firefly.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_allstar_firefly_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_allstar_firefly PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_allstar_firefly PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_allstar_firefly PRIVATE sanitizers)
endif()
add_test(NAME subghz_allstar_firefly COMMAND test_subghz_allstar_firefly)

# ------------------------------------------------------------------
# Module under test: m1_fiat_v2_decode (ProtoPirate Fiat V2 / FCA decoder)
# Verifies the pure frame parser (markers/UID/button/hop/counter, FCA vs
# non-FCA) and full Manchester pulse-array decode via subghz_decenc_ctl.
# ------------------------------------------------------------------
add_executable(test_fiat_v2_decode
    test_fiat_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v2_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_fiat_v2_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_fiat_v2_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fiat_v2_decode PRIVATE sanitizers)
endif()
add_test(NAME fiat_v2_decode COMMAND test_fiat_v2_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Honda Static/V1/V2 decoders
# ------------------------------------------------------------------
add_executable(test_honda_decode
    test_honda_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_honda_static_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_honda_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_honda_v2_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_honda_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_honda_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_honda_decode PRIVATE sanitizers)
endif()
add_test(NAME honda_decode COMMAND test_honda_decode)

# ------------------------------------------------------------------
# Module under test: Chamberlain binary DIP and tri-state codec
# ------------------------------------------------------------------
add_executable(test_subghz_chamberlain_code
    test_subghz_chamberlain_code.c
    ${M1_ROOT}/Sub_Ghz/subghz_chamberlain_code.c
    ${M1_ROOT}/Sub_Ghz/subghz_rogue_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_home_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_prastel.c
    ${M1_ROOT}/Sub_Ghz/subghz_edge_s508.c
    ${M1_ROOT}/Sub_Ghz/subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_chamberlain_7bit_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_chamberlain_8bit_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_chamberlain_9bit_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_chamberlain_tristate_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_chamberlain_code PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_chamberlain_code PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_chamberlain_code PRIVATE sanitizers)
endif()
add_test(NAME subghz_chamberlain_code COMMAND test_subghz_chamberlain_code)

# ------------------------------------------------------------------
# Module under test: Freezer, Faac TM, and Proteco fixed codecs
# ------------------------------------------------------------------
add_executable(test_subghz_rogue_fixed
    test_subghz_rogue_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_rogue_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_home_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_prastel.c
    ${M1_ROOT}/Sub_Ghz/subghz_edge_s508.c
    ${M1_ROOT}/Sub_Ghz/subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_rogue_fixed_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_rogue_fixed PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_rogue_fixed PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_rogue_fixed PRIVATE sanitizers)
endif()
add_test(NAME subghz_rogue_fixed COMMAND test_subghz_rogue_fixed)

# ------------------------------------------------------------------
# Module under test: Doorbell32, KeyFinder2, and HT680
# ------------------------------------------------------------------
add_executable(test_subghz_home_fixed
    test_subghz_home_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_home_fixed.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_home_fixed_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_home_fixed PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_home_fixed PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_home_fixed PRIVATE sanitizers)
endif()
add_test(NAME subghz_home_fixed COMMAND test_subghz_home_fixed)

add_executable(test_subghz_prastel
    test_subghz_prastel.c
    ${M1_ROOT}/Sub_Ghz/subghz_prastel.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_prastel_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_prastel PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_prastel PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_prastel PRIVATE sanitizers)
endif()
add_test(NAME subghz_prastel COMMAND test_subghz_prastel)

# ------------------------------------------------------------------
# Module under test: Telcoma/Cardin EDGE and Cardin S508
# ------------------------------------------------------------------
add_executable(test_subghz_edge_s508
    test_subghz_edge_s508.c
    ${M1_ROOT}/Sub_Ghz/subghz_edge_s508.c
    ${M1_ROOT}/Sub_Ghz/subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_edge_s508_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_edge_s508 PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_edge_s508 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_edge_s508 PRIVATE sanitizers)
endif()
add_test(NAME subghz_edge_s508 COMMAND test_subghz_edge_s508)

# ------------------------------------------------------------------
# Module under test: BelKorn 118-bit rolling-code codec
# ------------------------------------------------------------------
add_executable(test_subghz_belkorn
    test_subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_belkorn_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_belkorn PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_belkorn PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_belkorn PRIVATE sanitizers)
endif()
add_test(NAME subghz_belkorn COMMAND test_subghz_belkorn)

# ------------------------------------------------------------------
# Module under test: Urmet PPM-USART decoder and Raw/Gaps encoder
# ------------------------------------------------------------------
add_executable(test_subghz_urmet
    test_subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_urmet_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_urmet PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_urmet PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_urmet PRIVATE sanitizers)
endif()
add_test(NAME subghz_urmet COMMAND test_subghz_urmet)

# ------------------------------------------------------------------
# Module under test: Elero FSK PCM receiver
# ------------------------------------------------------------------
add_executable(test_subghz_elero
    test_subghz_elero.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_elero.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_elero_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_elero PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_elero PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_elero PRIVATE sanitizers)
endif()
add_test(NAME subghz_elero COMMAND test_subghz_elero)

add_executable(test_subghz_capture_integration
    test_subghz_elero.c
    ${M1_ROOT}/Sub_Ghz/m1_sub_ghz_decenc.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_elero.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_elero_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${M1_ROOT}/m1_csrc/flipper_subghz.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${M1_ROOT}/m1_csrc/subghz_saved_capture.c
    ${M1_ROOT}/Sub_Ghz/subghz_modem_profile.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v6.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v2_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_arf.c
    ${M1_ROOT}/Sub_Ghz/subghz_datsun_lada.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_rolling.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${M1_ROOT}/Sub_Ghz/subghz_alps_fwb1u545.c
    ${M1_ROOT}/Sub_Ghz/subghz_astrostart_2000.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_audiovox_pro_oe3b.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_toyota_foxfw.c
    ${M1_ROOT}/Sub_Ghz/subghz_audi_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_cas3.c
    ${M1_ROOT}/Sub_Ghz/subghz_suzuki_ts002.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/Sub_Ghz/subghz_saved_match.c
    ${STUBS_DIR}/fatfs_dir_posix.c
)
target_compile_definitions(test_subghz_capture_integration PRIVATE M1_CAPTURE_INTEGRATION)
target_compile_options(test_subghz_capture_integration PRIVATE -ffunction-sections -fdata-sections)
target_link_options(test_subghz_capture_integration PRIVATE -Wl,--gc-sections)
target_include_directories(test_subghz_capture_integration PRIVATE
    ${STUBS_DIR}/capture_integration
    ${STUBS_DIR} ${M1_ROOT}/m1_csrc ${M1_ROOT}/Sub_Ghz ${M1_ROOT}/Sub_Ghz/protocols)
target_link_libraries(test_subghz_capture_integration PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_capture_integration PRIVATE sanitizers)
endif()
add_test(NAME subghz_capture_integration COMMAND test_subghz_capture_integration)

add_executable(test_subghz_replay_integration
    test_subghz_replay_integration.c
    ${M1_ROOT}/m1_csrc/subghz_replay_file.c
    ${M1_ROOT}/m1_csrc/flipper_subghz.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${M1_ROOT}/m1_csrc/subghz_saved_capture.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_line_parser.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_pairs_writer.c
    ${M1_ROOT}/Sub_Ghz/subghz_modem_profile.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v6.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v2_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_arf.c
    ${M1_ROOT}/Sub_Ghz/subghz_datsun_lada.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_rolling.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${M1_ROOT}/Sub_Ghz/subghz_alps_fwb1u545.c
    ${M1_ROOT}/Sub_Ghz/subghz_astrostart_2000.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_audiovox_pro_oe3b.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_toyota_foxfw.c
    ${M1_ROOT}/Sub_Ghz/subghz_audi_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_cas3.c
    ${M1_ROOT}/Sub_Ghz/subghz_suzuki_ts002.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/Sub_Ghz/subghz_saved_match.c
    ${STUBS_DIR}/subghz_replay_integration_stubs.c
    ${STUBS_DIR}/fatfs_dir_posix.c
)
target_compile_definitions(test_subghz_replay_integration PRIVATE
    SUB_GHZ_FILEPATH="/tmp"
    FLIPPER_SUB_TMP_SGH="/tmp/test_replay_tmp.sgh"
)
target_compile_options(test_subghz_replay_integration PRIVATE -ffunction-sections -fdata-sections)
target_link_options(test_subghz_replay_integration PRIVATE -Wl,--gc-sections)
target_include_directories(test_subghz_replay_integration PRIVATE
    ${STUBS_DIR}/capture_integration
    ${STUBS_DIR} ${M1_ROOT}/m1_csrc ${M1_ROOT}/Sub_Ghz ${M1_ROOT}/Sub_Ghz/protocols)
target_link_libraries(test_subghz_replay_integration PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_replay_integration PRIVATE sanitizers)
endif()
add_test(NAME subghz_replay_integration COMMAND test_subghz_replay_integration)

# ------------------------------------------------------------------
# Module under test: Somfy io-homecontrol FSK UART receiver
# ------------------------------------------------------------------
add_executable(test_subghz_somfy_iohc
    test_subghz_somfy_iohc.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_somfy_iohc.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_somfy_iohc_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_somfy_iohc PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_somfy_iohc PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_somfy_iohc PRIVATE sanitizers)
endif()
add_test(NAME subghz_somfy_iohc COMMAND test_subghz_somfy_iohc)

# ------------------------------------------------------------------
# Module under test: RojaFlex FSK PCM receiver
# ------------------------------------------------------------------
add_executable(test_subghz_rojaflex
    test_subghz_rojaflex.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_rojaflex.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_rojaflex_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_rojaflex PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_rojaflex PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_rojaflex PRIVATE sanitizers)
endif()
add_test(NAME subghz_rojaflex COMMAND test_subghz_rojaflex)

# ------------------------------------------------------------------
# Module under test: Microchip HCS361/HCS362 receivers
# ------------------------------------------------------------------
add_executable(test_subghz_hcs
    test_subghz_hcs.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_hcs.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_hcs361_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_hcs362_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_hcs PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_hcs PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_hcs PRIVATE sanitizers)
endif()
add_test(NAME subghz_hcs COMMAND test_subghz_hcs)

# ------------------------------------------------------------------
# Module under test: JLR V2 open/encrypted decoder and open-key encoder
# ------------------------------------------------------------------
add_executable(test_subghz_jlr_v2
    test_subghz_jlr_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_jlr_v2.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_jlr_v2_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_jlr_v2 PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_jlr_v2 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_jlr_v2 PRIVATE sanitizers)
endif()
add_test(NAME subghz_jlr_v2 COMMAND test_subghz_jlr_v2)

# ------------------------------------------------------------------
# Module under test: PPA static/rolling decoder and next-counter encoder
# ------------------------------------------------------------------
add_executable(test_subghz_ppa
    test_subghz_ppa.c
    ${M1_ROOT}/Sub_Ghz/subghz_ppa.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ppa_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_ppa PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_ppa PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_ppa PRIVATE sanitizers)
endif()
add_test(NAME subghz_ppa COMMAND test_subghz_ppa)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Ford V0/V1/V2 decoders
# ------------------------------------------------------------------
add_executable(test_ford_decode
    test_ford_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ford_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ford_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ford_v2_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_ford_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_ford_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ford_decode PRIVATE sanitizers)
endif()
add_test(NAME ford_decode COMMAND test_ford_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Kia V0 family decoder (Kia/Suzuki/
# Honda V0/Mitsubishi sub-types)
# ------------------------------------------------------------------
add_executable(test_kia_v0_decode
    test_kia_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v0_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_kia_v0_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_kia_v0_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_kia_v0_decode PRIVATE sanitizers)
endif()
add_test(NAME kia_v0_decode COMMAND test_kia_v0_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Kia V1/V2 decoders
# ------------------------------------------------------------------
add_executable(test_kia_v1_v2_decode
    test_kia_v1_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v2_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_kia_v1_v2_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_kia_v1_v2_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_kia_v1_v2_decode PRIVATE sanitizers)
endif()
add_test(NAME kia_v1_v2_decode COMMAND test_kia_v1_v2_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Kia V3/V4 decoders (shared core +
# polarity wrappers, KeeLoq MF-key gated)
# ------------------------------------------------------------------
add_executable(test_kia_v3_v4_decode
    test_kia_v3_v4_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v3_v4_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v3_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v4_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_kia_v3_v4_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_kia_v3_v4_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_kia_v3_v4_decode PRIVATE sanitizers)
endif()
add_test(NAME kia_v3_v4_decode COMMAND test_kia_v3_v4_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Kia V5/V7 decoders
# ------------------------------------------------------------------
add_executable(test_kia_v5_v7_decode
    test_kia_v5_v7_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v5_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v7_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_kia_v5_v7_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_kia_v5_v7_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_kia_v5_v7_decode PRIVATE sanitizers)
endif()
add_test(NAME kia_v5_v7_decode COMMAND test_kia_v5_v7_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Fiat V0/V1 decoders
# ------------------------------------------------------------------
add_executable(test_fiat_decode
    test_fiat_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v1_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_fiat_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_fiat_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fiat_decode PRIVATE sanitizers)
endif()
add_test(NAME fiat_decode COMMAND test_fiat_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Renault V0 decoder
# ------------------------------------------------------------------
add_executable(test_renault_v0_decode
    test_renault_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_renault_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_renault_v1_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_renault_v0_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_renault_v0_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_renault_v0_decode PRIVATE sanitizers)
endif()
add_test(NAME renault_v0_decode COMMAND test_renault_v0_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate Mazda V0 / Subaru / Chrysler V0 decoders
# ------------------------------------------------------------------
add_executable(test_mazda_subaru_chrysler_decode
    test_mazda_subaru_chrysler_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_mazda_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_subaru_pp_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_chrysler_v0_decode.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_mazda_subaru_chrysler_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_mazda_subaru_chrysler_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_mazda_subaru_chrysler_decode PRIVATE sanitizers)
endif()
add_test(NAME mazda_subaru_chrysler_decode COMMAND test_mazda_subaru_chrysler_decode)

# ------------------------------------------------------------------
# Module under test: ProtoPirate models database parser (pure logic)
# ------------------------------------------------------------------
add_executable(test_models_db
    test_models_db.c
    ${M1_ROOT}/Sub_Ghz/subghz_models_db.c
    ${M1_ROOT}/Sub_Ghz/subghz_modem_profile.c
)
target_include_directories(test_models_db PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_models_db PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_models_db PRIVATE sanitizers)
endif()
add_test(NAME models_db COMMAND test_models_db)

# ------------------------------------------------------------------
# Module under test: Remote Analyzer detection logic (pure)
# ------------------------------------------------------------------
add_executable(test_remote_analyzer
    test_remote_analyzer.c
    ${M1_ROOT}/Sub_Ghz/subghz_remote_analyzer.c
)
target_include_directories(test_remote_analyzer PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_remote_analyzer PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_remote_analyzer PRIVATE sanitizers)
endif()
add_test(NAME remote_analyzer COMMAND test_remote_analyzer)

# ------------------------------------------------------------------
# Module under test: ProtoPirate saved-capture identity matching and storage
# ------------------------------------------------------------------
add_executable(test_subghz_saved_capture
    test_subghz_saved_capture.c
    ${M1_ROOT}/Sub_Ghz/subghz_saved_match.c
    ${M1_ROOT}/m1_csrc/subghz_saved_capture.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${STUBS_DIR}/fatfs_dir_posix.c
)
target_include_directories(test_subghz_saved_capture PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_saved_capture PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_saved_capture PRIVATE sanitizers)
endif()
add_test(NAME subghz_saved_capture COMMAND test_subghz_saved_capture)

# ------------------------------------------------------------------
# Module under test: synthetic ProtoPirate brute-force lifecycle contract
# Exercises match/no-match, progress, cancellation, and empty-range behavior
# without real protocol data or key-search logic.
# ------------------------------------------------------------------
add_executable(test_protopirate_bruteforce_contract
    test_protopirate_bruteforce_contract.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_protopirate_bruteforce_contract PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_protopirate_bruteforce_contract PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_protopirate_bruteforce_contract PRIVATE sanitizers)
endif()
add_test(NAME protopirate_bruteforce_contract COMMAND test_protopirate_bruteforce_contract)

# ------------------------------------------------------------------
# Module under test: subghz_psa_bruteforce (ProtoPirate PSA two-phase TEA
# brute-force key search).  Uses synthetic captures built by forward
# encryption; no real key material.
# ------------------------------------------------------------------
add_executable(test_subghz_psa_bruteforce
    test_subghz_psa_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_psa_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_subghz_psa_bruteforce PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_psa_bruteforce PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_psa_bruteforce PRIVATE sanitizers)
endif()
add_test(NAME subghz_psa_bruteforce COMMAND test_subghz_psa_bruteforce)

# ------------------------------------------------------------------
# Module under test: subghz_renault_v1_bruteforce (ProtoPirate Renault V1
# Hitag2 IV/seed search).  Uses synthetic frames fabricated around a chosen
# candidate; no real key material.
# ------------------------------------------------------------------
add_executable(test_subghz_renault_v1_bruteforce
    test_subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_subghz_renault_v1_bruteforce PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_renault_v1_bruteforce PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_renault_v1_bruteforce PRIVATE sanitizers)
endif()
add_test(NAME subghz_renault_v1_bruteforce COMMAND test_subghz_renault_v1_bruteforce)

# ------------------------------------------------------------------
# Module under test: subghz_renault_v1_encoder (Renault V1 seed-path TX
# after recovery).  Round-trip: encrypted frames must be crackable by the
# brute-force search, recovering exactly the IV the encoder used.
# ------------------------------------------------------------------
add_executable(test_subghz_renault_v1_encoder
    test_subghz_renault_v1_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_subghz_renault_v1_encoder PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_renault_v1_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_renault_v1_encoder PRIVATE sanitizers)
endif()
add_test(NAME subghz_renault_v1_encoder COMMAND test_subghz_renault_v1_encoder)

# ------------------------------------------------------------------
# Module under test: subghz_psa_encoder (PSA TX after recovery, types
# 0x23/0x36).  Round-trips: 0x36 encode → brute-force crack; 0x23 encode →
# decoder parse.  No real key material.
# ------------------------------------------------------------------
add_executable(test_subghz_psa_encoder
    test_subghz_psa_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_psa_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_psa_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_psa_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_psa_encoder PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_subghz_psa_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_psa_encoder PRIVATE sanitizers)
endif()
add_test(NAME subghz_psa_encoder COMMAND test_subghz_psa_encoder)

# ------------------------------------------------------------------
# Module under test: m1_renault_v1_decode (ProtoPirate Renault V1, HITAG2 frame)
# Verifies the pure frame parser (16-bit header + XOR8 checksum, field slicing)
# and full Manchester pulse-array decode.
# ------------------------------------------------------------------
add_executable(test_renault_v1_decode
    test_renault_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_renault_v1_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_renault_v1_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_renault_v1_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_renault_v1_decode PRIVATE sanitizers)
endif()
add_test(NAME renault_v1_decode COMMAND test_renault_v1_decode)

# ------------------------------------------------------------------
# Module under test: m1_psa_decode (ProtoPirate PSA, cipher-free Direct-XOR path)
# Verifies the pure frame parser (marker, gate, nibble checksum, XOR un-mixing)
# and full Manchester pulse-array decode.
# ------------------------------------------------------------------
add_executable(test_psa_decode
    test_psa_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_psa_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_psa_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_psa_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_psa_decode PRIVATE sanitizers)
endif()
add_test(NAME psa_decode COMMAND test_psa_decode)

# ------------------------------------------------------------------
# Module under test: m1_ford_v3_decode (ProtoPirate Ford V3, US/EU variants)
# Verifies independent US/EU gates, real Escape/LDV variants, complete-frame
# persistence, and full Manchester pulse-array decode with false-positive guards.
# ------------------------------------------------------------------
add_executable(test_ford_v3_decode
    test_ford_v3_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_ford_v3_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_ford_v3_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_ford_v3_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ford_v3_decode PRIVATE sanitizers)
endif()
add_test(NAME ford_v3_decode COMMAND test_ford_v3_decode)

add_executable(test_scher_khan
    test_scher_khan.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_scher_khan_magic_code_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_scher_khan.c
    ${STUBS_DIR}/subghz_decode_impl.c
    ${STUBS_DIR}/subghz_key_encoder_stub.c
)
target_include_directories(test_scher_khan PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_scher_khan PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_scher_khan PRIVATE sanitizers)
endif()
add_test(NAME scher_khan COMMAND test_scher_khan)

add_executable(test_fiat_v2_encode
    test_fiat_v2_encode.c
    ${M1_ROOT}/Sub_Ghz/subghz_fiat_v2.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v1_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_fiat_v2_encode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_fiat_v2_encode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fiat_v2_encode PRIVATE sanitizers)
endif()
add_test(NAME fiat_v2_encode COMMAND test_fiat_v2_encode)

# ------------------------------------------------------------------
# Module under test: m1_vag_decode (ProtoPirate VAG, T12 decoder)
# Verifies prefix/type/button parsing, optional AUT64/TEA field decryption,
# and full 95-bit Manchester pulse-array decode.
# ------------------------------------------------------------------
add_executable(test_vag_decode
    test_vag_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_vag_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_aut64.c
    ${M1_ROOT}/Sub_Ghz/subghz_protopirate_keys_builtin.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_vag_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_vag_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_vag_decode PRIVATE sanitizers)
endif()
add_test(NAME vag_decode COMMAND test_vag_decode)

# ------------------------------------------------------------------
# Module under test: subghz_vag_encoder (VAG TX path) + AUT64 encrypt port.
# AUT64 encrypt is validated against the existing decrypt (round-trip and
# known vector); the type-2 path is checked end-to-end through the real
# subghz_decode_vag() waveform decoder.  Synthetic key material only.
# ------------------------------------------------------------------
add_executable(test_vag_encoder
    test_vag_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_encoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_vag_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_aut64.c
    ${M1_ROOT}/Sub_Ghz/subghz_protopirate_keys_builtin.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_vag_encoder PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_vag_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_vag_encoder PRIVATE sanitizers)
endif()
add_test(NAME vag_encoder COMMAND test_vag_encoder)

# ------------------------------------------------------------------
# Module under test: m1_kia_v6_decode (ProtoPirate Kia V6 AES-128 decoder)
# Covers keystore-derived AES key parsing, CRC validation, and waveform decode.
# ------------------------------------------------------------------
add_executable(test_kia_v6_decode
    test_kia_v6_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v6_decode.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_kia_v6_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_kia_v6_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_kia_v6_decode PRIVATE sanitizers)
endif()
add_test(NAME kia_v6_decode COMMAND test_kia_v6_decode)

# ------------------------------------------------------------------
# Module under test: subghz_kia_v6_encoder (Kia V6 TX path).
# Round-trip: encoder upload waveform must decode through the real
# subghz_decode_kia_v6() with intact fields.  Synthetic keystore.
# ------------------------------------------------------------------
add_executable(test_kia_v6_encoder
    test_subghz_kia_v6_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_kia_v6_encoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v6_decode.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_kia_v6_encoder PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_kia_v6_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_kia_v6_encoder PRIVATE sanitizers)
endif()
add_test(NAME kia_v6_encoder COMMAND test_kia_v6_encoder)

# ------------------------------------------------------------------
# Module under test: firecracker_cm17a (40-bit CM17A home-automation decoder)
# Tests validate header/footer recognition, house-code/unit/command decode,
# and rejection of invalid or truncated packets.
# Uses a minimal registry stub (one FireCracker entry at index 0) to avoid
# linking all ~100 production decoders.
# ------------------------------------------------------------------
add_executable(test_firecracker_cm17a
    test_firecracker_cm17a.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_firecracker_cm17a_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_block_generic.c
    ${STUBS_DIR}/subghz_firecracker_test_registry.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_firecracker_cm17a PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
)
target_link_libraries(test_firecracker_cm17a PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_firecracker_cm17a PRIVATE sanitizers)
endif()
add_test(NAME firecracker_cm17a COMMAND test_firecracker_cm17a)

add_executable(test_x10_encoder
    test_x10_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_x10_encoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_firecracker_cm17a_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_block_generic.c
    ${STUBS_DIR}/subghz_firecracker_test_registry.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_x10_encoder PRIVATE
    ${STUBS_DIR} ${M1_ROOT}/m1_csrc ${M1_ROOT}/Sub_Ghz ${M1_ROOT}/Sub_Ghz/protocols)
target_link_libraries(test_x10_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_x10_encoder PRIVATE sanitizers)
endif()
add_test(NAME x10_encoder COMMAND test_x10_encoder)


# Extracted from sub_ghz_replay_flipper_file() — handles signed→absolute
# conversion, zero skipping, and cross-buffer leftover digit recombination.
# Pure string parsing, zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_raw_line_parser
    test_subghz_raw_line_parser.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_line_parser.c
)
target_include_directories(test_subghz_raw_line_parser PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_raw_line_parser PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_raw_line_parser PRIVATE sanitizers)
endif()
add_test(NAME subghz_raw_line_parser COMMAND test_subghz_raw_line_parser)

# ------------------------------------------------------------------
# Module under test: subghz_raw_decoder (offline RAW→protocol decode)
# Extracted from m1_subghz_scene_saved.c::do_decode_raw() — reconstructs
# pulse packets from raw timing data using gap detection, then tries
# protocol decoders via callback.  Pure logic, zero hardware deps.
# ------------------------------------------------------------------
add_executable(test_subghz_raw_decoder
    test_subghz_raw_decoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_decoder.c
)
target_include_directories(test_subghz_raw_decoder PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_raw_decoder PRIVATE unity)
target_link_options(test_subghz_raw_decoder PRIVATE -Wl,--wrap=malloc -Wl,--wrap=free)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_raw_decoder PRIVATE sanitizers)
endif()
add_test(NAME subghz_raw_decoder COMMAND test_subghz_raw_decoder)

# ------------------------------------------------------------------
# Module under test: subghz_pulse_buffer (live capture buffer append guard)
# ------------------------------------------------------------------
add_executable(test_subghz_pulse_buffer
    test_subghz_pulse_buffer.c
)
target_include_directories(test_subghz_pulse_buffer PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_pulse_buffer PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_pulse_buffer PRIVATE sanitizers)
endif()
add_test(NAME subghz_pulse_buffer COMMAND test_subghz_pulse_buffer)

add_executable(test_subghz_live_capture
    test_subghz_live_capture.c
    ${M1_ROOT}/Sub_Ghz/subghz_live_capture.c
)
target_include_directories(test_subghz_live_capture PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_live_capture PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_live_capture PRIVATE sanitizers)
endif()
add_test(NAME subghz_live_capture COMMAND test_subghz_live_capture)

# ------------------------------------------------------------------
# Module under test: subghz_mod_suggest (waveform → modulation hint)
# Pure timing heuristic (issue #616) that suggests OOK/AM vs FSK/FM
# from a RAW capture's pulse-duration quantization.  Zero hardware deps.
# ------------------------------------------------------------------
add_executable(test_subghz_mod_suggest
    test_subghz_mod_suggest.c
    ${M1_ROOT}/Sub_Ghz/subghz_mod_suggest.c
)
target_include_directories(test_subghz_mod_suggest PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_mod_suggest PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_mod_suggest PRIVATE sanitizers)
endif()
add_test(NAME subghz_mod_suggest COMMAND test_subghz_mod_suggest)

# ------------------------------------------------------------------
# Smart ID cross-sensor identification core (pure logic, no hardware).
#   rf_repetition  — repeated-burst detection ("[x2]" badge)
#   rf_fingerprint — sensor-agnostic fingerprint extractor (composes
#                    subghz_mod_suggest + rf_repetition)
#   rf_protocol_db — protocol signature + security-metadata table
#   rf_match       — fingerprint x DB scoring engine -> identity + confidence
# ------------------------------------------------------------------
add_executable(test_rf_repetition
    test_rf_repetition.c
    ${M1_ROOT}/Sub_Ghz/rf_repetition.c
)
target_include_directories(test_rf_repetition PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_repetition PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_repetition PRIVATE sanitizers)
endif()
add_test(NAME rf_repetition COMMAND test_rf_repetition)

add_executable(test_rf_fingerprint
    test_rf_fingerprint.c
    ${M1_ROOT}/Sub_Ghz/rf_fingerprint.c
    ${M1_ROOT}/Sub_Ghz/rf_repetition.c
    ${M1_ROOT}/Sub_Ghz/subghz_mod_suggest.c
)
target_include_directories(test_rf_fingerprint PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_fingerprint PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_fingerprint PRIVATE sanitizers)
endif()
add_test(NAME rf_fingerprint COMMAND test_rf_fingerprint)

add_executable(test_rf_protocol_db
    test_rf_protocol_db.c
    ${M1_ROOT}/Sub_Ghz/rf_protocol_db.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_registry.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
    ${STUBS_DIR}/subghz_decode_stubs.c
)
target_include_directories(test_rf_protocol_db PRIVATE
    ${STUBS_DIR}            # HAL/FatFS stubs (registry -> m1_sub_ghz_decenc.h chain)
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_rf_protocol_db PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_protocol_db PRIVATE sanitizers)
endif()
add_test(NAME rf_protocol_db COMMAND test_rf_protocol_db)

add_executable(test_rf_match
    test_rf_match.c
    ${M1_ROOT}/Sub_Ghz/rf_match.c
    ${M1_ROOT}/Sub_Ghz/rf_protocol_db.c
)
target_include_directories(test_rf_match PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_match PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_match PRIVATE sanitizers)
endif()
add_test(NAME rf_match COMMAND test_rf_match)

# rf_fingerprint_24 — ESP32-C6 2.4 GHz fingerprint backend (BLE/WiFi/802.15.4
# extraction + sensor-aware identification). Pure logic, no hardware.
add_executable(test_rf_fingerprint_24
    test_rf_fingerprint_24.c
    ${M1_ROOT}/Sub_Ghz/rf_fingerprint_24.c
    ${M1_ROOT}/Sub_Ghz/rf_fingerprint.c
    ${M1_ROOT}/Sub_Ghz/rf_repetition.c
    ${M1_ROOT}/Sub_Ghz/subghz_mod_suggest.c
    ${M1_ROOT}/Sub_Ghz/rf_match.c
    ${M1_ROOT}/Sub_Ghz/rf_protocol_db.c
)
target_include_directories(test_rf_fingerprint_24 PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_fingerprint_24 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_fingerprint_24 PRIVATE sanitizers)
endif()
add_test(NAME rf_fingerprint_24 COMMAND test_rf_fingerprint_24)

# rf_sweep — ranked sweep-report aggregator (Signal Identifier live report)
add_executable(test_rf_sweep
    test_rf_sweep.c
    ${M1_ROOT}/Sub_Ghz/rf_sweep.c
    ${M1_ROOT}/Sub_Ghz/rf_protocol_db.c
)
target_include_directories(test_rf_sweep PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_sweep PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_sweep PRIVATE sanitizers)
endif()
add_test(NAME rf_sweep COMMAND test_rf_sweep)

add_executable(test_rf_sweep_display
    test_rf_sweep_display.c
    ${M1_ROOT}/Sub_Ghz/rf_sweep_display.c
    ${M1_ROOT}/Sub_Ghz/rf_sweep.c
    ${M1_ROOT}/Sub_Ghz/rf_protocol_db.c
)
target_include_directories(test_rf_sweep_display PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_sweep_display PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_sweep_display PRIVATE sanitizers)
endif()
add_test(NAME rf_sweep_display COMMAND test_rf_sweep_display)

# rf_scan_plan — Signal Identifier ISM probe plan + cursor
add_executable(test_rf_scan_plan
    test_rf_scan_plan.c
    ${M1_ROOT}/Sub_Ghz/rf_scan_plan.c
    ${M1_ROOT}/Sub_Ghz/rf_fingerprint.c
    ${M1_ROOT}/Sub_Ghz/rf_repetition.c
    ${M1_ROOT}/Sub_Ghz/subghz_mod_suggest.c
)
target_include_directories(test_rf_scan_plan PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_scan_plan PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_scan_plan PRIVATE sanitizers)
endif()
add_test(NAME rf_scan_plan COMMAND test_rf_scan_plan)

# rf_ook_fsk — OOK-vs-FSK classifier from an RSSI burst
add_executable(test_rf_ook_fsk
    test_rf_ook_fsk.c
    ${M1_ROOT}/Sub_Ghz/rf_ook_fsk.c
)
target_include_directories(test_rf_ook_fsk PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_ook_fsk PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_ook_fsk PRIVATE sanitizers)
endif()
add_test(NAME rf_ook_fsk COMMAND test_rf_ook_fsk)

# rf_timing_capture — RSSI-burst → mark/space timing converter
add_executable(test_rf_timing_capture
    test_rf_timing_capture.c
    ${M1_ROOT}/Sub_Ghz/rf_timing_capture.c
)
target_include_directories(test_rf_timing_capture PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_rf_timing_capture PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_timing_capture PRIVATE sanitizers)
endif()
add_test(NAME rf_timing_capture COMMAND test_rf_timing_capture)

# ------------------------------------------------------------------
# Module under test: subghz_registry_decode_try_fn
# Canonical SubGhzRawDecodeTryFn bridge extracted from
# subghz_decode_try_fn.c.  Tests cover:
#   - pulse_buf copy into subghz_decenc_ctl (pulse_times + npulsecount)
#   - all decoders are scanned when none match
#   - continue scanning when decode() succeeds but subghz_decenc_read() fails
#   - correct result fields when both decode() and decenc_read() succeed
#   - early return (no further scan) after first successful match
#   - NULL user_ctx is accepted
#
# The test file provides a 3-entry mini registry + controllable stubs
# for subghz_decenc_ctl and subghz_decenc_read instead of the full
# production registry, so each control-flow branch can be driven in isolation.
# ------------------------------------------------------------------
add_executable(test_subghz_decode_try_fn
    test_subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
)
target_include_directories(test_subghz_decode_try_fn PRIVATE
    ${STUBS_DIR}            # stm32h5xx_hal.h, m1_io_defs.h
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_decode_try_fn PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_decode_try_fn PRIVATE sanitizers)
endif()
add_test(NAME subghz_decode_try_fn COMMAND test_subghz_decode_try_fn)

# ------------------------------------------------------------------
# Module under test: subghz_protocol_ignore (Protocol Filter ignore-list)
# Pure bitset + hex serialize + name helpers (registry-backed).
# ------------------------------------------------------------------
add_executable(test_subghz_protocol_ignore
    test_subghz_protocol_ignore.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
)
target_include_directories(test_subghz_protocol_ignore PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_protocol_ignore PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_protocol_ignore PRIVATE sanitizers)
endif()
add_test(NAME subghz_protocol_ignore COMMAND test_subghz_protocol_ignore)

# ------------------------------------------------------------------
# Module under test: subghz_playlist_parser (Flipper→M1 path remapping)
# Extracted from m1_subghz_scene_playlist.c — converts Flipper-style
# paths (/ext/subghz/...) to M1 convention (/SUBGHZ/...).
# Pure string manipulation, zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_playlist_parser
    test_subghz_playlist_parser.c
    ${M1_ROOT}/Sub_Ghz/subghz_playlist_parser.c
)
target_include_directories(test_subghz_playlist_parser PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_playlist_parser PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_playlist_parser PRIVATE sanitizers)
endif()
add_test(NAME subghz_playlist_parser COMMAND test_subghz_playlist_parser)

# ------------------------------------------------------------------
# Module under test: subghz_block_decoder (bit accumulation helpers)
# Header-only — tests the inline functions used by ALL protocol decoders
# for bit-by-bit data accumulation (64-bit and 128-bit), plus dedup hash.
# ------------------------------------------------------------------
add_executable(test_subghz_block_decoder
    test_subghz_block_decoder.c
)
target_include_directories(test_subghz_block_decoder PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_block_decoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_block_decoder PRIVATE sanitizers)
endif()
add_test(NAME subghz_block_decoder COMMAND test_subghz_block_decoder)

# ------------------------------------------------------------------
# Module under test: subghz_block_encoder (bit-array + upload gen)
# Header-only — tests MSB-first bit-array set/get and NRZ-style upload
# generation from bit arrays.  Depends on level_duration + blocks_math.
# ------------------------------------------------------------------
add_executable(test_subghz_block_encoder
    test_subghz_block_encoder.c
)
target_include_directories(test_subghz_block_encoder PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_block_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_block_encoder PRIVATE sanitizers)
endif()
add_test(NAME subghz_block_encoder COMMAND test_subghz_block_encoder)

# ------------------------------------------------------------------
# Module under test: Manchester codec (decoder + encoder state machines)
# Header-only — tests the table-driven Manchester decoder and the
# Manchester encoder used by Marantec, Somfy, FAAC and other protocols.
# Includes round-trip tests (encode→decode).
# ------------------------------------------------------------------
add_executable(test_subghz_manchester_codec
    test_subghz_manchester_codec.c
)
target_include_directories(test_subghz_manchester_codec PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_manchester_codec PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_manchester_codec PRIVATE sanitizers)
endif()
add_test(NAME subghz_manchester_codec COMMAND test_subghz_manchester_codec)

# ------------------------------------------------------------------
# Module under test: datatypes_utils (hex/bin/decimal conversions)
# Pure string/numeric conversions used in Sub-GHz parsing and UI.
# ------------------------------------------------------------------
add_executable(test_datatypes_utils
    test_datatypes_utils.c
    ${M1_ROOT}/Sub_Ghz/datatypes_utils.c
)
target_include_directories(test_datatypes_utils PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_datatypes_utils PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_datatypes_utils PRIVATE sanitizers)
endif()
add_test(NAME datatypes_utils COMMAND test_datatypes_utils)

# ------------------------------------------------------------------
# Module under test: menu layout helpers (m1_menu_item_h, m1_menu_max_visible)
# Constants and M1_MENU_VIS() come from the production m1_scene.h header.
# Function implementations are inlined in the test (m1_scene.c has
# heavy HAL/RTOS deps).
# ------------------------------------------------------------------
add_executable(test_menu_layout
    test_menu_layout.c
)
target_include_directories(test_menu_layout PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_menu_layout PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_menu_layout PRIVATE sanitizers)
endif()
add_test(NAME menu_layout COMMAND test_menu_layout)

# ------------------------------------------------------------------
# ------------------------------------------------------------------
# Module under test: esp_queue (linked-list queue for SPI AT transport)
# Bug context: esp_queue_get() freed the dequeued node BEFORE clearing
# q->rear, creating a use-after-free race when the SPI transport task
# called esp_queue_put() concurrently.  BLE spam's rapid AT command
# cycling amplified the race window, causing heap corruption and crash.
# FreeRTOS stubs are provided so the module compiles on the host.
# ------------------------------------------------------------------
add_executable(test_esp_queue
    test_esp_queue.c
    ${M1_ROOT}/Esp_spi_at/examples/at_spi_master/spi/stm32/main/esp_queue.c
)
target_include_directories(test_esp_queue PRIVATE
    ${STUBS_DIR}            # FreeRTOS.h, task.h (no-op vTaskSuspendAll/xTaskResumeAll)
    ${M1_ROOT}/Esp_spi_at/examples/at_spi_master/spi/stm32/main
)
target_link_libraries(test_esp_queue PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp_queue PRIVATE sanitizers)
endif()
add_test(NAME esp_queue COMMAND test_esp_queue)

# ------------------------------------------------------------------
# Module under test: flipper_rfid (RFID protocol name mapping)
# Tests flipper_rfid_parse_protocol() — maps Flipper .rfid protocol
# names to M1 LFRFIDProtocol enum values.  Covers all 30+ protocols
# including aliases and case-insensitive matching.
# Stubs: ff.h, lfrfid.h (protocol enum only), FreeRTOS.h, queue.h,
#        stream_buffer.h, stm32h5xx_hal.h
# ------------------------------------------------------------------
add_executable(test_flipper_rfid
    test_flipper_rfid.c
    ${M1_ROOT}/m1_csrc/flipper_rfid.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
)
target_include_directories(test_flipper_rfid PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_flipper_rfid PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flipper_rfid PRIVATE sanitizers)
endif()
add_test(NAME flipper_rfid COMMAND test_flipper_rfid)

# ------------------------------------------------------------------
# Module under test: flipper_ir (IR protocol mapping + hex conversion)
# Tests flipper_ir_proto_to_irmp() and flipper_ir_irmp_to_proto() —
# bidirectional mapping between Flipper IR names and IRMP protocol IDs.
# Stubs: ff.h, irmp.h (protocol constants only)
# ------------------------------------------------------------------
add_executable(test_flipper_ir
    test_flipper_ir.c
    ${M1_ROOT}/m1_csrc/flipper_ir.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${M1_ROOT}/m1_csrc/ir_signal_record.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_flipper_ir PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_flipper_ir PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flipper_ir PRIVATE sanitizers)
endif()
add_test(NAME flipper_ir COMMAND test_flipper_ir)

# ------------------------------------------------------------------
# Module under test: ir_cust_name (pure-logic name sanitizer)
# Tests ir_cust_sanitize_name() without HAL/RTOS/FatFS dependencies.
# ------------------------------------------------------------------
add_executable(test_ir_cust_name
    test_ir_cust_name.c
    ${M1_ROOT}/m1_csrc/ir_cust_name.c
)
target_include_directories(test_ir_cust_name PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_ir_cust_name PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_cust_name PRIVATE sanitizers)
endif()
add_test(NAME ir_cust_name COMMAND test_ir_cust_name)

# ------------------------------------------------------------------
# Module under test: flipper_ir_custom extensions
# Tests flipper_ir_rename_signal(), flipper_ir_delete_signal(),
# flipper_ir_append_signal(), and flipper_ir_raw_feed_t.
# Uses real temp files via the ff.h stdio stub so the full
# streaming-rewrite path (read → temp → rename → replace) is
# exercised end-to-end.
# Stubs: ff.h, irmp.h (protocol constants only)
# ------------------------------------------------------------------
add_executable(test_flipper_ir_custom
    test_flipper_ir_custom.c
    ${M1_ROOT}/m1_csrc/flipper_ir.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${M1_ROOT}/m1_csrc/ir_signal_record.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_flipper_ir_custom PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_flipper_ir_custom PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flipper_ir_custom PRIVATE sanitizers)
endif()
add_test(NAME flipper_ir_custom COMMAND test_flipper_ir_custom)

# ------------------------------------------------------------------
# Module under test: flipper_nfc (NFC device type mapping)
# Tests flipper_nfc_parse_type() — maps ~60 Flipper NFC device type
# strings (NTAG, Mifare Classic, DESFire, FeliCa, ISO15693, SLIX,
# ST25TB) to flipper_nfc_type_t enum values.
# Stubs: ff.h
# ------------------------------------------------------------------
add_executable(test_flipper_nfc
    test_flipper_nfc.c
    ${M1_ROOT}/m1_csrc/flipper_nfc.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
    ${M1_ROOT}/m1_csrc/nfc_file_parse.c
)
target_include_directories(test_flipper_nfc PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_flipper_nfc PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flipper_nfc PRIVATE sanitizers)
endif()
add_test(NAME flipper_nfc COMMAND test_flipper_nfc)

# ------------------------------------------------------------------
# Module under test: lfrfid_manchester (LFRFID Manchester decoder)
# Tests manch_init(), manch_push_bit(), manch_get_bit(), manch_is_full(),
# and manch_feed_events() — the generic Manchester decoder used by
# EM4100, Viking, FDX-B, Electra, Gallagher, etc.
# Stubs: lfrfid.h (evt_t + FRAME_CHUNK_SIZE only), app_freertos.h,
#        cmsis_os.h, main.h
# The real lfrfid_manchester.c includes real lfrfid.h (same dir) which
# chains to lfrfid_hal.h needing TIM_HandleTypeDef — force-include
# the stm32h5xx_hal.h stub to provide it.
# ------------------------------------------------------------------
add_executable(test_lfrfid_manchester
    test_lfrfid_manchester.c
    ${M1_ROOT}/lfrfid/lfrfid_manchester.c
)
target_include_directories(test_lfrfid_manchester PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
)
target_compile_options(test_lfrfid_manchester PRIVATE
    -include ${STUBS_DIR}/stm32h5xx_hal.h
)
target_link_libraries(test_lfrfid_manchester PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_manchester PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_manchester COMMAND test_lfrfid_manchester)

# ------------------------------------------------------------------
# LF RFID protocol decoders: stock FDX-B framing and EM4100 normalization.
# ------------------------------------------------------------------
add_executable(test_lfrfid_protocols
    test_lfrfid_protocols.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_em4100.c
)
target_include_directories(test_lfrfid_protocols PRIVATE
    ${M1_ROOT}/lfrfid
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_compile_options(test_lfrfid_protocols PRIVATE
    -include ${STUBS_DIR}/stm32h5xx_hal.h
)
target_link_libraries(test_lfrfid_protocols PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_protocols PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_protocols COMMAND test_lfrfid_protocols)

# ------------------------------------------------------------------
# Module under test: m1_pet_tag (Pet Tag Scanner FDX-B decoder)
# Pure logic — decodes FDX-B payload into country/national/animal fields.
# ------------------------------------------------------------------
add_executable(test_pet_tag
    test_pet_tag.c
    ${M1_ROOT}/m1_csrc/m1_pet_tag.c
)
target_include_directories(test_pet_tag PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_pet_tag PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pet_tag PRIVATE sanitizers)
endif()
add_test(NAME pet_tag COMMAND test_pet_tag)

# ------------------------------------------------------------------
# LF-RFID wire-format regressions against Flipper-compatible waveforms.
# ------------------------------------------------------------------
add_executable(test_lfrfid_remaining
    test_lfrfid_remaining.c
    lfrfid_protocol_test_utils.c
    lfrfid_protocol_test_stubs.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_em4100.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_h10301.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_hid_generic.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_fdx_a.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_fdx_b.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_indala26.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_awid.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_pyramid.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_paradox.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_ioprox.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_hid_ex.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_viking.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_electra.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_gallagher.c
    ${M1_ROOT}/m1_csrc/gallagher_table.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_jablotron.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_pac_stanley.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_securakey.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_gproxii.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_noralsy.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_idteck.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_keri.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_nexwatch.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_indala224.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_insta_fob.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol.c
    ${M1_ROOT}/lfrfid/lfrfid_manchester.c
    ${M1_ROOT}/lfrfid/lfrfid_encoding.c
)
target_include_directories(test_lfrfid_remaining PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
    ${M1_ROOT}/m1_csrc
)
target_compile_options(test_lfrfid_remaining PRIVATE
    -include ${STUBS_DIR}/stm32h5xx_hal.h
)
target_link_libraries(test_lfrfid_remaining PRIVATE unity m)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_remaining PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_remaining COMMAND test_lfrfid_remaining)

add_executable(test_lfrfid_fdx_a
    test_lfrfid_fdx_a.c
    lfrfid_protocol_test_stubs.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_fdx_a.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_h10301.c
)
target_include_directories(test_lfrfid_fdx_a PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_fdx_a PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_fdx_a PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_fdx_a COMMAND test_lfrfid_fdx_a)

add_executable(test_lfrfid_fdx_b
    test_lfrfid_fdx_b.c
    lfrfid_protocol_test_stubs.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_fdx_b.c
)
target_include_directories(test_lfrfid_fdx_b PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_fdx_b PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_fdx_b PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_fdx_b COMMAND test_lfrfid_fdx_b)

add_executable(test_lfrfid_hid_generic
    test_lfrfid_hid_generic.c
    lfrfid_protocol_test_stubs.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_hid_generic.c
    ${M1_ROOT}/lfrfid/lfrfid_protocol_h10301.c
)
target_include_directories(test_lfrfid_hid_generic PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_hid_generic PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_hid_generic PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_hid_generic COMMAND test_lfrfid_hid_generic)

# ------------------------------------------------------------------
# PicoPass standard/elite KDF and authentication MAC reference vectors.
# ------------------------------------------------------------------
add_executable(test_picopass_cipher
    test_picopass_cipher.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_cipher.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_des.c
)
target_include_directories(test_picopass_cipher PRIVATE
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass
)
target_link_libraries(test_picopass_cipher PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_picopass_cipher PRIVATE sanitizers)
endif()
add_test(NAME picopass_cipher COMMAND test_picopass_cipher)

add_executable(test_nfc_ulc_auth
    test_nfc_ulc_auth.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/nfc_ulc_auth.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_des.c
)
target_include_directories(test_nfc_ulc_auth PRIVATE
    ${M1_ROOT}/NFC/NFC_drv/legacy
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass
)
target_link_libraries(test_nfc_ulc_auth PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_ulc_auth PRIVATE sanitizers)
endif()
add_test(NAME nfc_ulc_auth COMMAND test_nfc_ulc_auth)

# PicoPass transport mode and timing with a mocked RFAL decoder.
add_executable(test_picopass_poller
    test_picopass_poller.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_poller.c
)
target_compile_definitions(test_picopass_poller PRIVATE RFAL_RF_TEST_EXTERNAL)
target_include_directories(test_picopass_poller PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass
)
target_link_libraries(test_picopass_poller PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_picopass_poller PRIVATE sanitizers)
endif()
add_test(NAME picopass_poller COMMAND test_picopass_poller)

add_executable(test_nfc_iclass_status
    test_nfc_iclass_status.c
    ${M1_ROOT}/m1_csrc/nfc_iclass_status.c
)
target_include_directories(test_nfc_iclass_status PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass
)
target_link_libraries(test_nfc_iclass_status PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_iclass_status PRIVATE sanitizers)
endif()
add_test(NAME nfc_iclass_status COMMAND test_nfc_iclass_status)

add_executable(test_picopass_loclass
    test_picopass_loclass.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_loclass.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_cipher.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_des.c
)
target_include_directories(test_picopass_loclass PRIVATE
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass
)
target_link_libraries(test_picopass_loclass PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_picopass_loclass PRIVATE sanitizers)
endif()
if(NOT MSVC)
    target_compile_options(test_picopass_loclass PRIVATE -O2)
endif()
add_test(NAME picopass_loclass COMMAND test_picopass_loclass)

# ------------------------------------------------------------------
# lfrfid_uid_copy: pure clamp helper, no HAL/RTOS/FatFs deps at all.
# ------------------------------------------------------------------
add_executable(test_lfrfid_uid_copy
    test_lfrfid_uid_copy.c
    ${M1_ROOT}/lfrfid/lfrfid_uid_copy.c
)
target_include_directories(test_lfrfid_uid_copy PRIVATE
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_uid_copy PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_uid_copy PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_uid_copy COMMAND test_lfrfid_uid_copy)

# ------------------------------------------------------------------
# lfrfid_carrier: pure carrier-cycling state machine, no HAL/RTOS deps.
# Regression: 128 kHz pet-chip carrier must be swept (125/128/134.2 kHz).
# ------------------------------------------------------------------
add_executable(test_lfrfid_carrier
    test_lfrfid_carrier.c
    ${M1_ROOT}/lfrfid/lfrfid_carrier.c
)
target_include_directories(test_lfrfid_carrier PRIVATE
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_carrier PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_carrier PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_carrier COMMAND test_lfrfid_carrier)

add_executable(test_lfrfid_raw_file
    test_lfrfid_raw_file.c
    ${M1_ROOT}/lfrfid/lfrfid_raw_file.c
)
target_include_directories(test_lfrfid_raw_file PRIVATE
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_raw_file PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_raw_file PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_raw_file COMMAND test_lfrfid_raw_file)

add_executable(test_lfrfid_raw_emulate
    test_lfrfid_raw_emulate.c
    ${M1_ROOT}/lfrfid/lfrfid_raw_emulate.c
    ${M1_ROOT}/lfrfid/lfrfid_raw_file.c
)
target_include_directories(test_lfrfid_raw_emulate PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_raw_emulate PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_raw_emulate PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_raw_emulate COMMAND test_lfrfid_raw_emulate)

# ------------------------------------------------------------------
# TIM5 calls ISR-safe FreeRTOS APIs, so its priority must not exceed the
# kernel's syscall ceiling (numerically lower means higher priority).
# ------------------------------------------------------------------
add_executable(test_lfrfid_irq_priority
    test_lfrfid_irq_priority.c
)
target_include_directories(test_lfrfid_irq_priority PRIVATE
    ${M1_ROOT}/lfrfid
    ${STUBS_DIR}
)
target_compile_options(test_lfrfid_irq_priority PRIVATE
    -include ${STUBS_DIR}/stm32h5xx_hal.h
)
target_link_libraries(test_lfrfid_irq_priority PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_irq_priority PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_irq_priority COMMAND test_lfrfid_irq_priority)

# ------------------------------------------------------------------
# lfrfid_tpms_power: TPMS activation supply ownership and restoration.
# ------------------------------------------------------------------
add_executable(test_lfrfid_tpms_power
    test_lfrfid_tpms_power.c
)
target_include_directories(test_lfrfid_tpms_power PRIVATE
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_lfrfid_tpms_power PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lfrfid_tpms_power PRIVATE sanitizers)
endif()
add_test(NAME lfrfid_tpms_power COMMAND test_lfrfid_tpms_power)

# ------------------------------------------------------------------
# Module under test: t5577_timing (T5577 write-timing constants)
# Regression test for the da-pingwing timing bug fix: the previous
# WRITE_GAP=18 + DATA_1=56 gave a "1" bit gap-to-gap of 74 Tc,
# exceeding the T5577 datasheet max of 64 Tc. Fixed to 10+46=56 Tc.
# The test includes only t5577_timing.h (pure defines, no HAL needed).
# ------------------------------------------------------------------
add_executable(test_t5577_timing
    test_t5577_timing.c
)
target_include_directories(test_t5577_timing PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_t5577_timing PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_t5577_timing PRIVATE sanitizers)
endif()
add_test(NAME t5577_timing COMMAND test_t5577_timing)


# Tests the asset name filtering function from m1_fw_source.c.
# Pure string matching — include suffix + space-separated exclude suffixes.
# Uses a standalone copy of the function to avoid HAL/HTTP/FatFS deps.
# ------------------------------------------------------------------
add_executable(test_fw_source_filter
    test_fw_source_filter.c
    ${STUBS_DIR}/fw_source_filter_impl.c
)
target_include_directories(test_fw_source_filter PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_fw_source_filter PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fw_source_filter PRIVATE sanitizers)
endif()
add_test(NAME fw_source_filter COMMAND test_fw_source_filter)

add_executable(test_fw_source_config
    test_fw_source_config.c
    ${M1_ROOT}/m1_csrc/m1_fw_source.c
    ${M1_ROOT}/m1_csrc/flipper_file.c
)
target_include_directories(test_fw_source_config PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Drivers/u8g2_csrc
)
target_compile_options(test_fw_source_config PRIVATE "SHELL:-ffunction-sections -include main.h -include m1_system.h")
target_link_options(test_fw_source_config PRIVATE -Wl,--gc-sections)
target_link_libraries(test_fw_source_config PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fw_source_config PRIVATE sanitizers)
endif()
add_test(NAME fw_source_config COMMAND test_fw_source_config)

add_executable(test_fw_source_releases
    test_fw_source_releases.c
    ${M1_ROOT}/m1_csrc/m1_fw_source.c
    ${M1_ROOT}/m1_csrc/m1_json_mini.c
)
target_include_directories(test_fw_source_releases PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Drivers/u8g2_csrc
)
target_compile_options(test_fw_source_releases PRIVATE "SHELL:-ffunction-sections -include main.h -include m1_system.h")
target_link_options(test_fw_source_releases PRIVATE -Wl,--gc-sections)
target_link_libraries(test_fw_source_releases PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fw_source_releases PRIVATE sanitizers)
endif()
add_test(NAME fw_source_releases COMMAND test_fw_source_releases)

add_executable(test_ota_assets
    test_ota_assets.c
    ${M1_ROOT}/m1_csrc/m1_ota_assets.c
    ${M1_ROOT}/m1_csrc/m1_file_util.c
    ${M1_ROOT}/m1_csrc/espnow_file_transfer.c
)
target_include_directories(test_ota_assets PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_ota_assets PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ota_assets PRIVATE sanitizers)
endif()
add_test(NAME ota_assets COMMAND test_ota_assets)

# ------------------------------------------------------------------
# Module under test: RPC CRC-16/CCITT (frame integrity)
# Tests the shared table-driven CRC-16 used by the M1 RPC binary protocol.
# ------------------------------------------------------------------
add_executable(test_rpc_crc16
    test_rpc_crc16.c
    ${STUBS_DIR}/rpc_crc16_impl.c
    ${M1_ROOT}/m1_csrc/crc16_ccitt.c
)
target_include_directories(test_rpc_crc16 PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rpc_crc16 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_crc16 PRIVATE sanitizers)
endif()
add_test(NAME rpc_crc16 COMMAND test_rpc_crc16)

# ------------------------------------------------------------------
# Module under test: RPC frame parser state machine
# Tests byte-at-a-time frame parsing, CRC validation, length checks,
# garbage rejection, and recovery after bad frames.
# Uses standalone copies of the CRC and parser state machine.
# ------------------------------------------------------------------
add_executable(test_rpc_parse
    test_rpc_parse.c
    ${STUBS_DIR}/rpc_parse_impl.c
    ${STUBS_DIR}/rpc_crc16_impl.c
    ${M1_ROOT}/m1_csrc/crc16_ccitt.c
)
target_include_directories(test_rpc_parse PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rpc_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rpc_parse PRIVATE sanitizers)
endif()
add_test(NAME rpc_parse COMMAND test_rpc_parse)

# ------------------------------------------------------------------
# Module under test: file browser utilities (sorting, extension, path)
# Tests pure-logic functions from m1_file_browser.c: case conversion,
# directory-first qsort comparator, extension matching, file type
# classification, and path concatenation.
# Uses standalone copies to avoid u8g2/FatFS/HAL dependencies.
# ------------------------------------------------------------------
add_executable(test_file_browser
    test_file_browser.c
    ${STUBS_DIR}/file_browser_impl.c
)
target_include_directories(test_file_browser PRIVATE
    ${STUBS_DIR}
)
target_link_libraries(test_file_browser PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_file_browser PRIVATE sanitizers)
endif()
add_test(NAME file_browser COMMAND test_file_browser)

# ------------------------------------------------------------------
# Module under test: http_client URL parser (parse_url)
# Tests URL decomposition into host, port, path, and is_https flag.
# The is_https flag is critical for OTA: it triggers the SSL connection
# path (AT+CIPSTART="SSL") which requires SNTP + CIPSSLCCONF setup.
# Uses a standalone copy (http_client_parse_impl.c) because the
# production m1_http_client.c has ESP32 SPI and HAL dependencies.
# Bug context: OTA download "Connection failed" — SSL handshake failed
# because tcp_connect() did not configure SNTP or SSL cert verification.
# ------------------------------------------------------------------
add_executable(test_http_client_parse
    test_http_client_parse.c
    ${STUBS_DIR}/http_client_parse_impl.c
)
target_include_directories(test_http_client_parse PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_http_client_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_http_client_parse PRIVATE sanitizers)
endif()
add_test(NAME http_client_parse COMMAND test_http_client_parse)

# ------------------------------------------------------------------
# Module under test: settings_parse_hex_color
# Pure function — parses "#RRGGBB" / "RRGGBB" hex string into RGB bytes.
# Uses a standalone copy because m1_settings.c has FatFS/u8g2 dependencies.
# ------------------------------------------------------------------
add_executable(test_settings_hex_color
    test_settings_hex_color.c
    ${STUBS_DIR}/settings_hex_color_extract.c
)
target_include_directories(test_settings_hex_color PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_settings_hex_color PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_settings_hex_color PRIVATE sanitizers)
endif()
add_test(NAME settings_hex_color COMMAND test_settings_hex_color)

# ------------------------------------------------------------------
# Module under test: m1_led_color_ease
# Pure function — Gaussian drop-off easing of RGB channels by battery level.
# Compiles directly from production source (no hardware dependencies).
# ------------------------------------------------------------------
add_executable(test_led_color_ease
    test_led_color_ease.c
    ${M1_ROOT}/m1_csrc/m1_led_color.c
)
target_include_directories(test_led_color_ease PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_led_color_ease PRIVATE unity)
if(NOT MSVC)
    target_link_libraries(test_led_color_ease PRIVATE m)
endif()
if(TARGET sanitizers)
    target_link_libraries(test_led_color_ease PRIVATE sanitizers)
endif()
add_test(NAME led_color_ease COMMAND test_led_color_ease)

# ------------------------------------------------------------------
# Module under test: m1_rgb_backlight
# Pure helpers — HSV/RGB conversion and animation math.
# ------------------------------------------------------------------
add_executable(test_rgb_backlight
    test_rgb_backlight.c
    ${M1_ROOT}/m1_csrc/m1_rgb_backlight.c
)
target_include_directories(test_rgb_backlight PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rgb_backlight PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rgb_backlight PRIVATE sanitizers)
endif()
add_test(NAME rgb_backlight COMMAND test_rgb_backlight)

# Module under test: ir_signal_record (IR Universal Remote pure-logic helpers)
# Extracted from m1_ir_universal.c — zero HAL/RTOS/FatFS deps.
# Covers:
#   ir_map_flipper_protocol()  — Flipper protocol name → IRMP protocol ID
#   ir_is_ir_file()            — ".ir" extension check
#   ir_path_append()           — path component append with buffer-size guard
#   ir_path_go_up()            — navigate one level up in a path
#   ir_str_contains_icase()    — case-insensitive substring search
# Stubs: irmp.h (protocol constants only)
# ------------------------------------------------------------------
add_executable(test_subghz_cli_parse
    test_subghz_cli_parse.c
    ${M1_ROOT}/Sub_Ghz/subghz_cli_parse.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_subghz_cli_parse PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_cli_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_cli_parse PRIVATE sanitizers)
endif()
add_test(NAME subghz_cli_parse COMMAND test_subghz_cli_parse)

add_executable(test_ir_signal_record
    test_ir_signal_record.c
    ${M1_ROOT}/m1_csrc/ir_signal_record.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_ir_signal_record PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_ir_signal_record PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_signal_record PRIVATE sanitizers)
endif()
add_test(NAME ir_signal_record COMMAND test_ir_signal_record)

# ------------------------------------------------------------------
# Module under test: esp32 update progress percentage
# Pure math for the firmware-update progress bar.
# ------------------------------------------------------------------
add_executable(test_esp32_progress
    test_esp32_progress.c
)
target_include_directories(test_esp32_progress PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_progress PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_progress PRIVATE sanitizers)
endif()
add_test(NAME esp32_progress COMMAND test_esp32_progress)

# Pure math for the STM32 (Hapax) self firmware-update progress bar.
# ------------------------------------------------------------------
add_executable(test_fw_progress
    test_fw_progress.c
)
target_include_directories(test_fw_progress PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_fw_progress PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fw_progress PRIVATE sanitizers)
endif()
add_test(NAME fw_progress COMMAND test_fw_progress)

# ------------------------------------------------------------------
# Module under test: esp32 fw-update scratch-buffer guard
# Pure logic (allocator injected) — regression for the SD image-select crash.
# ------------------------------------------------------------------
add_executable(test_esp32_fw_update
    test_esp32_fw_update.c
)
target_include_directories(test_esp32_fw_update PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_fw_update PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_fw_update PRIVATE sanitizers)
endif()
add_test(NAME esp32_fw_update COMMAND test_esp32_fw_update)

# ------------------------------------------------------------------
# Module under test: STM32 firmware CRC header format selection
# Pure logic — regression for C3 CRC2 images being treated as stock CRCs.
# ------------------------------------------------------------------
add_executable(test_fw_crc_format
    test_fw_crc_format.c
)
target_include_directories(test_fw_crc_format PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_fw_crc_format PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fw_crc_format PRIVATE sanitizers)
endif()
add_test(NAME fw_crc_format COMMAND test_fw_crc_format)

# ------------------------------------------------------------------
# Module under test: M1 self-flash ESP32 IRQ mask session state machine
# Pure logic — regression ported from bedge117/M1 C3.164 (self-flash
# data-phase reset from unmasking ESP IRQs between erase and first chunk).
# ------------------------------------------------------------------
add_executable(test_fw_selfflash_mask
    test_fw_selfflash_mask.c
    ${M1_ROOT}/m1_csrc/m1_fw_selfflash_mask.c
)
target_include_directories(test_fw_selfflash_mask PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_fw_selfflash_mask PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_fw_selfflash_mask PRIVATE sanitizers)
endif()
add_test(NAME fw_selfflash_mask COMMAND test_fw_selfflash_mask)

# ------------------------------------------------------------------
# Module under test: str_contains_icase (IR Universal Remote search helper)
# Pure function — case-insensitive substring search used by IRDB search.
# Uses a standalone copy because m1_ir_universal.c has HAL/RTOS dependencies.
# ------------------------------------------------------------------
add_executable(test_ir_search
    test_ir_search.c
    ${M1_ROOT}/m1_csrc/ir_signal_record.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_ir_search PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_ir_search PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_search PRIVATE sanitizers)
endif()
add_test(NAME ir_search COMMAND test_ir_search)

# ------------------------------------------------------------------
# Module under test: ir_cmd_parse (KV-reader vtable abstraction)
# Decouples parse_ir_signal_block() from FatFS via ir_block_reader_t.
# No FatFS or HAL stubs needed — tests use a string-backed reader.
# ------------------------------------------------------------------
add_executable(test_ir_cmd_parse
    test_ir_cmd_parse.c
    ${M1_ROOT}/m1_csrc/ir_signal_record.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_ir_cmd_parse PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_ir_cmd_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_cmd_parse PRIVATE sanitizers)
endif()
add_test(NAME ir_cmd_parse COMMAND test_ir_cmd_parse)

# ------------------------------------------------------------------
# Module under test: ir_button_map
# Pure-logic button-to-command mapping — no HAL, RTOS, FatFS, or display deps.
# Extracted from m1_ir_quick_remote.c.
# ------------------------------------------------------------------
add_executable(test_ir_button_map
    test_ir_button_map.c
    ${M1_ROOT}/m1_csrc/ir_button_map.c
    ${M1_ROOT}/m1_csrc/ir_signal_record.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_ir_button_map PRIVATE
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_ir_button_map PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_button_map PRIVATE sanitizers)
endif()
add_test(NAME ir_button_map COMMAND test_ir_button_map)

# ------------------------------------------------------------------
# Module under test: system_dashboard
# Pure-logic helpers — uptime formatting, SD status text.
# Compiles m1_system_dashboard_helpers.c directly (no HAL dependencies).
# ------------------------------------------------------------------
add_executable(test_system_dashboard
    test_system_dashboard.c
    ${M1_ROOT}/m1_csrc/m1_system_dashboard_helpers.c
)
target_include_directories(test_system_dashboard PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_system_dashboard PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_system_dashboard PRIVATE sanitizers)
endif()
add_test(NAME system_dashboard COMMAND test_system_dashboard)
# Module under test: hex_viewer (format_row + ascii_preview)
# Pure functions — hex/ASCII formatting with no hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_hex_viewer
    test_hex_viewer.c
    ${M1_ROOT}/apps/tools/src/hex_viewer.c
)
target_include_directories(test_hex_viewer PRIVATE
    ${M1_ROOT}/apps/tools/src
)
target_link_libraries(test_hex_viewer PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_hex_viewer PRIVATE sanitizers)
endif()
add_test(NAME hex_viewer COMMAND test_hex_viewer)
# Module under test: nfc_poller (mfc_is_classic_sak)
# Pure function — SAK-to-MIFARE-Classic classifier.
# Compiles the production nfc_poller_helpers.c directly (single source of truth).
# ------------------------------------------------------------------
add_executable(test_nfc_poller
    test_nfc_poller.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/nfc_poller_helpers.c
)
target_include_directories(test_nfc_poller PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_nfc_poller PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_poller PRIVATE sanitizers)
endif()
add_test(NAME nfc_poller COMMAND test_nfc_poller)

add_executable(test_nfc_listener
    test_nfc_listener.c
    ${M1_ROOT}/m1_csrc/settings_key_visibility.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass/picopass_listener_blocks.c
    ${M1_ROOT}/NFC/NFC_drv/common/nfc_classic_key.c
)
target_include_directories(test_nfc_listener PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/common
    ${M1_ROOT}/NFC/NFC_drv/legacy
    ${M1_ROOT}/NFC/NFC_drv/legacy/picopass
)
target_link_libraries(test_nfc_listener PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_listener PRIVATE sanitizers)
endif()
add_test(NAME nfc_listener COMMAND test_nfc_listener)

add_executable(test_nfc_worker_lifecycle
    test_nfc_worker_lifecycle.c
)
target_compile_definitions(test_nfc_worker_lifecycle PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_nfc_worker_lifecycle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_worker_lifecycle PRIVATE sanitizers)
endif()
add_test(NAME nfc_worker_lifecycle COMMAND test_nfc_worker_lifecycle)

add_executable(test_nfc_felica
    test_nfc_felica.c
    ${M1_ROOT}/m1_csrc/nfc_felica.c
)
target_include_directories(test_nfc_felica PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_felica PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_felica PRIVATE sanitizers)
endif()
add_test(NAME nfc_felica COMMAND test_nfc_felica)

add_executable(test_nfc_nfcv_listener
    test_nfc_nfcv_listener.c
    ${M1_ROOT}/m1_csrc/nfc_nfcv_listener.c
)
target_include_directories(test_nfc_nfcv_listener PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_nfcv_listener PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_nfcv_listener PRIVATE sanitizers)
endif()
add_test(NAME nfc_nfcv_listener COMMAND test_nfc_nfcv_listener)

add_executable(test_nfc_slix_listener
    test_nfc_slix_listener.c
    ${M1_ROOT}/m1_csrc/nfc_slix_listener.c
    ${M1_ROOT}/m1_csrc/nfc_nfcv_listener.c
    ${M1_ROOT}/m1_csrc/nfc_slix.c
)
target_include_directories(test_nfc_slix_listener PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_slix_listener PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_slix_listener PRIVATE sanitizers)
endif()
add_test(NAME nfc_slix_listener COMMAND test_nfc_slix_listener)

add_executable(test_nfc_aic
    test_nfc_aic.c
    ${M1_ROOT}/m1_csrc/nfc_aic.c
)
target_compile_definitions(test_nfc_aic PRIVATE M1_ROOT="${M1_ROOT}")
target_include_directories(test_nfc_aic PRIVATE ${M1_ROOT}/m1_csrc)
target_link_libraries(test_nfc_aic PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_aic PRIVATE sanitizers)
endif()
add_test(NAME nfc_aic COMMAND test_nfc_aic)

add_executable(test_nfc_supported
    test_nfc_supported.c
    ${M1_ROOT}/m1_csrc/nfc_supported.c
    ${M1_ROOT}/m1_csrc/gallagher_table.c
    ${M1_ROOT}/m1_csrc/sha1_oneblock.c
    ${M1_ROOT}/m1_csrc/nfc_mosgortrans.c
    ${M1_ROOT}/m1_csrc/m1_clock_util.c
)
target_include_directories(test_nfc_supported PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_supported PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_supported PRIVATE sanitizers)
endif()
add_test(NAME nfc_supported COMMAND test_nfc_supported)

# Module under test: m1_clock_util
# Pure functions — leap year, days-in-month, timezone offset.
# Compiles directly from production source (no hardware dependencies).
# ------------------------------------------------------------------
add_executable(test_clock
    test_clock.c
    ${M1_ROOT}/m1_csrc/m1_clock_util.c
)
target_include_directories(test_clock PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_clock PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_clock PRIVATE sanitizers)
endif()
add_test(NAME clock COMMAND test_clock)
# ------------------------------------------------------------------
# Module under test: subghz_secplus_v1_encoder
# Pure-logic ternary OOK packet encoder for Security+ 1.0 brute force.
# ------------------------------------------------------------------
add_executable(test_subghz_secplus_v1
    test_subghz_secplus_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_secplus_v1_encoder.c
    ${M1_ROOT}/m1_csrc/bit_util.c
)
target_include_directories(test_subghz_secplus_v1 PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_secplus_v1 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_secplus_v1 PRIVATE sanitizers)
endif()
add_test(NAME subghz_secplus_v1 COMMAND test_subghz_secplus_v1)
# ------------------------------------------------------------------
# Module under test: m1_esl_proto (ESL frame builder + barcode decoder)
# Pure logic — CRC16, barcode-to-PLID, frame construction.  Zero HAL
# dependencies; compiles directly on the host.
# ------------------------------------------------------------------
add_executable(test_esl_proto
    test_esl_proto.c
    ${M1_ROOT}/m1_csrc/m1_esl_proto.c
)
target_include_directories(test_esl_proto PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esl_proto PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esl_proto PRIVATE sanitizers)
endif()
add_test(NAME esl_proto COMMAND test_esl_proto)

# ------------------------------------------------------------------
# Module under test: cc1101_fec (CC1101 FEC encode / decode utility)
# Implements the rate-1/2 Viterbi convolutional codec + 4-byte block
# interleaver used by the TI CC1101 radio when FEC is enabled.
# Pure logic — only <stdint.h> and <string.h>; zero hardware dependencies.
# Tests: known encode/decode vector, encode→decode roundtrips, size helpers,
#        CRC-16/IBM, NULL-argument guards, edge cases.
# ------------------------------------------------------------------
add_executable(test_cc1101_fec
    test_cc1101_fec.c
    ${M1_ROOT}/Sub_Ghz/cc1101_fec.c
)
target_include_directories(test_cc1101_fec PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_cc1101_fec PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_cc1101_fec PRIVATE sanitizers)
endif()
add_test(NAME cc1101_fec COMMAND test_cc1101_fec)
# ------------------------------------------------------------------
# Module under test: subghz_keeloq (cipher + keystore + encoder)
# KeeLoq 528-round NLFSR cipher, normal/simple learning derivation,
# counter-mode hop increment, manufacturer key store (ff.h stubbed),
# and OOK PWM packet encoder for counter-mode replay.
# Pure logic — no HAL dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_keeloq
    test_subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_mfkeys.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_mfkeys_builtin.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_create.c
    ${M1_ROOT}/Sub_Ghz/subghz_button_override.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${STUBS_DIR}/m1_crypto_stub.c
)
target_include_directories(test_subghz_keeloq PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_compile_definitions(test_subghz_keeloq PRIVATE
    M1_CRYPTO_SKIP_UID_FUNCTIONS
)
target_link_libraries(test_subghz_keeloq PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_keeloq PRIVATE sanitizers)
endif()
add_test(NAME subghz_keeloq COMMAND test_subghz_keeloq)

# ------------------------------------------------------------------
# Module under test: keeloq_mfkeys_enc (encrypted keystore)
# Tests for keeloq_mfkeys_save_encrypted(), keeloq_mfkeys_load_encrypted(),
# and the auto-migration path in keeloq_mfkeys_load().
#
# m1_crypto.c is compiled with -DM1_CRYPTO_SKIP_UID_FUNCTIONS so the
# UID register accesses and HAL_GetTick() calls are excluded.
# m1_crypto_stub.c supplies deterministic replacements.
#
# File paths are overridden via compile definitions so that tests use
# /tmp/ rather than the production "0:/SUBGHZ/" SD card paths.
# ------------------------------------------------------------------
add_executable(test_keeloq_mfkeys_enc
    test_keeloq_mfkeys_enc.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_mfkeys.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_mfkeys_builtin.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${STUBS_DIR}/m1_crypto_stub.c
)
target_include_directories(test_keeloq_mfkeys_enc PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_compile_definitions(test_keeloq_mfkeys_enc PRIVATE
    M1_CRYPTO_SKIP_UID_FUNCTIONS
    KEELOQ_MFKEYS_PATH="/tmp/keeloq_mfcodes_test"
    KEELOQ_MFKEYS_ENC_PATH="/tmp/keeloq_mfcodes_test.enc"
)
target_link_libraries(test_keeloq_mfkeys_enc PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_keeloq_mfkeys_enc PRIVATE sanitizers)
endif()
add_test(NAME keeloq_mfkeys_enc COMMAND test_keeloq_mfkeys_enc)

# ------------------------------------------------------------------
# Module under test: subghz_new_remote_gen (Bind New Remote key gen)
# Pure-logic random remote key generator: given a seed, produces a
# valid key, protocol name, frequency, bit count, TE, and filename
# base for each of the five OOK-PWM-replayable rolling-code protocols
# supported by the Bind New Remote wizard.
# Zero hardware dependencies — splitmix64 PRNG only.
# ------------------------------------------------------------------
add_executable(test_subghz_new_remote_gen
    test_subghz_new_remote_gen.c
    ${M1_ROOT}/Sub_Ghz/subghz_new_remote_gen.c
)
target_include_directories(test_subghz_new_remote_gen PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_new_remote_gen PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_new_remote_gen PRIVATE sanitizers)
endif()
add_test(NAME subghz_new_remote_gen COMMAND test_subghz_new_remote_gen)

# ------------------------------------------------------------------
# Module under test: subghz_create_proto (create-from-
# scratch protocol catalog & field-schema descriptor).
# Pure-logic protocol catalog + editable-field bitmask + key-range
# masking helper.  Zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_create_proto
    test_subghz_create_proto.c
    ${M1_ROOT}/Sub_Ghz/subghz_create_proto.c
)
target_include_directories(test_subghz_create_proto PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_create_proto PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_create_proto PRIVATE sanitizers)
endif()
add_test(NAME subghz_create_proto COMMAND test_subghz_create_proto)

# ------------------------------------------------------------------
# Module under test: subghz_hex_editor (SetKey scene backing
# model).  Pure-logic hex-digit editor with cursor + UP/DOWN cycling;
# reused by the SetSerial / SetButton / SetCounter editor scenes.
# Zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_hex_editor
    test_subghz_hex_editor.c
    ${M1_ROOT}/Sub_Ghz/subghz_hex_editor.c
)
target_include_directories(test_subghz_hex_editor PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_hex_editor PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_hex_editor PRIVATE sanitizers)
endif()
add_test(NAME subghz_hex_editor COMMAND test_subghz_hex_editor)

# ------------------------------------------------------------------
# Module under test: subghz_keeloq_create (KeeLoq create-from-
# scratch key assembler).  Pure-logic module that builds
# the 64-bit Flipper-format key from user-entered serial / button /
# counter and a picked manufacturer master key.  Depends on the
# subghz_keeloq cipher + learning primitives.  Zero hardware
# dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_keeloq_create
    test_subghz_keeloq_create.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_create.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
)
target_include_directories(test_subghz_keeloq_create PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_keeloq_create PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_keeloq_create PRIVATE sanitizers)
endif()
add_test(NAME subghz_keeloq_create COMMAND test_subghz_keeloq_create)

# ------------------------------------------------------------------
# Module under test: subghz_signal_fields (KeeLoq-family
# {serial, button, encrypted-hop} extract / assemble for the
# SignalSettings scene).  Pure-logic module; depends on
# subghz_keeloq_create (and through it subghz_keeloq) only for the
# cross-check tests.  Zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_signal_fields
    test_subghz_signal_fields.c
    ${M1_ROOT}/Sub_Ghz/subghz_signal_fields.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_create.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_came_atomo.c
    ${M1_ROOT}/Sub_Ghz/subghz_alutech_at_4n.c
)
target_include_directories(test_subghz_signal_fields PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_signal_fields PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_signal_fields PRIVATE sanitizers)
endif()
add_test(NAME subghz_signal_fields COMMAND test_subghz_signal_fields)

# ------------------------------------------------------------------
# Module under test: subghz_nice_flor_s (P3 — Nice FloR-S cipher).
# Pure-logic cipher; zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_nice_flor_s
    test_subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
)
target_include_directories(test_subghz_nice_flor_s PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_nice_flor_s PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_nice_flor_s PRIVATE sanitizers)
endif()
add_test(NAME subghz_nice_flor_s COMMAND test_subghz_nice_flor_s)

# ------------------------------------------------------------------
# Module under test: Nice One and O-Code variants
# ------------------------------------------------------------------
add_executable(test_subghz_nice_variants
    test_subghz_nice_variants.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_variants.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_porsche_cayenne.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_siemens.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s_table_builtin.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_nice_flor_s_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_nice_variants PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_nice_variants PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_nice_variants PRIVATE sanitizers)
endif()
add_test(NAME subghz_nice_variants COMMAND test_subghz_nice_variants)

# ------------------------------------------------------------------
# Module under test: subghz_came_atomo (P4 — CAME Atomo LFSR cipher).
# Pure-logic cipher; zero hardware dependencies; no external table.
# ------------------------------------------------------------------
add_executable(test_subghz_came_atomo
    test_subghz_came_atomo.c
    ${M1_ROOT}/Sub_Ghz/subghz_came_atomo.c
)
target_include_directories(test_subghz_came_atomo PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_came_atomo PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_came_atomo PRIVATE sanitizers)
endif()
add_test(NAME subghz_came_atomo COMMAND test_subghz_came_atomo)

# ------------------------------------------------------------------
# Module under test: subghz_alutech_at_4n (P4 — Alutech AT-4N TEA
# cipher).  Pure-logic cipher; zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_alutech_at_4n
    test_subghz_alutech_at_4n.c
    ${M1_ROOT}/Sub_Ghz/subghz_alutech_at_4n.c
)
target_include_directories(test_subghz_alutech_at_4n PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_alutech_at_4n PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_alutech_at_4n PRIVATE sanitizers)
endif()
add_test(NAME subghz_alutech_at_4n COMMAND test_subghz_alutech_at_4n)

# ------------------------------------------------------------------
# Module under test: subghz_signal_format
# Polymorphic Info-screen renderers driven by the protocol registry's
# .get_string vtable slot.  Pure-logic; zero hardware dependencies.
# ------------------------------------------------------------------
add_executable(test_subghz_signal_format
    test_subghz_signal_format.c
    ${M1_ROOT}/Sub_Ghz/subghz_signal_format.c
    ${M1_ROOT}/Sub_Ghz/subghz_signal_fields.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_came_atomo.c
    ${M1_ROOT}/Sub_Ghz/subghz_alutech_at_4n.c
)
target_include_directories(test_subghz_signal_format PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_link_libraries(test_subghz_signal_format PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_signal_format PRIVATE sanitizers)
endif()
add_test(NAME subghz_signal_format COMMAND test_subghz_signal_format)

# ------------------------------------------------------------------
# Module under test: subghz_read_raw_state (Read Raw async TX helpers)
# Verifies the pure-logic dispatch helpers used by the Read Raw scene
# to handle Q_EVENT_SUBGHZ_TX completion events and BACK during TX:
#   - subghz_read_raw_state_is_tx()    classifies the four async TX states
#   - subghz_read_raw_state_after_tx() picks the post-TX return state
# These helpers gate the async TX driver (sub_ghz_replay_start_async/
# continue_async/abort) in the Read Raw scene.
# ------------------------------------------------------------------
add_executable(test_subghz_read_raw_state
    test_subghz_read_raw_state.c
)
target_include_directories(test_subghz_read_raw_state PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_read_raw_state PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_read_raw_state PRIVATE sanitizers)
endif()
add_test(NAME subghz_read_raw_state COMMAND test_subghz_read_raw_state)

# ------------------------------------------------------------------
# Read Raw RSSI spectrogram logic — pure-math module extracted from
# m1_sub_ghz.c so the push/reset helpers can be exercised without
# pulling in hardware headers.
# Regression: trace=false with rssi < THRESHOLD_MIN must NOT erase
# committed bars (bug: empty waveform despite active recording).
# ------------------------------------------------------------------
add_executable(test_subghz_rssi_history
    test_subghz_rssi_history.c
)
target_include_directories(test_subghz_rssi_history PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_rssi_history PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_rssi_history PRIVATE sanitizers)
endif()
add_test(NAME subghz_rssi_history COMMAND test_subghz_rssi_history)

# ------------------------------------------------------------------
# Source invariant: async replay abort must preserve the shared main
# queue, while the private blocking replay wrapper must still flush it
# before returning to Saved / Playlist / Remote / Bind Wizard callers.
# ------------------------------------------------------------------
add_executable(test_subghz_blocking_replay_contract
    test_subghz_blocking_replay_contract.c
)
target_compile_definitions(test_subghz_blocking_replay_contract PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_subghz_blocking_replay_contract PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_blocking_replay_contract PRIVATE sanitizers)
endif()
add_test(NAME subghz_blocking_replay_contract COMMAND test_subghz_blocking_replay_contract)

# ------------------------------------------------------------------
# Module under test: keeloq_mfkeys_builtin (build-time key embedding)
# Verifies that keeloq_mfkeys_load() uses compiled-in builtin keys
# (Flipper parity) and does NOT fall back to the SD card when builtin
# data is present.
#
# This test links with keeloq_builtin_test_data.c (a populated stub)
# instead of subghz_keeloq_mfkeys_builtin.c (the NULL stub in the
# public repo).  SD card paths are redirected to /tmp/ so the test
# can confirm the SD is not consulted when builtin is non-empty.
# ------------------------------------------------------------------
add_executable(test_keeloq_mfkeys_builtin
    test_keeloq_mfkeys_builtin.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq_mfkeys.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${STUBS_DIR}/m1_crypto_stub.c
    ${STUBS_DIR}/keeloq_builtin_test_data.c
)
target_include_directories(test_keeloq_mfkeys_builtin PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
    ${STUBS_DIR}
)
target_compile_definitions(test_keeloq_mfkeys_builtin PRIVATE
    M1_CRYPTO_SKIP_UID_FUNCTIONS
    KEELOQ_MFKEYS_PATH="/tmp/keeloq_builtin_sd_test"
    KEELOQ_MFKEYS_ENC_PATH="/tmp/keeloq_builtin_sd_test.enc"
)
target_link_libraries(test_keeloq_mfkeys_builtin PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_keeloq_mfkeys_builtin PRIVATE sanitizers)
endif()
add_test(NAME keeloq_mfkeys_builtin COMMAND test_keeloq_mfkeys_builtin)

# ── BadUSB DuckyScript parser ──
add_executable(test_badusb_parser
    test_badusb_parser.c
    ${M1_ROOT}/m1_csrc/badusb_parser.c
)
target_include_directories(test_badusb_parser PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_badusb_parser PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_badusb_parser PRIVATE sanitizers)
endif()
add_test(NAME badusb_parser COMMAND test_badusb_parser)

# ── BadUSB HOLD / RELEASE held-key state ──
add_executable(test_badusb_hold
    test_badusb_hold.c
    ${M1_ROOT}/m1_csrc/badusb_hold.c
)
target_include_directories(test_badusb_hold PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_badusb_hold PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_badusb_hold PRIVATE sanitizers)
endif()
add_test(NAME badusb_hold COMMAND test_badusb_hold)

# ── m1_badusb.c migration to badusb_parser.h ──
add_executable(test_badusb_migration
    test_badusb_migration.c
)
target_compile_definitions(test_badusb_migration PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_badusb_migration PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_badusb_migration PRIVATE sanitizers)
endif()
add_test(NAME badusb_migration COMMAND test_badusb_migration)

# ── Bad-USB typing speed (poll-gated, no fixed per-key delays) ──
add_executable(test_badusb_typing_speed
    test_badusb_typing_speed.c
)
target_compile_definitions(test_badusb_typing_speed PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_badusb_typing_speed PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_badusb_typing_speed PRIVATE sanitizers)
endif()
add_test(NAME badusb_typing_speed COMMAND test_badusb_typing_speed)

# ── WiFi HAL_Delay elimination ──
add_executable(test_wifi_haldelay_free
    test_wifi_haldelay_free.c
)
target_compile_definitions(test_wifi_haldelay_free PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_wifi_haldelay_free PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_haldelay_free PRIVATE sanitizers)
endif()
add_test(NAME wifi_haldelay_free COMMAND test_wifi_haldelay_free)

# Source-level guard: transient scan/connect status screens must be non-blocking
# (regression for "Join WiFi hangs on endless AP search").
# ------------------------------------------------------------------
add_executable(test_wifi_scan_status_nonblocking
    test_wifi_scan_status_nonblocking.c
)
target_compile_definitions(test_wifi_scan_status_nonblocking PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_wifi_scan_status_nonblocking PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_scan_status_nonblocking PRIVATE sanitizers)
endif()
add_test(NAME wifi_scan_status_nonblocking COMMAND test_wifi_scan_status_nonblocking)

# ── WiFi UX restructure (#621) ──
add_executable(test_wifi_ux_restructure
    test_wifi_ux_restructure.c
    ${M1_ROOT}/m1_csrc/esp32_feature_map.c
)
target_include_directories(test_wifi_ux_restructure PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_compile_definitions(test_wifi_ux_restructure PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_wifi_ux_restructure PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_ux_restructure PRIVATE sanitizers)
endif()
add_test(NAME wifi_ux_restructure COMMAND test_wifi_ux_restructure)

# ── ESP32 dag-firmware capability gating audit ──
add_executable(test_esp32_dag_gating_audit
    test_esp32_dag_gating_audit.c
)
target_compile_definitions(test_esp32_dag_gating_audit PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_esp32_dag_gating_audit PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_dag_gating_audit PRIVATE sanitizers)
endif()
add_test(NAME esp32_dag_gating_audit COMMAND test_esp32_dag_gating_audit)

# ── Sub-GHz autosave logic ──
add_executable(test_subghz_autosave
    test_subghz_autosave.c
    ${M1_ROOT}/m1_csrc/subghz_autosave.c
)
target_include_directories(test_subghz_autosave PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_autosave PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_autosave PRIVATE sanitizers)
endif()
add_test(NAME subghz_autosave COMMAND test_subghz_autosave)

# ── NFC NDEF encoder ──
add_executable(test_nfc_ndef_encode
    test_nfc_ndef_encode.c
    ${M1_ROOT}/m1_csrc/nfc_ndef_encode.c
)
target_include_directories(test_nfc_ndef_encode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_ndef_encode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_ndef_encode PRIVATE sanitizers)
endif()
add_test(NAME nfc_ndef_encode COMMAND test_nfc_ndef_encode)

# ── NFC NDEF authoring dispatcher ──
add_executable(test_nfc_ndef_authoring
    test_nfc_ndef_authoring.c
    ${M1_ROOT}/m1_csrc/nfc_ndef_authoring.c
    ${M1_ROOT}/m1_csrc/nfc_ndef_encode.c
)
target_include_directories(test_nfc_ndef_authoring PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_ndef_authoring PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_ndef_authoring PRIVATE sanitizers)
endif()
add_test(NAME nfc_ndef_authoring COMMAND test_nfc_ndef_authoring)

# ── T5577 password input validation ──
add_executable(test_rfid_t5577_password
    test_rfid_t5577_password.c
    ${M1_ROOT}/m1_csrc/rfid_t5577_password.c
)
target_include_directories(test_rfid_t5577_password PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_rfid_t5577_password PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rfid_t5577_password PRIVATE sanitizers)
endif()
add_test(NAME rfid_t5577_password COMMAND test_rfid_t5577_password)

# ------------------------------------------------------------------
# Module under test: nfc_ndef_parse (NDEF TLV record parser — URI + Text)
#
# Pure-logic NDEF message parser extracted from m1_nfc.c with zero
# HAL/RTOS/FatFS/display deps:
#   ndef_parse_records()  — raw NDEF bytes → newline-separated text
# ------------------------------------------------------------------
add_executable(test_nfc_ndef_parse
    test_nfc_ndef_parse.c
    ${M1_ROOT}/m1_csrc/nfc_ndef_parse.c
    ${M1_ROOT}/m1_csrc/nfc_ndef_encode.c
)
target_include_directories(test_nfc_ndef_parse PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_ndef_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_ndef_parse PRIVATE sanitizers)
endif()
add_test(NAME nfc_ndef_parse COMMAND test_nfc_ndef_parse)

# ------------------------------------------------------------------
# Module under test: nfc_card_info (manufacturer lookup, SAK classifier, UID helpers)
#
# Pure-logic functions extracted from m1_nfc.c with zero HAL/RTOS/display deps:
#   nfc_manufacturer_name()  — UID byte 0 → ISO/IEC 7816-6 manufacturer string
#   nfc_sak_type_str()       — SAK + ATQA → NFC-A card-type string
#   nfc_uid_fmt()            — raw UID bytes → "AA BB …" hex string
#   nfc_uid_step()           — UID big-endian increment / decrement (fuzzer helper)
# ------------------------------------------------------------------
add_executable(test_nfc_card_info
    test_nfc_card_info.c
    ${M1_ROOT}/m1_csrc/nfc_card_info.c
    ${M1_ROOT}/m1_csrc/nfc_mfu_info.c
)
target_include_directories(test_nfc_card_info PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_card_info PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_card_info PRIVATE sanitizers)
endif()
add_test(NAME nfc_card_info COMMAND test_nfc_card_info)

# ------------------------------------------------------------------
# Module under test: nfc_file_parse (NFC file body parser — vtable-based line reader)
#
# Pure-logic extraction from nfc_storage.c with zero HAL/RTOS/FatFS deps:
#   nfc_parse_hex_bytes()    — hex string → byte array
#   nfc_parse_device_type()  — device-type string → tech/family/unit_size
#   nfc_parse_body()         — "Page N:" / "Block N:" lines → dump buffer
# ------------------------------------------------------------------
add_executable(test_nfc_file_parse
    test_nfc_file_parse.c
    ${M1_ROOT}/m1_csrc/nfc_file_parse.c
    ${M1_ROOT}/NFC/NFC_drv/common/nfc_dump_format.c
)
target_include_directories(test_nfc_file_parse PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/common
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_nfc_file_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_file_parse PRIVATE sanitizers)
endif()
add_test(NAME nfc_file_parse COMMAND test_nfc_file_parse)

# ------------------------------------------------------------------
# Module under test: mfc_layout (Mifare Classic sector/block layout helpers)
#
# Pure-logic extraction from nfc_poller.c with zero HAL/RTOS/crypto deps:
#   mfc_layout_from_sak()     — SAK → sectors + blocks
#   mfc_sector_first_block()  — sector → first block number
#   mfc_sector_block_count()  — sector → blocks-in-sector
#   mfc_uid4_from_nfcid()     — NFCID → 4-byte Crypto-1 UID
# ------------------------------------------------------------------
add_executable(test_mfc_layout
    test_mfc_layout.c
    ${M1_ROOT}/m1_csrc/mfc_layout.c
)
target_include_directories(test_mfc_layout PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_mfc_layout PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_mfc_layout PRIVATE sanitizers)
endif()
add_test(NAME mfc_layout COMMAND test_mfc_layout)

# ------------------------------------------------------------------
# Module under test: mfc_crypto1 (canonical Crypto-1 cipher core)
#
# Tests the canonical Crapto-1 filter/PRNG rewrite in mfc_crypto1.c:
#   crypto1_init()          — 48-bit key → odd/even LFSR registers
#   crypto1_word()          — 32-bit BEBIT-ordered keystream word
#   crypto1_byte()          — 8-bit LSB-first keystream byte
#   mfc_prng_successor()    — SWAPENDIAN LFSR step function
# Stubs: rfal_rf.h, rfal_nfc.h, logger.h (inline in test file)
# ------------------------------------------------------------------
add_executable(test_mfc_crypto1
    test_mfc_crypto1.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/mfc_crypto1.c
)
target_include_directories(test_mfc_crypto1 PRIVATE
    ${STUBS_DIR}                        # rfal_rf.h, rfal_nfc.h, logger.h stubs
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_mfc_crypto1 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_mfc_crypto1 PRIVATE sanitizers)
endif()
add_test(NAME mfc_crypto1 COMMAND test_mfc_crypto1)

add_executable(test_mfc_write
    test_mfc_write.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/mfc_crypto1.c
)
target_compile_definitions(test_mfc_write PRIVATE RFAL_RF_TEST_EXTERNAL)
target_include_directories(test_mfc_write PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_mfc_write PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_mfc_write PRIVATE sanitizers)
endif()
add_test(NAME mfc_write COMMAND test_mfc_write)

# ------------------------------------------------------------------
# Module under test: mfkey32 (on-device MFKey32 Crypto-1 key recovery)
#
# Self-contained recovery engine — no HAL / RTOS / FreeRTOS dependencies.
# Validated by the known-answer vector: uid 2a234f80 → key a0a1a2a3a4a5.
# ------------------------------------------------------------------
add_executable(test_mfkey32
    test_mfkey32.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/mfkey32.c
)
target_include_directories(test_mfkey32 PRIVATE
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_mfkey32 PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_mfkey32 PRIVATE sanitizers)
    # The mfkey32 recovery search is prohibitively slow under Debug -O0 plus
    # ASan/UBSan and can exceed the CI per-test timeout on shared runners.
    # Keep sanitizer coverage, but optimize this target enough to stay within
    # the existing 60 s workflow limit.
    target_compile_options(test_mfkey32 PRIVATE -O2)
endif()
add_test(NAME mfkey32 COMMAND test_mfkey32)

# ------------------------------------------------------------------
# Module under test: nfc_classify (NFC-A device family classifier)
#
# Pure-logic extraction from nfc_ctx.c with zero HAL/RTOS/display deps:
#   nfc_classify_family()  — SAK + ATQA → family code
#   nfc_classify_nfca()    — full NFC-A classification from primitives
# ------------------------------------------------------------------
add_executable(test_nfc_classify
    test_nfc_classify.c
    ${M1_ROOT}/m1_csrc/nfc_classify.c
)
target_include_directories(test_nfc_classify PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_classify PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_classify PRIVATE sanitizers)
endif()
add_test(NAME nfc_classify COMMAND test_nfc_classify)

# ------------------------------------------------------------------
# Module under test: nfc_ntag (NTAG / Ultralight pure-logic helpers)
#
# Pure-logic extraction from nfc_poller.c with zero HAL/RTOS/FatFS deps:
#   ntag_page_count_from_size()   — GET_VERSION size byte → page count
#   ntag_generate_amiibo_pwd()    — Amiibo XOR-derived PWD + PACK
# ------------------------------------------------------------------
add_executable(test_nfc_ntag
    test_nfc_ntag.c
    ${M1_ROOT}/m1_csrc/nfc_ntag.c
    ${M1_ROOT}/m1_csrc/sha1_oneblock.c
)
target_include_directories(test_nfc_ntag PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_ntag PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_ntag PRIVATE sanitizers)
endif()
add_test(NAME nfc_ntag COMMAND test_nfc_ntag)

add_executable(test_nfc_t4t_listener
    test_nfc_t4t_listener.c
    ${M1_ROOT}/m1_csrc/nfc_t4t_listener.c
)
target_include_directories(test_nfc_t4t_listener PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_t4t_listener PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_t4t_listener PRIVATE sanitizers)
endif()
add_test(NAME nfc_t4t_listener COMMAND test_nfc_t4t_listener)

add_executable(test_nfc_desfire
    test_nfc_desfire.c
    ${M1_ROOT}/m1_csrc/nfc_desfire.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
)
target_include_directories(test_nfc_desfire PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_nfc_desfire PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_desfire PRIVATE sanitizers)
endif()
add_test(NAME nfc_desfire COMMAND test_nfc_desfire)

add_executable(test_nfc_st25tb
    test_nfc_st25tb.c
    ${M1_ROOT}/m1_csrc/nfc_st25tb.c
)
target_include_directories(test_nfc_st25tb PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_st25tb PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_st25tb PRIVATE sanitizers)
endif()
add_test(NAME nfc_st25tb COMMAND test_nfc_st25tb)

add_executable(test_nfc_slix
    test_nfc_slix.c
    ${M1_ROOT}/m1_csrc/nfc_slix.c
)
target_include_directories(test_nfc_slix PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_slix PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_slix PRIVATE sanitizers)
endif()
add_test(NAME nfc_slix COMMAND test_nfc_slix)


add_executable(test_file_util
    test_file_util.c
    ${M1_ROOT}/m1_csrc/m1_file_util.c
)
target_include_directories(test_file_util PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_file_util PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_file_util PRIVATE sanitizers)
endif()
add_test(NAME file_util COMMAND test_file_util)

# ── Crypto AES-256-CBC round-trip ──
add_executable(test_crypto
    test_crypto.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
)
target_compile_definitions(test_crypto PRIVATE M1_CRYPTO_SKIP_UID_FUNCTIONS)
target_include_directories(test_crypto PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_crypto PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_crypto PRIVATE sanitizers)
endif()
add_test(NAME crypto COMMAND test_crypto)

# ── Music parser (FMF note parsing) ──
add_executable(test_music_parser
    test_music_parser.c
    ${M1_ROOT}/apps/media/src/music_parser.c
)
target_include_directories(test_music_parser PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/apps/media/src
)
target_link_libraries(test_music_parser PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_music_parser PRIVATE sanitizers)
endif()
add_test(NAME music_parser COMMAND test_music_parser)

# ── MIDI parser (Standard MIDI File parsing and timing) ──
add_executable(test_midi_parser
    test_midi_parser.c
    ${M1_ROOT}/apps/media/src/midi_parser.c
)
target_include_directories(test_midi_parser PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/apps/media/src
)
target_link_libraries(test_midi_parser PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_midi_parser PRIVATE sanitizers)
endif()
add_test(NAME midi_parser COMMAND test_midi_parser)

# ── MIDI playback (channel voice tracking and monotonic clock) ──
add_executable(test_midi_playback
    test_midi_playback.c
    ${M1_ROOT}/apps/media/src/midi_voice.c
    ${M1_ROOT}/apps/media/src/midi_clock.c
)
target_include_directories(test_midi_playback PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/apps/media/src
)
target_link_libraries(test_midi_playback PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_midi_playback PRIVATE sanitizers)
endif()
add_test(NAME midi_playback COMMAND test_midi_playback)

# ── Sub-GHz TX/RX lifecycle state machine ──
add_executable(test_subghz_txrx_state
    test_subghz_txrx_state.c
    ${M1_ROOT}/Sub_Ghz/subghz_txrx_state.c
)
target_include_directories(test_subghz_txrx_state PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_txrx_state PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_txrx_state PRIVATE sanitizers)
endif()
add_test(NAME subghz_txrx_state COMMAND test_subghz_txrx_state)

# ── Per-scene state slots ──
add_executable(test_subghz_scene_state
    test_subghz_scene_state.c
    ${M1_ROOT}/Sub_Ghz/subghz_scene_state.c
)
target_include_directories(test_subghz_scene_state PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_scene_state PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_scene_state PRIVATE sanitizers)
endif()
add_test(NAME subghz_scene_state COMMAND test_subghz_scene_state)

# ------------------------------------------------------------------
# Module under test: subghz_weather_scan (Momentum-style AM/FSK dwell
# state machine for the Weather Station RX scan loop). Pure logic, no deps.
# ------------------------------------------------------------------
add_executable(test_subghz_weather_scan
    test_subghz_weather_scan.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_scan.c
)
target_include_directories(test_subghz_weather_scan PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_weather_scan PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_weather_scan PRIVATE sanitizers)
endif()
add_test(NAME subghz_weather_scan COMMAND test_subghz_weather_scan)

add_executable(test_subghz_receiver_hopper
    test_subghz_receiver_hopper.c
    ${M1_ROOT}/Sub_Ghz/subghz_receiver_hopper.c
)
target_include_directories(test_subghz_receiver_hopper PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_receiver_hopper PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_receiver_hopper PRIVATE sanitizers)
endif()
add_test(NAME subghz_receiver_hopper COMMAND test_subghz_receiver_hopper)

# ------------------------------------------------------------------
# Module under test: subghz_weather_history (Flipper-style per-sensor
# list for the Weather Station scene). Pure logic, no deps.
# ------------------------------------------------------------------
add_executable(test_subghz_weather_history
    test_subghz_weather_history.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_history.c
)
target_include_directories(test_subghz_weather_history PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_weather_history PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_weather_history PRIVATE sanitizers)
endif()
add_test(NAME subghz_weather_history COMMAND test_subghz_weather_history)

# ------------------------------------------------------------------
# Module under test: subghz_weather_parse (weather-frame field
# extraction + checksum validation, Flipper-compatible layouts).
# Needs bit_util.c for the CRC/LFSR/parity helpers and the HAL stubs
# for the protocol id enum in m1_sub_ghz_decenc.h.
# ------------------------------------------------------------------
add_executable(test_subghz_weather_parse
    test_subghz_weather_parse.c
    ${M1_ROOT}/Sub_Ghz/subghz_weather_parse.c
    ${M1_ROOT}/m1_csrc/bit_util.c
)
target_include_directories(test_subghz_weather_parse PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_weather_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_weather_parse PRIVATE sanitizers)
endif()
add_test(NAME subghz_weather_parse COMMAND test_subghz_weather_parse)

# ── Weather Station button-bar layout regression ──
add_executable(test_weather_station_ux
    test_weather_station_ux.c
)
target_compile_definitions(test_weather_station_ux PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_weather_station_ux PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_weather_station_ux PRIVATE sanitizers)
endif()
add_test(NAME weather_station_ux COMMAND test_weather_station_ux)

# ── Submenu model ──
add_executable(test_subghz_submenu_model
    test_subghz_submenu_model.c
    ${M1_ROOT}/Sub_Ghz/subghz_submenu_model.c
)
target_include_directories(test_subghz_submenu_model PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_submenu_model PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_submenu_model PRIVATE sanitizers)
endif()
add_test(NAME subghz_submenu_model COMMAND test_subghz_submenu_model)

# ── TX repeat / endless-hold policy ──
add_executable(test_subghz_endless_tx
    test_subghz_endless_tx.c
    ${M1_ROOT}/Sub_Ghz/subghz_endless_tx.c
)
target_include_directories(test_subghz_endless_tx PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_endless_tx PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_endless_tx PRIVATE sanitizers)
endif()
add_test(NAME subghz_endless_tx COMMAND test_subghz_endless_tx)

# ── Static-code (direct-buffer) blocking TX burst/wait policy (issue #650) ──
add_executable(test_subghz_static_tx
    test_subghz_static_tx.c
    ${M1_ROOT}/Sub_Ghz/subghz_static_tx.c
)
target_include_directories(test_subghz_static_tx PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_static_tx PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_static_tx PRIVATE sanitizers)
endif()
add_test(NAME subghz_static_tx COMMAND test_subghz_static_tx)

# ── Scrolling "sending" wave animation for the Transmitter scene ──
add_executable(test_subghz_tx_wave_anim
    test_subghz_tx_wave_anim.c
    ${M1_ROOT}/Sub_Ghz/subghz_tx_wave_anim.c
)
target_include_directories(test_subghz_tx_wave_anim PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_tx_wave_anim PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_tx_wave_anim PRIVATE sanitizers)
endif()
add_test(NAME subghz_tx_wave_anim COMMAND test_subghz_tx_wave_anim)

# ----------------------------------------------------------------------------
# Sub-GHz scene manager polish primitives
# ----------------------------------------------------------------------------
add_executable(test_subghz_scene_polish
    test_subghz_scene_polish.c
    ${M1_ROOT}/Sub_Ghz/subghz_scene_polish.c
)
target_include_directories(test_subghz_scene_polish PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_scene_polish PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_scene_polish PRIVATE sanitizers)
endif()
add_test(NAME subghz_scene_polish COMMAND test_subghz_scene_polish)

add_executable(test_subghz_transmitter_ctl
    test_subghz_transmitter_ctl.c
    ${M1_ROOT}/Sub_Ghz/subghz_transmitter_ctl.c
    ${M1_ROOT}/Sub_Ghz/subghz_endless_tx.c
)
target_include_directories(test_subghz_transmitter_ctl PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_transmitter_ctl PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_transmitter_ctl PRIVATE sanitizers)
endif()
add_test(NAME subghz_transmitter_ctl COMMAND test_subghz_transmitter_ctl)

# ------------------------------------------------------------------
# Sub-GHz button-cycling capability lookup
# ------------------------------------------------------------------
add_executable(test_subghz_button_caps
    test_subghz_button_caps.c
    ${M1_ROOT}/Sub_Ghz/subghz_button_caps.c
)
target_include_directories(test_subghz_button_caps PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_button_caps PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_button_caps PRIVATE sanitizers)
endif()
add_test(NAME subghz_button_caps COMMAND test_subghz_button_caps)

# ------------------------------------------------------------------
# Sub-GHz button-override key mutation
# ------------------------------------------------------------------
add_executable(test_subghz_button_override
    test_subghz_button_override.c
    ${M1_ROOT}/Sub_Ghz/subghz_button_override.c
)
target_include_directories(test_subghz_button_override PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_button_override PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_button_override PRIVATE sanitizers)
endif()
add_test(NAME subghz_button_override COMMAND test_subghz_button_override)

# ------------------------------------------------------------------
# Module under test: memmgr (Momentum-style heap redirect shim)
#
# On the host the pvPort* macros map to libc, so the test exercises
# the __wrap_ delegation path (malloc/free/calloc/realloc + _r variants).
# ------------------------------------------------------------------
add_executable(test_memmgr
    test_memmgr.c
    ${M1_ROOT}/Core/Src/memmgr.c
)
target_include_directories(test_memmgr PRIVATE
    ${M1_ROOT}/Core/Inc
    stubs
)
target_compile_definitions(test_memmgr PRIVATE
    M1_MEMMGR_SOURCE_PATH="${M1_ROOT}/Core/Src/memmgr.c"
)
target_link_libraries(test_memmgr PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_memmgr PRIVATE sanitizers)
endif()
add_test(NAME memmgr COMMAND test_memmgr)
# Allow ASan to return NULL for oversized allocations rather than aborting —
# this lets test_wrap_malloc_oom_returns_null verify the NULL-propagation path
# (AP-2 anti-pattern check) without triggering an allocator abort.
set_tests_properties(memmgr PROPERTIES
    ENVIRONMENT "ASAN_OPTIONS=allocator_may_return_null=1"
)

# ------------------------------------------------------------------
# ELF loader allocation budget (compile-time checks on budget constant)
# ------------------------------------------------------------------
add_executable(test_elf_alloc_budget
    test_elf_alloc_budget.c
)
target_include_directories(test_elf_alloc_budget PRIVATE
    ${M1_ROOT}/m1_csrc
    stubs
)
target_link_libraries(test_elf_alloc_budget PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_elf_alloc_budget PRIVATE sanitizers)
endif()
add_test(NAME elf_alloc_budget COMMAND test_elf_alloc_budget)

# ── WiFi AP record pure-logic extraction ──
add_executable(test_wifi_ap_record
    test_wifi_ap_record.c
    ${M1_ROOT}/m1_csrc/wifi_ap_record.c
)
target_include_directories(test_wifi_ap_record PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_ap_record PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_ap_record PRIVATE sanitizers)
endif()
add_test(NAME wifi_ap_record COMMAND test_wifi_ap_record)

# ---------- wifi_ntp_parse ----------
add_executable(test_wifi_ntp_parse
    test_wifi_ntp_parse.c
    ${M1_ROOT}/m1_csrc/wifi_ntp_parse.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_wifi_ntp_parse PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_ntp_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_ntp_parse PRIVATE sanitizers)
endif()
add_test(NAME wifi_ntp_parse COMMAND test_wifi_ntp_parse)

# ---------- wifi_hotspot_config ----------
add_executable(test_wifi_hotspot_config
    test_wifi_hotspot_config.c
    ${M1_ROOT}/m1_csrc/wifi_hotspot_config.c
)
target_include_directories(test_wifi_hotspot_config PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_hotspot_config PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_hotspot_config PRIVATE sanitizers)
endif()
add_test(NAME wifi_hotspot_config COMMAND test_wifi_hotspot_config)

# ---------- wifi_status_msg ----------
add_executable(test_wifi_status_msg
    test_wifi_status_msg.c
    ${M1_ROOT}/m1_csrc/wifi_status_msg.c
)
target_include_directories(test_wifi_status_msg PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_status_msg PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_status_msg PRIVATE sanitizers)
endif()
add_test(NAME wifi_status_msg COMMAND test_wifi_status_msg)

# ---------- wifi_scan_fail_msg (scan-failure screen wording) ----------
add_executable(test_wifi_scan_fail_msg
    test_wifi_scan_fail_msg.c
)
target_include_directories(test_wifi_scan_fail_msg PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_scan_fail_msg PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_scan_fail_msg PRIVATE sanitizers)
endif()
add_test(NAME wifi_scan_fail_msg COMMAND test_wifi_scan_fail_msg)

# ---------- esp32_spi_bin (binary-safe SPI-HD receive copy) ----------
add_executable(test_esp32_spi_bin
    test_esp32_spi_bin.c
)
target_include_directories(test_esp32_spi_bin PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_spi_bin PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_spi_bin PRIVATE sanitizers)
endif()
add_test(NAME esp32_spi_bin COMMAND test_esp32_spi_bin)

# ---------- wifi_ch_analysis (dag integration) ----------
add_executable(test_wifi_ch_analysis
    test_wifi_ch_analysis.c
    ${M1_ROOT}/m1_csrc/wifi_ch_analysis.c
)
target_include_directories(test_wifi_ch_analysis PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_ch_analysis PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_ch_analysis PRIVATE sanitizers)
endif()
add_test(NAME wifi_ch_analysis COMMAND test_wifi_ch_analysis)

# ---------- wifi_at_scan (T-800 AT+CWLAP / AT+M1PMKID parsers) ----------
add_executable(test_wifi_at_scan
    test_wifi_at_scan.c
    ${M1_ROOT}/m1_csrc/wifi_at_scan.c
    ${M1_ROOT}/m1_csrc/wifi_ap_record.c
)
target_include_directories(test_wifi_at_scan PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_at_scan PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_at_scan PRIVATE sanitizers)
endif()
add_test(NAME wifi_at_scan COMMAND test_wifi_at_scan)

# ---------- wifi_mac_utils ----------
add_executable(test_wifi_mac_utils
    test_wifi_mac_utils.c
    ${M1_ROOT}/m1_csrc/wifi_mac_utils.c
)
target_include_directories(test_wifi_mac_utils PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_mac_utils PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_mac_utils PRIVATE sanitizers)
endif()
add_test(NAME wifi_mac_utils COMMAND test_wifi_mac_utils)

# ---------- wifi_file_utils ----------
add_executable(test_wifi_file_utils
    test_wifi_file_utils.c
    ${M1_ROOT}/m1_csrc/wifi_file_utils.c
)
target_include_directories(test_wifi_file_utils PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_file_utils PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_file_utils PRIVATE sanitizers)
endif()
add_test(NAME wifi_file_utils COMMAND test_wifi_file_utils)

# ---------- wifi_selection ----------
add_executable(test_wifi_selection
    test_wifi_selection.c
    ${M1_ROOT}/m1_csrc/wifi_selection.c
    ${M1_ROOT}/m1_csrc/wifi_ap_record.c
)
target_include_directories(test_wifi_selection PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_selection PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_selection PRIVATE sanitizers)
endif()
add_test(NAME wifi_selection COMMAND test_wifi_selection)

# ---------- wifi_boot_config ----------
add_executable(test_wifi_boot_config
    test_wifi_boot_config.c
)
target_include_directories(test_wifi_boot_config PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_boot_config PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_boot_config PRIVATE sanitizers)
endif()
add_test(NAME wifi_boot_config COMMAND test_wifi_boot_config)

# ---------- wifi_ap_cycle ----------
add_executable(test_wifi_ap_cycle
    test_wifi_ap_cycle.c
    ${M1_ROOT}/m1_csrc/wifi_ap_cycle.c
    ${M1_ROOT}/m1_csrc/wifi_ap_record.c
)
target_include_directories(test_wifi_ap_cycle PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_ap_cycle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_ap_cycle PRIVATE sanitizers)
endif()
add_test(NAME wifi_ap_cycle COMMAND test_wifi_ap_cycle)

# ---------- wifi_deauth_cmd ----------
add_executable(test_wifi_deauth_cmd
    test_wifi_deauth_cmd.c
    ${M1_ROOT}/m1_csrc/wifi_deauth_cmd.c
    ${M1_ROOT}/m1_csrc/wifi_selection.c
    ${M1_ROOT}/m1_csrc/wifi_ap_record.c
)
target_include_directories(test_wifi_deauth_cmd PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_deauth_cmd PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_deauth_cmd PRIVATE sanitizers)
endif()
add_test(NAME wifi_deauth_cmd COMMAND test_wifi_deauth_cmd)

# ---------- proto_pirate_timing (Proto Pirate timing helpers) ----------
add_executable(test_proto_pirate_timing
    test_proto_pirate_timing.c
    ${M1_ROOT}/Sub_Ghz/subghz_proto_pirate_timing.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_registry.c
    ${M1_ROOT}/Sub_Ghz/subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
    ${STUBS_DIR}/subghz_decode_stubs.c
)
target_include_directories(test_proto_pirate_timing PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_proto_pirate_timing PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_proto_pirate_timing PRIVATE sanitizers)
endif()
add_test(NAME proto_pirate_timing COMMAND test_proto_pirate_timing)

# ---------- subghz_proto_pirate (Proto Pirate automotive encoder dispatcher) ----------
add_executable(test_subghz_proto_pirate
    test_subghz_proto_pirate.c
    ${M1_ROOT}/Sub_Ghz/subghz_key_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_x10_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_fzv.c
    ${M1_ROOT}/Sub_Ghz/subghz_nissan_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_lexus_ux.c
    ${M1_ROOT}/Sub_Ghz/subghz_rojaflex.c
    ${M1_ROOT}/Sub_Ghz/subghz_elero.c
    ${M1_ROOT}/Sub_Ghz/subghz_somfy_iohc.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_chrysler_car_remote.c
    ${M1_ROOT}/Sub_Ghz/subghz_code_alarm_frdpc2002.c
    ${M1_ROOT}/Sub_Ghz/subghz_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_auto_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v5.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_kr5v2x1x.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_mokka.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_nidec_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_polo.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_ducato_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_toyota_foxfw.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_ldv_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${M1_ROOT}/Sub_Ghz/subghz_mic6sc2.c
    ${M1_ROOT}/Sub_Ghz/subghz_siemens_5wy72xx.c
    ${M1_ROOT}/Sub_Ghz/subghz_alps_fwb1u545.c
    ${M1_ROOT}/Sub_Ghz/subghz_hcs.c
    ${M1_ROOT}/Sub_Ghz/subghz_pcm.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_audi_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_cas3.c
    ${M1_ROOT}/Sub_Ghz/subghz_suzuki_ts002.c
    ${M1_ROOT}/Sub_Ghz/subghz_astrostart_2000.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_audiovox_pro_oe3b.c
    ${M1_ROOT}/Sub_Ghz/subghz_psa_two_button.c
    ${M1_ROOT}/Sub_Ghz/subghz_vw1.c
    ${M1_ROOT}/Sub_Ghz/subghz_ldv_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_lexus_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_proto_pirate.c
    ${M1_ROOT}/Sub_Ghz/subghz_ppa.c
    ${M1_ROOT}/Sub_Ghz/subghz_jlr_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_chamberlain_code.c
    ${M1_ROOT}/Sub_Ghz/subghz_rogue_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_home_fixed.c
    ${M1_ROOT}/Sub_Ghz/subghz_prastel.c
    ${M1_ROOT}/Sub_Ghz/subghz_edge_s508.c
    ${M1_ROOT}/Sub_Ghz/subghz_belkorn.c
    ${M1_ROOT}/Sub_Ghz/subghz_urmet.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_variants.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_porsche_cayenne.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_siemens.c
    ${M1_ROOT}/Sub_Ghz/subghz_sheriff_cfm.c
    ${M1_ROOT}/Sub_Ghz/subghz_mercedes_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_gm.c
    ${M1_ROOT}/Sub_Ghz/subghz_mercedes_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_tesla_charge.c
    ${M1_ROOT}/Sub_Ghz/subghz_hyundai_kia_rio.c
    ${M1_ROOT}/Sub_Ghz/subghz_marelli.c
    ${M1_ROOT}/Sub_Ghz/subghz_santa_fe.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_polo.c
    ${M1_ROOT}/Sub_Ghz/subghz_ducato_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v6.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v2_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_arf.c
    ${M1_ROOT}/Sub_Ghz/subghz_datsun_lada.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_rolling.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${STUBS_DIR}/subghz_sheriff_test_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_nice_flor_s_table_builtin.c
    ${M1_ROOT}/Sub_Ghz/subghz_scher_khan.c
    ${M1_ROOT}/Sub_Ghz/subghz_fiat_v2.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_fiat_v2_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${M1_ROOT}/Sub_Ghz/subghz_kia_v6_encoder.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_encoder.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_aut64.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_kia_v5_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_renault_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_renault_v1_decode.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_chrysler_v0_decode.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_registry.c
    ${M1_ROOT}/Sub_Ghz/subghz_decode_try_fn.c
    ${M1_ROOT}/Sub_Ghz/subghz_protocol_ignore.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${M1_ROOT}/m1_csrc/subghz_freq_presets.c
    ${STUBS_DIR}/subghz_decode_stubs.c
    ${STUBS_DIR}/protopirate_keys_test_data.c
)
target_compile_definitions(test_subghz_proto_pirate PRIVATE
    M1_TEST_REAL_KIA_V5_DECODE M1_TEST_REAL_RENAULT_V0_DECODE
    M1_TEST_REAL_CHRYSLER_V0_DECODE M1_TEST_REAL_FIAT_V1_DECODE
    M1_TEST_REAL_FIAT_V2_DECODE M1_TEST_REAL_RENAULT_V1_DECODE)
target_include_directories(test_subghz_proto_pirate PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/Sub_Ghz/protocols
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_subghz_proto_pirate PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_proto_pirate PRIVATE sanitizers)
endif()
add_test(NAME subghz_proto_pirate COMMAND test_subghz_proto_pirate)

# ---------- subghz_raw_pairs_writer (Flipper replay pair serialization) ----------
add_executable(test_subghz_raw_pairs_writer
    test_subghz_raw_pairs_writer.c
    ${M1_ROOT}/Sub_Ghz/subghz_raw_pairs_writer.c
)
target_include_directories(test_subghz_raw_pairs_writer PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_subghz_raw_pairs_writer PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_raw_pairs_writer PRIVATE sanitizers)
endif()
add_test(NAME subghz_raw_pairs_writer COMMAND test_subghz_raw_pairs_writer)

# IR UX Polish — source-level regression checks
add_executable(test_ir_ux_polish
    test_ir_ux_polish.c
)
target_compile_definitions(test_ir_ux_polish PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_ir_ux_polish PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_ux_polish PRIVATE sanitizers)
endif()
add_test(NAME ir_ux_polish COMMAND test_ir_ux_polish)

# IR learn decode — regression test for the NEC/stop-bit completion bug
add_executable(test_irmp_decode
    test_irmp_decode.c
    ${M1_ROOT}/Infrared/irmp.c
)
target_include_directories(test_irmp_decode PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Infrared
)
target_link_libraries(test_irmp_decode PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_irmp_decode PRIVATE sanitizers)
endif()
add_test(NAME irmp_decode COMMAND test_irmp_decode)

add_executable(test_ir_roundtrip
    test_ir_roundtrip.c
    ${M1_ROOT}/Infrared/irmp.c
    ${M1_ROOT}/Infrared/irsnd.c
)
target_include_directories(test_ir_roundtrip PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Infrared
)
target_link_libraries(test_ir_roundtrip PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ir_roundtrip PRIVATE sanitizers)
endif()
add_test(NAME ir_roundtrip COMMAND test_ir_roundtrip)

# ESP32-C6 idle auto power-off — pure-logic state machine
add_executable(test_esp32_idle
    test_esp32_idle.c
    ${M1_ROOT}/m1_csrc/esp32_idle.c
)
target_include_directories(test_esp32_idle PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_idle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_idle PRIVATE sanitizers)
endif()
add_test(NAME esp32_idle COMMAND test_esp32_idle)

add_executable(test_lcd_saver
    test_lcd_saver.c
    ${M1_ROOT}/m1_csrc/lcd_saver.c
)
target_include_directories(test_lcd_saver PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_lcd_saver PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lcd_saver PRIVATE sanitizers)
endif()
add_test(NAME lcd_saver COMMAND test_lcd_saver)

# rf_smart_scan — Smart ID pre-scan probe-plan builder
add_executable(test_rf_smart_scan
    test_rf_smart_scan.c
    ${M1_ROOT}/Sub_Ghz/rf_smart_scan.c
    ${M1_ROOT}/Sub_Ghz/rf_scan_plan.c
)
target_include_directories(test_rf_smart_scan PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_rf_smart_scan PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rf_smart_scan PRIVATE sanitizers)
endif()
add_test(NAME rf_smart_scan COMMAND test_rf_smart_scan)

# ------------------------------------------------------------------
# Module under test: espnow_peer_session (ESP-NOW peer discovery & pairing)
#
# Pure-logic state machine for peer discovery, pairing, and session
# management.  Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_espnow_peer_session
    test_espnow_peer_session.c
    ${M1_ROOT}/m1_csrc/espnow_peer_session.c
)
target_include_directories(test_espnow_peer_session PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_peer_session PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_peer_session PRIVATE sanitizers)
endif()
add_test(NAME espnow_peer_session COMMAND test_espnow_peer_session)

# ------------------------------------------------------------------
# Module under test: espnow_rpc_parse (M1_RPC_NOW_PEERS_GET / NOW_RECV_GET
# response decoders, extracted from m1_espnow_hal.c)
#
# Regression guard for the undersized (64-byte) reception buffer that used
# to cap every M1_RPC_NOW_* response in m1_espnow_hal.c regardless of the
# caller's actual buffer size -- the same class of defect fixed for the
# WiFi/BLE scan RPCs in m1_esp32_rpc_features.c. Pure logic, no HAL deps.
# ------------------------------------------------------------------
add_executable(test_espnow_rpc_parse
    test_espnow_rpc_parse.c
    ${M1_ROOT}/m1_csrc/espnow_rpc_parse.c
)
target_include_directories(test_espnow_rpc_parse PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_rpc_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_rpc_parse PRIVATE sanitizers)
endif()
add_test(NAME espnow_rpc_parse COMMAND test_espnow_rpc_parse)

# ------------------------------------------------------------------
# Module under test: espnow_file_transfer (ESP-NOW file transfer protocol)
#
# Streaming-to-SD file transfer with stop-and-wait ARQ and CRC32
# integrity.  Uses mock HAL ops for testing.
# ------------------------------------------------------------------
add_executable(test_espnow_file_transfer
    test_espnow_file_transfer.c
    ${M1_ROOT}/m1_csrc/espnow_file_transfer.c
)
target_include_directories(test_espnow_file_transfer PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_file_transfer PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_file_transfer PRIVATE sanitizers)
endif()
add_test(NAME espnow_file_transfer COMMAND test_espnow_file_transfer)

# ------------------------------------------------------------------
# Module under test: espnow_chunk (ESP-NOW payload fragmentation/reassembly)
#
# Pure app-layer fragmentation so logical messages larger than the 42-byte
# per-NOW_SEND SPI budget ride multiple frames and reassemble on the receiver
# without any brain-firmware change.  Also covers the espnow_appmsg type
# registry and the espnow_caps_decide availability decision (header-only).
# Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_espnow_chunk
    test_espnow_chunk.c
    ${M1_ROOT}/m1_csrc/espnow_chunk.c
)
target_include_directories(test_espnow_chunk PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_chunk PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_chunk PRIVATE sanitizers)
endif()
add_test(NAME espnow_chunk COMMAND test_espnow_chunk)

# ------------------------------------------------------------------
# Module under test: espnow_shareable (ESP-NOW capture-sharing helpers)
#
# Pure sender-side decisions for Phase 1 capture sharing: shareable-kind
# classification by extension, basename extraction, received-filename safety
# validation (path-traversal guard), and receive-path construction.
# Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_espnow_shareable
    test_espnow_shareable.c
    ${M1_ROOT}/m1_csrc/espnow_shareable.c
)
target_include_directories(test_espnow_shareable PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_shareable PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_shareable PRIVATE sanitizers)
endif()
add_test(NAME espnow_shareable COMMAND test_espnow_shareable)

# ------------------------------------------------------------------
# Module under test: espnow_message (ESP-NOW short-text peer messaging)
#
# Pure framing (build/parse) for text messages over the DATA channel plus a
# fixed-capacity inbox ring with eviction and duplicate detection.
# Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_espnow_message
    test_espnow_message.c
    ${M1_ROOT}/m1_csrc/espnow_message.c
)
target_include_directories(test_espnow_message PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_message PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_message PRIVATE sanitizers)
endif()
add_test(NAME espnow_message COMMAND test_espnow_message)

# ------------------------------------------------------------------
# Module under test: espnow_trigger (ESP-NOW danger-gated remote trigger)
#
# Pure request/consent/execute/result FSM + wire framing for asking a paired
# peer to replay a named saved capture.  Reuses espnow_shareable for name
# safety.  Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_espnow_trigger
    test_espnow_trigger.c
    ${M1_ROOT}/m1_csrc/espnow_trigger.c
    ${M1_ROOT}/m1_csrc/espnow_shareable.c
)
target_include_directories(test_espnow_trigger PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_trigger PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_trigger PRIVATE sanitizers)
endif()
add_test(NAME espnow_trigger COMMAND test_espnow_trigger)

# ------------------------------------------------------------------
# Module under test: espnow_crypto (ESP-NOW app-layer authenticated
# encryption — Phase 4)
#
# Encrypt-then-MAC envelope built on AES-256-CBC (m1_crypto) + HMAC-SHA256
# (NFC/amiibo/sha256.c).  m1_crypto.c is compiled with
# -DM1_CRYPTO_SKIP_UID_FUNCTIONS and paired with the deterministic
# m1_crypto_stub.c IV generator so encryption is reproducible on the host.
# ------------------------------------------------------------------
add_executable(test_espnow_crypto
    test_espnow_crypto.c
    ${M1_ROOT}/m1_csrc/espnow_crypto.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/NFC/amiibo/sha256.c
    ${STUBS_DIR}/m1_crypto_stub.c
)
target_include_directories(test_espnow_crypto PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/amiibo
    ${STUBS_DIR}
)
target_compile_definitions(test_espnow_crypto PRIVATE
    M1_CRYPTO_SKIP_UID_FUNCTIONS
)
target_link_libraries(test_espnow_crypto PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_crypto PRIVATE sanitizers)
endif()
add_test(NAME espnow_crypto COMMAND test_espnow_crypto)

# ------------------------------------------------------------------
# Module under test: espnow_secure (optional ESP-NOW encrypted session)
#
# Pure negotiation-frame helpers and stable pair-key derivation for optional
# app-layer encryption.  Uses espnow_crypto + espnow_chunk in the test to prove
# encrypted envelopes fit through app-layer fragmentation.
# ------------------------------------------------------------------
add_executable(test_espnow_secure
    test_espnow_secure.c
    ${M1_ROOT}/m1_csrc/espnow_secure.c
    ${M1_ROOT}/m1_csrc/espnow_crypto.c
    ${M1_ROOT}/m1_csrc/espnow_chunk.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/NFC/amiibo/sha256.c
    ${STUBS_DIR}/m1_crypto_stub.c
)
target_include_directories(test_espnow_secure PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/amiibo
    ${STUBS_DIR}
)
target_compile_definitions(test_espnow_secure PRIVATE
    M1_CRYPTO_SKIP_UID_FUNCTIONS
)
target_link_libraries(test_espnow_secure PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_secure PRIVATE sanitizers)
endif()
add_test(NAME espnow_secure COMMAND test_espnow_secure)

# ------------------------------------------------------------------
# Module under test: m1_espnow_secure_link (firmware optional encryption
# transport wrapper)
#
# Host test with stubbed m1_espnow_hal calls for plaintext fallback,
# negotiation, and encrypted fragmented sends.
# ------------------------------------------------------------------
add_executable(test_m1_espnow_secure_link
    test_m1_espnow_secure_link.c
    ${M1_ROOT}/m1_csrc/m1_espnow_secure_link.c
    ${M1_ROOT}/m1_csrc/espnow_secure.c
    ${M1_ROOT}/m1_csrc/espnow_crypto.c
    ${M1_ROOT}/m1_csrc/espnow_chunk.c
    ${M1_ROOT}/m1_csrc/m1_crypto.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/NFC/amiibo/sha256.c
    ${STUBS_DIR}/m1_crypto_stub.c
)
target_include_directories(test_m1_espnow_secure_link PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/amiibo
    ${STUBS_DIR}
)
target_compile_definitions(test_m1_espnow_secure_link PRIVATE
    M1_CRYPTO_SKIP_UID_FUNCTIONS
)
target_link_libraries(test_m1_espnow_secure_link PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_m1_espnow_secure_link PRIVATE sanitizers)
endif()
add_test(NAME m1_espnow_secure_link COMMAND test_m1_espnow_secure_link)

# ------------------------------------------------------------------
# Module under test: espnow_tictactoe (ESP-NOW Tic-Tac-Toe game logic)
#
# Pure-logic board validation, win detection, and move application.
# Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_espnow_tictactoe
    test_espnow_tictactoe.c
    ${M1_ROOT}/m1_csrc/espnow_tictactoe.c
)
target_include_directories(test_espnow_tictactoe PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_espnow_tictactoe PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_espnow_tictactoe PRIVATE sanitizers)
endif()
add_test(NAME espnow_tictactoe COMMAND test_espnow_tictactoe)

# ------------------------------------------------------------------
# Module under test: wifi_multi_target (Phase 4 — multi-target AP builder)
#
# Pure-logic helper that builds a flat target list from the selected
# entries of an AP list.  Zero HAL / RTOS / display dependencies.
# ------------------------------------------------------------------
add_executable(test_wifi_multi_target
    test_wifi_multi_target.c
    ${M1_ROOT}/m1_csrc/wifi_multi_target.c
    ${M1_ROOT}/m1_csrc/wifi_ap_record.c
)
target_include_directories(test_wifi_multi_target PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_wifi_multi_target PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_wifi_multi_target PRIVATE sanitizers)
endif()
add_test(NAME wifi_multi_target COMMAND test_wifi_multi_target)


# ------------------------------------------------------------------
# Module under test: m1_amiibo (Amiibo master-key re-signing, ported from
# bedge117/M1 "C3" — NFC/amiibo/{nfc3d,mbedtls_shim,tiny_aes,sha256,m1_amiibo})
#
# Vendored crypto (MIT / public domain) + original glue code that re-signs a
# 540-byte NTAG215 amiibo dump's HMACs for its own UID using a user-supplied
# key_retail.bin. Uses the host FatFs stub (ff.h) for f_open/f_read.
# ------------------------------------------------------------------
add_executable(test_m1_amiibo
    test_m1_amiibo.c
    ${M1_ROOT}/NFC/amiibo/m1_amiibo.c
    ${M1_ROOT}/NFC/amiibo/amiibo.c
    ${M1_ROOT}/NFC/amiibo/keygen.c
    ${M1_ROOT}/NFC/amiibo/drbg.c
    ${M1_ROOT}/NFC/amiibo/mbedtls_shim.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/NFC/amiibo/sha256.c
)
target_include_directories(test_m1_amiibo PRIVATE
    ${STUBS_DIR}            # ff.h stub
    ${M1_ROOT}/NFC/amiibo
)
target_link_libraries(test_m1_amiibo PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_m1_amiibo PRIVATE sanitizers)
endif()
add_test(NAME m1_amiibo COMMAND test_m1_amiibo)

# ------------------------------------------------------------------
# Module under test: bounded LZ4 decoding and generated ESP32 stub payloads
# ------------------------------------------------------------------
add_executable(test_lz4_block
    test_lz4_block.c
    ${M1_ROOT}/Esp32_serial_flasher/src/lz4_block.c
    ${M1_ROOT}/Esp32_serial_flasher/src/esp_stubs.c
)
target_include_directories(test_lz4_block PRIVATE
    ${STUBS_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${M1_ROOT}/Esp32_serial_flasher/include
    ${M1_ROOT}/Esp32_serial_flasher/private_include
)
target_link_libraries(test_lz4_block PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_lz4_block PRIVATE sanitizers)
endif()
add_test(NAME lz4_block COMMAND test_lz4_block)

# ------------------------------------------------------------------
# Module under test: esp_stub .rodata placement guard (issue #747)
# Source-level regression guard ensuring the ESP32-C6 flasher-stub
# payloads stay in flash (.rodata) and do not regress into RAM (.data).
# Parses esp_stubs.c and esp_loader.h as text — no firmware/vendored deps.
# ------------------------------------------------------------------
add_executable(test_esp_stub_rodata
    test_esp_stub_rodata.c
)
target_include_directories(test_esp_stub_rodata PRIVATE
    ${STUBS_DIR}
)
target_compile_definitions(test_esp_stub_rodata PRIVATE
    ESP_STUBS_SRC_PATH="${M1_ROOT}/Esp32_serial_flasher/src/esp_stubs.c"
    ESP_LOADER_HDR_PATH="${M1_ROOT}/Esp32_serial_flasher/include/esp_loader.h"
)
target_link_libraries(test_esp_stub_rodata PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp_stub_rodata PRIVATE sanitizers)
endif()
add_test(NAME esp_stub_rodata COMMAND test_esp_stub_rodata)

# ------------------------------------------------------------------
# Module under test: POCSAG receiver stream decoder and message history
# ------------------------------------------------------------------
add_executable(test_pocsag_receiver
    test_pocsag_receiver.c
    ${M1_ROOT}/Sub_Ghz/pocsag_receiver.c
)
target_include_directories(test_pocsag_receiver PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_pocsag_receiver PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pocsag_receiver PRIVATE sanitizers)
endif()
add_test(NAME pocsag_receiver COMMAND test_pocsag_receiver)

add_executable(test_pocsag_tx_encoder
    test_pocsag_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/pager_transmitter.c
    ${M1_ROOT}/Sub_Ghz/pocsag_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/flex_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/pocsag_receiver.c
)
target_include_directories(test_pocsag_tx_encoder PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_pocsag_tx_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pocsag_tx_encoder PRIVATE sanitizers)
endif()
add_test(NAME pocsag_tx_encoder COMMAND test_pocsag_tx_encoder)

add_executable(test_pager_tx_waveform
    test_pager_tx_waveform.c
    ${M1_ROOT}/Sub_Ghz/pager_tx_waveform.c
    ${M1_ROOT}/Sub_Ghz/pager_transmitter.c
    ${M1_ROOT}/Sub_Ghz/pocsag_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/flex_tx_encoder.c
)
target_include_directories(test_pager_tx_waveform PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_pager_tx_waveform PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pager_tx_waveform PRIVATE sanitizers)
endif()
add_test(NAME pager_tx_waveform COMMAND test_pager_tx_waveform)

add_executable(test_pager_filter
    test_pager_filter.c
    ${M1_ROOT}/Sub_Ghz/pager_filter.c
)
target_include_directories(test_pager_filter PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_pager_filter PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pager_filter PRIVATE sanitizers)
endif()
add_test(NAME pager_filter COMMAND test_pager_filter)

add_executable(test_pager_history
    test_pager_history.c
    ${M1_ROOT}/Sub_Ghz/pager_history_format.c
    ${M1_ROOT}/Sub_Ghz/pocsag_receiver.c
    ${M1_ROOT}/m1_csrc/pager_history_storage.c
    ${M1_ROOT}/m1_csrc/m1_file_util.c
)
target_compile_definitions(test_pager_history PRIVATE
    PAGER_HISTORY_PATH="/tmp/m1_pager_history_test.dat"
    PAGER_HISTORY_TEMP_PATH="/tmp/m1_pager_history_test.tmp"
    PAGER_HISTORY_BACKUP_PATH="/tmp/m1_pager_history_test.bak"
)
target_include_directories(test_pager_history PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_pager_history PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pager_history PRIVATE sanitizers)
endif()
add_test(NAME pager_history COMMAND test_pager_history)

add_executable(test_pager_time_sync
    test_pager_time_sync.c
    ${M1_ROOT}/m1_csrc/pager_time_sync.c
    ${M1_ROOT}/m1_csrc/m1_clock_util.c
)
target_include_directories(test_pager_time_sync PRIVATE
    ${M1_ROOT}/Sub_Ghz
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_pager_time_sync PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pager_time_sync PRIVATE sanitizers)
endif()
add_test(NAME pager_time_sync COMMAND test_pager_time_sync)

# ------------------------------------------------------------------
# Module under test: FLEX receiver framing and page decoding
# ------------------------------------------------------------------
add_executable(test_flex_receiver
    test_flex_receiver.c
    ${M1_ROOT}/Sub_Ghz/flex_receiver.c
)
target_include_directories(test_flex_receiver PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_flex_receiver PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flex_receiver PRIVATE sanitizers)
endif()
add_test(NAME flex_receiver COMMAND test_flex_receiver)

add_executable(test_flex_tx_encoder
    test_flex_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/pager_transmitter.c
    ${M1_ROOT}/Sub_Ghz/pocsag_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/flex_tx_encoder.c
    ${M1_ROOT}/Sub_Ghz/flex_receiver.c
    ${M1_ROOT}/Sub_Ghz/pager_flex4_selftest.c
)
target_include_directories(test_flex_tx_encoder PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_flex_tx_encoder PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_flex_tx_encoder PRIVATE sanitizers)
endif()
add_test(NAME flex_tx_encoder COMMAND test_flex_tx_encoder)

# ------------------------------------------------------------------
# Module under test: restaurant pager field decoding and editing
# ------------------------------------------------------------------
add_executable(test_restaurant_pager
    test_restaurant_pager.c
    ${M1_ROOT}/Sub_Ghz/restaurant_pager.c
)
target_include_directories(test_restaurant_pager PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_restaurant_pager PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_restaurant_pager PRIVATE sanitizers)
endif()
add_test(NAME restaurant_pager COMMAND test_restaurant_pager)

add_executable(test_restaurant_pager_settings
    test_restaurant_pager_settings.c
    ${M1_ROOT}/Sub_Ghz/restaurant_pager_settings.c
)
target_include_directories(test_restaurant_pager_settings PRIVATE
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_restaurant_pager_settings PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_restaurant_pager_settings PRIVATE sanitizers)
endif()
add_test(NAME restaurant_pager_settings COMMAND test_restaurant_pager_settings)

add_executable(test_subghz_saved_path
    test_subghz_saved_path.c
    ${M1_ROOT}/m1_csrc/subghz_saved_path.c
)
target_include_directories(test_subghz_saved_path PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_subghz_saved_path PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_saved_path PRIVATE sanitizers)
endif()
add_test(NAME subghz_saved_path COMMAND test_subghz_saved_path)

# ------------------------------------------------------------------
# Module under test: TPMS receiver history and sensor deduplication
# ------------------------------------------------------------------
add_executable(test_tpms_receiver
    test_tpms_receiver.c
    ${M1_ROOT}/Sub_Ghz/tpms_receiver.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_schrader_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_tpms_receiver PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/Sub_Ghz
)
target_link_libraries(test_tpms_receiver PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_tpms_receiver PRIVATE sanitizers)
endif()
add_test(NAME tpms_receiver COMMAND test_tpms_receiver)

# ------------------------------------------------------------------
# Module under test: Queens puzzle game pure logic
# (generator, solver, conflict/win/auto-exclude checks, high scores)
# ------------------------------------------------------------------
add_executable(test_queens_logic
    test_queens_logic.c
    ${M1_ROOT}/apps/games/src/queens_logic.c
)
target_include_directories(test_queens_logic PRIVATE
    ${M1_ROOT}/apps/games/src
)
target_link_libraries(test_queens_logic PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_queens_logic PRIVATE sanitizers)
endif()
add_test(NAME queens_logic COMMAND test_queens_logic)

# ------------------------------------------------------------------
# Module under test: home-screen status text layout
# ------------------------------------------------------------------
add_executable(test_home_screen_layout
    test_home_screen_layout.c
)
target_include_directories(test_home_screen_layout PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_home_screen_layout PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_home_screen_layout PRIVATE sanitizers)
endif()
add_test(NAME home_screen_layout COMMAND test_home_screen_layout)

# ------------------------------------------------------------------
# Module under test: persistent startup diagnostic status formatting
# ------------------------------------------------------------------
add_executable(test_m1_diag_status
    test_m1_diag_status.c
)
target_include_directories(test_m1_diag_status PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_m1_diag_status PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_m1_diag_status PRIVATE sanitizers)
endif()
add_test(NAME m1_diag_status COMMAND test_m1_diag_status)

# ------------------------------------------------------------------
# Module under test: SD-card detect IRQ lifecycle guard
# ------------------------------------------------------------------
add_executable(test_sdcard_detect
    test_sdcard_detect.c
)
target_include_directories(test_sdcard_detect PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_sdcard_detect PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_sdcard_detect PRIVATE sanitizers)
endif()
add_test(NAME sdcard_detect COMMAND test_sdcard_detect)

# ------------------------------------------------------------------
# Module under test: logger DMA clock/init ordering
# ------------------------------------------------------------------
add_executable(test_logdb_init_order
    test_logdb_init_order.c
)
target_compile_definitions(test_logdb_init_order PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_logdb_init_order PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_logdb_init_order PRIVATE sanitizers)
endif()
add_test(NAME logdb_init_order COMMAND test_logdb_init_order)

# ------------------------------------------------------------------
# Module under test: boot diagnostics must not depend on logger startup
# ------------------------------------------------------------------
add_executable(test_diag_boot_no_logging
    test_diag_boot_no_logging.c
)
target_compile_definitions(test_diag_boot_no_logging PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_diag_boot_no_logging PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_diag_boot_no_logging PRIVATE sanitizers)
endif()
add_test(NAME diag_boot_no_logging COMMAND test_diag_boot_no_logging)

# ------------------------------------------------------------------
# Module under test: Meshtastic serial stream framing
# ------------------------------------------------------------------
add_executable(test_meshtastic_framing
    test_meshtastic_framing.c
    ${M1_ROOT}/apps/meshtastic/src/meshtastic_framing.c
)
target_include_directories(test_meshtastic_framing PRIVATE
    ${M1_ROOT}/apps/meshtastic/src
)
target_link_libraries(test_meshtastic_framing PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_meshtastic_framing PRIVATE sanitizers)
endif()
add_test(NAME meshtastic_framing COMMAND test_meshtastic_framing)

# Meshtastic protocol review regressions: selected channel serialization,
# secure-key entropy failure handling, channel response callback decoding.
file(GLOB MESHTASTIC_PROTO_SOURCES CONFIGURE_DEPENDS
    ${M1_ROOT}/apps/meshtastic/lib/meshtastic_api/meshtastic/*.pb.c
)
add_executable(test_meshtastic_review
    test_meshtastic_review.c
    ${M1_ROOT}/apps/meshtastic/src/protocol.c
    ${M1_ROOT}/apps/meshtastic/lib/nanopb/pb_common.c
    ${M1_ROOT}/apps/meshtastic/lib/nanopb/pb_decode.c
    ${M1_ROOT}/apps/meshtastic/lib/nanopb/pb_encode.c
    ${MESHTASTIC_PROTO_SOURCES}
)
target_include_directories(test_meshtastic_review PRIVATE
    ${M1_ROOT}/apps/meshtastic
    ${M1_ROOT}/apps/meshtastic/include
    ${M1_ROOT}/apps/meshtastic/src
    ${M1_ROOT}/apps/meshtastic/lib/nanopb
    ${M1_ROOT}/apps/meshtastic/lib/meshtastic_api
)
if(MSVC)
    target_compile_options(test_meshtastic_review PRIVATE /Gy /Gw)
    target_link_options(test_meshtastic_review PRIVATE /OPT:REF)
else()
    target_compile_options(test_meshtastic_review PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(test_meshtastic_review PRIVATE -Wl,--gc-sections)
endif()
target_link_libraries(test_meshtastic_review PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_meshtastic_review PRIVATE sanitizers)
endif()
add_test(NAME meshtastic_review COMMAND test_meshtastic_review)

# Meshtastic notification sequencing is tick-driven so it never blocks the
# app's UART polling loop while tones and LED alerts are playing.
add_executable(test_meshtastic_notify
    test_meshtastic_notify.c
    ${M1_ROOT}/apps/meshtastic/src/notify.c
    ${M1_ROOT}/apps/meshtastic/src/rtttl.c
)
target_include_directories(test_meshtastic_notify PRIVATE
    ${M1_ROOT}/apps/meshtastic
    ${M1_ROOT}/apps/meshtastic/include
    ${M1_ROOT}/apps/meshtastic/src
    ${M1_ROOT}/apps/meshtastic/lib/nanopb
    ${M1_ROOT}/apps/meshtastic/lib/meshtastic_api
)
target_link_libraries(test_meshtastic_notify PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_meshtastic_notify PRIVATE sanitizers)
endif()
add_test(NAME meshtastic_notify COMMAND test_meshtastic_notify)

# Secure random bytes must fail closed instead of using the legacy rand()
# fallback when the STM32 TRNG reports an entropy error.
add_executable(test_m1_rng_secure
    test_m1_rng_secure.c
    ${M1_ROOT}/m1_csrc/m1_rng.c
)
target_include_directories(test_m1_rng_secure BEFORE PRIVATE
    ${STUBS_DIR}/rng
)
target_include_directories(test_m1_rng_secure PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_m1_rng_secure PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_m1_rng_secure PRIVATE sanitizers)
endif()
add_test(NAME m1_rng_secure COMMAND test_m1_rng_secure)

# Firmware wiring regressions for UART ownership cleanup/handoff, keyboard
# service cadence, settings directories, SNR units, and vendored license text.
add_executable(test_meshtastic_review_wiring
    test_meshtastic_review_wiring.c
)
target_compile_definitions(test_meshtastic_review_wiring PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_include_directories(test_meshtastic_review_wiring PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_meshtastic_review_wiring PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_meshtastic_review_wiring PRIVATE sanitizers)
endif()
add_test(NAME meshtastic_review_wiring COMMAND test_meshtastic_review_wiring)


# ESP32 lifecycle lock waits must bracket long bounded waits with WDT kicks.
add_executable(test_esp32_hal_lifecycle
    test_esp32_hal_lifecycle.c
)
target_include_directories(test_esp32_hal_lifecycle PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_hal_lifecycle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_esp32_hal_lifecycle PRIVATE sanitizers)
endif()
add_test(NAME esp32_hal_lifecycle COMMAND test_esp32_hal_lifecycle)

add_executable(test_esp32_scene_lifecycle
    test_esp32_scene_lifecycle.c
)
target_include_directories(test_esp32_scene_lifecycle PRIVATE
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_esp32_scene_lifecycle PRIVATE unity)
target_compile_definitions(test_esp32_scene_lifecycle PRIVATE M1_ROOT="${M1_ROOT}")
if(TARGET sanitizers)
    target_link_libraries(test_esp32_scene_lifecycle PRIVATE sanitizers)
endif()
add_test(NAME esp32_scene_lifecycle COMMAND test_esp32_scene_lifecycle)

if(UNIX)
    find_package(Threads REQUIRED)
    add_executable(test_wifi_cred_concurrency test_wifi_cred_concurrency.c)
    target_include_directories(test_wifi_cred_concurrency PRIVATE ${M1_ROOT}/m1_csrc)
    target_link_libraries(test_wifi_cred_concurrency PRIVATE unity Threads::Threads)
    if(TARGET sanitizers)
        target_link_libraries(test_wifi_cred_concurrency PRIVATE sanitizers)
    endif()
    add_test(NAME wifi_cred_concurrency COMMAND test_wifi_cred_concurrency)
endif()


# Destructive-choice labels must provide a distinct cancellable button.
add_executable(test_delete_choice_labels
    test_delete_choice_labels.c
)
target_compile_definitions(test_delete_choice_labels PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_delete_choice_labels PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_delete_choice_labels PRIVATE sanitizers)
endif()
add_test(NAME delete_choice_labels COMMAND test_delete_choice_labels)

# POCSAG pulse draining must yield even under a continuous RF noise floor.
add_executable(test_pocsag_scene_lifecycle
    test_pocsag_scene_lifecycle.c
)
target_compile_definitions(test_pocsag_scene_lifecycle PRIVATE
    M1_ROOT="${M1_ROOT}"
)
target_link_libraries(test_pocsag_scene_lifecycle PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_pocsag_scene_lifecycle PRIVATE sanitizers)
endif()
add_test(NAME pocsag_scene_lifecycle COMMAND test_pocsag_scene_lifecycle)
# Shared Sub-GHz receiver wiring: initial hop frequency, modulation selection,
# and a dwell long enough for the slowest audited protocol frames.
add_executable(test_subghz_receiver_contract
    test_subghz_receiver_contract.c
    ${M1_ROOT}/Sub_Ghz/subghz_modem_profile.c
)
target_compile_definitions(test_subghz_receiver_contract PRIVATE M1_ROOT="${M1_ROOT}")
target_include_directories(test_subghz_receiver_contract PRIVATE ${M1_ROOT}/Sub_Ghz ${M1_ROOT}/m1_csrc)
target_link_libraries(test_subghz_receiver_contract PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_receiver_contract PRIVATE sanitizers)
endif()
add_test(NAME subghz_receiver_contract COMMAND test_subghz_receiver_contract)

add_executable(test_subghz_guided_scan
    test_subghz_guided_scan.c
    ${M1_ROOT}/Sub_Ghz/subghz_guided_scan.c
    ${M1_ROOT}/Sub_Ghz/rf_smart_scan.c
    ${M1_ROOT}/Sub_Ghz/rf_sweep.c
    ${M1_ROOT}/Sub_Ghz/rf_protocol_db.c
)
target_include_directories(test_subghz_guided_scan PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_subghz_guided_scan PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_guided_scan PRIVATE sanitizers)
endif()
add_test(NAME subghz_guided_scan COMMAND test_subghz_guided_scan)

add_executable(test_subghz_modem_profile
    test_subghz_modem_profile.c
    ${M1_ROOT}/Sub_Ghz/subghz_modem_profile.c
)
target_include_directories(test_subghz_modem_profile PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_subghz_modem_profile PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_modem_profile PRIVATE sanitizers)
endif()
add_test(NAME subghz_modem_profile COMMAND test_subghz_modem_profile)

add_executable(test_subghz_pager_modem_profile
    test_subghz_pager_modem_profile.c
    ${M1_ROOT}/Sub_Ghz/subghz_pager_modem_profile.c
)
target_include_directories(test_subghz_pager_modem_profile PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_subghz_pager_modem_profile PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_pager_modem_profile PRIVATE sanitizers)
endif()
add_test(NAME subghz_pager_modem_profile COMMAND test_subghz_pager_modem_profile)

add_executable(test_subghz_flex_sample_buffer
    test_subghz_flex_sample_buffer.c
    ${M1_ROOT}/Sub_Ghz/subghz_flex_sample_buffer.c
)
find_package(Threads REQUIRED)
target_include_directories(test_subghz_flex_sample_buffer PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_subghz_flex_sample_buffer PRIVATE unity Threads::Threads)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_flex_sample_buffer PRIVATE sanitizers)
endif()
add_test(NAME subghz_flex_sample_buffer COMMAND test_subghz_flex_sample_buffer)

add_executable(test_ring_buffer
    test_ring_buffer.c
    ${M1_ROOT}/m1_csrc/m1_ring_buffer.c
)
target_include_directories(test_ring_buffer PRIVATE ${STUBS_DIR} ${M1_ROOT}/m1_csrc)
target_link_libraries(test_ring_buffer PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_ring_buffer PRIVATE sanitizers)
endif()
add_test(NAME ring_buffer COMMAND test_ring_buffer)

add_executable(test_subghz_cts_wait
    test_subghz_cts_wait.c
    ${M1_ROOT}/Sub_Ghz/subghz_cts_wait.c
)
target_include_directories(test_subghz_cts_wait PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_subghz_cts_wait PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_cts_wait PRIVATE sanitizers)
endif()
add_test(NAME subghz_cts_wait COMMAND test_subghz_cts_wait)

add_executable(test_text_scroll
    test_text_scroll.c
    ${M1_ROOT}/m1_csrc/text_scroll.c
)
target_include_directories(test_text_scroll PRIVATE ${M1_ROOT}/m1_csrc)
target_link_libraries(test_text_scroll PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_text_scroll PRIVATE sanitizers)
endif()
add_test(NAME text_scroll COMMAND test_text_scroll)

# ---------- subghz_hitag2_hell (streaming Hitag2 Hell recovery) ----------
add_executable(test_hitag2_hell
    test_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_hitag2_hell PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_hitag2_hell PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_hitag2_hell PRIVATE sanitizers)
endif()
add_test(NAME hitag2_hell COMMAND test_hitag2_hell)

# ---------- subghz_hitag2_keys (UID key database parsing/verification) ----------
add_executable(test_hitag2_keys
    test_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_hitag2_keys PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_hitag2_keys PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_hitag2_keys PRIVATE sanitizers)
endif()
add_test(NAME hitag2_keys COMMAND test_hitag2_keys)

# ---------- subghz_hitag2_key_store (FatFs replacement error handling) ----------
add_executable(test_hitag2_key_store
    test_hitag2_key_store.c
    ${M1_ROOT}/m1_csrc/subghz_hitag2_key_store.c
    ${M1_ROOT}/m1_csrc/m1_file_util.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
)
target_include_directories(test_hitag2_key_store PRIVATE
    ${STUBS_DIR} ${M1_ROOT}/m1_csrc ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_hitag2_key_store PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_hitag2_key_store PRIVATE sanitizers)
endif()
add_test(NAME hitag2_key_store COMMAND test_hitag2_key_store)


# ---------- KAT whole-burst Manchester automotive decoders ----------
add_executable(test_subghz_auto_burst
    test_subghz_auto_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_auto_burst.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_subaru_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_porsche_cayenne.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_siemens.c
    ${M1_ROOT}/Sub_Ghz/subghz_sheriff_cfm.c
    ${M1_ROOT}/Sub_Ghz/subghz_keeloq.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v5.c
    ${M1_ROOT}/Sub_Ghz/subghz_mercedes_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_gm.c
    ${M1_ROOT}/Sub_Ghz/subghz_mercedes_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_tesla_charge.c
    ${M1_ROOT}/Sub_Ghz/subghz_nidec_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_hyundai_kia_rio.c
    ${M1_ROOT}/Sub_Ghz/subghz_marelli.c
    ${M1_ROOT}/Sub_Ghz/subghz_santa_fe.c
    ${M1_ROOT}/Sub_Ghz/subghz_vag_polo.c
    ${M1_ROOT}/Sub_Ghz/subghz_ducato_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v6.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v7.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v9.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v2_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_continental.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_v10.c
    ${M1_ROOT}/Sub_Ghz/subghz_mitsubishi_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_mazda_v1.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_arf.c
    ${M1_ROOT}/Sub_Ghz/subghz_datsun_lada.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v4.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_rolling.c
    ${M1_ROOT}/Sub_Ghz/subghz_volvo_s40.c
    ${M1_ROOT}/Sub_Ghz/subghz_lexus_ux.c
    ${M1_ROOT}/Sub_Ghz/subghz_psa_two_button.c
    ${M1_ROOT}/Sub_Ghz/subghz_vw1.c
    ${M1_ROOT}/Sub_Ghz/subghz_ldv_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_lexus_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_fzv.c
    ${M1_ROOT}/Sub_Ghz/subghz_nissan_v0.c
    ${M1_ROOT}/Sub_Ghz/subghz_toyota_foxfw.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_v2.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_audi_v3.c
    ${M1_ROOT}/Sub_Ghz/subghz_bmw_cas3.c
    ${M1_ROOT}/Sub_Ghz/subghz_suzuki_ts002.c
    ${M1_ROOT}/Sub_Ghz/subghz_honda_kr5v2x1x.c
    ${M1_ROOT}/Sub_Ghz/subghz_mic6sc2.c
    ${M1_ROOT}/Sub_Ghz/subghz_opel_mokka.c
    ${M1_ROOT}/Sub_Ghz/subghz_siemens_5wy72xx.c
    ${M1_ROOT}/Sub_Ghz/subghz_alps_fwb1u545.c
    ${M1_ROOT}/Sub_Ghz/subghz_code_alarm_frdpc2002.c
    ${M1_ROOT}/Sub_Ghz/subghz_astrostart_2000.c
    ${M1_ROOT}/Sub_Ghz/subghz_chrysler_car_remote.c
    ${M1_ROOT}/Sub_Ghz/subghz_compustar_1wg3r.c
    ${M1_ROOT}/Sub_Ghz/subghz_audiovox_pro_oe3b.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_rke.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_hell.c
    ${M1_ROOT}/Sub_Ghz/subghz_hitag2_keys.c
    ${M1_ROOT}/m1_csrc/bit_util.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/Sub_Ghz/subghz_renault_v1_bruteforce.c
    ${M1_ROOT}/Sub_Ghz/subghz_bruteforce_job.c
    ${STUBS_DIR}/subghz_sheriff_test_keys.c
    ${M1_ROOT}/Sub_Ghz/protocols/m1_auto_burst_decode.c
    ${STUBS_DIR}/subghz_decode_impl.c
)
target_include_directories(test_subghz_auto_burst PRIVATE
    ${STUBS_DIR} ${M1_ROOT}/m1_csrc ${M1_ROOT}/Sub_Ghz ${M1_ROOT}/Sub_Ghz/protocols)
target_link_libraries(test_subghz_auto_burst PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_auto_burst PRIVATE sanitizers)
endif()
add_test(NAME subghz_auto_burst COMMAND test_subghz_auto_burst)

# ---------- KAT MARELLI saved-key replay ----------
add_executable(test_subghz_marelli
    test_subghz_marelli.c
    ${M1_ROOT}/Sub_Ghz/subghz_marelli.c
)
target_include_directories(test_subghz_marelli PRIVATE
    ${STUBS_DIR} ${M1_ROOT}/m1_csrc ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_subghz_marelli PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_subghz_marelli PRIVATE sanitizers)
endif()
add_test(NAME subghz_marelli COMMAND test_subghz_marelli)

add_executable(test_profile_float
    test_profile_float.c
    ${M1_ROOT}/m1_csrc/profile_float.c
)
target_include_directories(test_profile_float PRIVATE ${M1_ROOT}/m1_csrc)
target_link_libraries(test_profile_float PRIVATE unity m)
if(TARGET sanitizers)
    target_link_libraries(test_profile_float PRIVATE sanitizers)
endif()
add_test(NAME profile_float COMMAND test_profile_float)

add_executable(test_nfc_ats_restore
    test_nfc_ats_restore.c
    ${M1_ROOT}/m1_csrc/nfc_ats_restore.c
)
target_include_directories(test_nfc_ats_restore PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
)
target_link_libraries(test_nfc_ats_restore PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_ats_restore PRIVATE sanitizers)
endif()
add_test(NAME nfc_ats_restore COMMAND test_nfc_ats_restore)

add_executable(test_nfc_apdu_cli
    test_nfc_apdu_cli.c
    ${M1_ROOT}/m1_csrc/nfc_apdu_cli.c
    ${M1_ROOT}/m1_csrc/cli_args.c
    ${M1_ROOT}/m1_csrc/nfc_nfcv_raw.c
    ${M1_ROOT}/m1_csrc/crc16_ccitt.c
    ${M1_ROOT}/NFC/Middlewares/ST/rfal/Src/rfal_crc.c
)
target_include_directories(test_nfc_apdu_cli PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/Middlewares/ST/rfal/Src
)
target_link_libraries(test_nfc_apdu_cli PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_apdu_cli PRIVATE sanitizers)
endif()
add_test(NAME nfc_apdu_cli COMMAND test_nfc_apdu_cli)

add_executable(test_nfc_dump_cli
    test_nfc_dump_cli.c
    ${M1_ROOT}/m1_csrc/nfc_dump_cli.c
    ${M1_ROOT}/m1_csrc/cli_args.c
    ${M1_ROOT}/m1_csrc/nfc_classify.c
    ${M1_ROOT}/m1_csrc/nfc_slix.c
)
target_include_directories(test_nfc_dump_cli PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/NFC_drv/common
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_nfc_dump_cli PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_dump_cli PRIVATE sanitizers)
endif()
add_test(NAME nfc_dump_cli COMMAND test_nfc_dump_cli)

add_executable(test_nfc_scanner
    test_nfc_scanner.c
    ${M1_ROOT}/m1_csrc/nfc_scanner.c
    ${M1_ROOT}/m1_csrc/nfc_classify.c
    ${M1_ROOT}/m1_csrc/nfc_slix.c
    ${M1_ROOT}/m1_csrc/nfc_desfire.c
    ${M1_ROOT}/m1_csrc/nfc_ntag.c
    ${M1_ROOT}/m1_csrc/sha1_oneblock.c
    ${M1_ROOT}/NFC/amiibo/tiny_aes.c
    ${M1_ROOT}/NFC/NFC_drv/legacy/nfc_poller_helpers.c
)
target_include_directories(test_nfc_scanner PRIVATE
    ${STUBS_DIR}
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/NFC/amiibo
    ${M1_ROOT}/NFC/NFC_drv/legacy
)
target_link_libraries(test_nfc_scanner PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_nfc_scanner PRIVATE sanitizers)
endif()
add_test(NAME nfc_scanner COMMAND test_nfc_scanner)

add_executable(test_rfid_cli_parse
    test_rfid_cli_parse.c
    ${M1_ROOT}/m1_csrc/rfid_cli_parse.c
    ${M1_ROOT}/m1_csrc/cli_args.c
)
target_include_directories(test_rfid_cli_parse PRIVATE
    ${M1_ROOT}/m1_csrc
    ${M1_ROOT}/lfrfid
)
target_link_libraries(test_rfid_cli_parse PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_rfid_cli_parse PRIVATE sanitizers)
endif()
add_test(NAME rfid_cli_parse COMMAND test_rfid_cli_parse)

add_executable(test_cli_abort
    test_cli_abort.c
    ${M1_ROOT}/m1_csrc/cli_abort.c
)
target_include_directories(test_cli_abort PRIVATE ${M1_ROOT}/m1_csrc)
target_link_libraries(test_cli_abort PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_cli_abort PRIVATE sanitizers)
endif()
add_test(NAME cli_abort COMMAND test_cli_abort)

set(M1_MANCHESTER_DECODER_TEST_TARGETS
    test_flipper_subghz
    test_subghz_key_encoder
    test_subghz_protocol_decode
    test_subghz_manchester_protocols
    test_subghz_pwm_framing
    test_subghz_custom_waveforms
    test_subghz_chamberlain_code
    test_subghz_rogue_fixed
    test_subghz_edge_s508
    test_subghz_elero
    test_subghz_capture_integration
    test_subghz_replay_integration
    test_subghz_somfy_iohc
    test_subghz_rojaflex
    test_ford_decode
    test_kia_v1_v2_decode
    test_kia_v5_v7_decode
    test_fiat_decode
    test_mazda_subaru_chrysler_decode
    test_subghz_proto_pirate
    test_subghz_auto_burst
    test_subghz_manchester_codec
)
foreach(test_target IN LISTS M1_MANCHESTER_DECODER_TEST_TARGETS)
    target_sources(${test_target} PRIVATE
        ${M1_ROOT}/Sub_Ghz/subghz_manchester_decoder.c
        ${M1_ROOT}/Sub_Ghz/subghz_manchester_row.c
    )
endforeach()

set(M1_BLOCKS_MATH_TEST_TARGETS
    test_subghz_registry
    test_subghz_key_encoder
    test_subghz_protocol_decode
    test_subghz_manchester_protocols
    test_subghz_pwm_framing
    test_subghz_custom_waveforms
    test_subghz_hcs
    test_subghz_keeloq
    test_subghz_keeloq_create
    test_subghz_signal_fields
    test_subghz_signal_format
    test_subghz_weather_parse
    test_subghz_button_override
    test_subghz_proto_pirate
)
foreach(test_target IN LISTS M1_BLOCKS_MATH_TEST_TARGETS)
    target_sources(${test_target} PRIVATE ${M1_ROOT}/Sub_Ghz/subghz_blocks_math.c)
endforeach()

add_executable(test_si446x_frequency
    test_si446x_frequency.c
    ${M1_ROOT}/Sub_Ghz/si446x_frequency.c
)
target_include_directories(test_si446x_frequency PRIVATE ${M1_ROOT}/Sub_Ghz)
target_link_libraries(test_si446x_frequency PRIVATE unity)
if(TARGET sanitizers)
    target_link_libraries(test_si446x_frequency PRIVATE sanitizers)
endif()
add_test(NAME si446x_frequency COMMAND test_si446x_frequency)
