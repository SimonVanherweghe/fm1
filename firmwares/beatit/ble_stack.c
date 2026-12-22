/* SPDX-License-Identifier: MPL-2.0 */
/* fm1-base's own Bluetooth stack (base/bt/ble/ble_stack.c) with another GATT client: sensor_gattc.c looks for heart rate
 * and running cadence where base's ble_gattc.c looks for Bluetooth MIDI. base/device/bt_own.c includes "ble_stack.c",
 * and this folder comes before base/bt/ble on the include path, so this file is the one it gets; everything else is
 * base's, unchanged. After a base update: compare this list with base/bt/ble/ble_stack.c (tests/gattc_test.sh does). */
#define BLE_API static
#include "ble_prim.c"
#if BLE_LL_ENC
#include "ble_aes.c"
#endif
#include "ble_midi.c"
#include "ble_ll.c"
#include "ble_smp.c"
#include "ble_host.c"
#include "ble_att.c"
#include "ble_store.c"
#include "ble_scan.c"
#include "sensor_gattc.c"
#include "ble_central.c"
#define BLE_HW_WL82 1
#include "ble_hw_wl82.c"
