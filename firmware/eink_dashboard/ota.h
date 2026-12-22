// Firmware updates over the network: encrypted (AES-256-GCM) and signed (ECDSA P-256) on the Mac
// (tools/release.sh), checked here before the new firmware is switched on. See README "Updates über das Netz".
#pragma once
#include <Arduino.h>
#include "net.h"

#if __has_include("ota_build.h")
#include "ota_build.h"  // version and keys, written for every build by tools/build_fw.sh
#endif
#ifndef FW_VERSION
#define FW_VERSION 0UL  // built without tools/build_fw.sh (e.g. Arduino IDE): no updates
#define FW_GIT ""
#endif

enum OtaResult {
  OTA_OFF,        // not set up (no OTA_URL / keys)
  OTA_CURRENT,    // the server's release is checked and not newer
  OTA_HELD,       // a newer, checked release waits (battery, time, earlier failures, other key)
  OTA_ERROR,      // no valid manifest, or the download / a check failed
  OTA_INSTALLED,  // the new firmware is written and checked: restart to run it
};

// Looks for a newer release and installs it. Call online, with the clock set; batteryPct -1 = unknown.
OtaResult otaCheckAndInstall(int batteryPct, const char* lastFrame);
// GET a small file from the update server, with the device's access. False if it is not set up.
bool otaServerGet(const char* file, Buf& out, size_t maxBytes);
// The running firmware is new and not confirmed yet (it is rolled back if it sleeps or restarts unconfirmed).
bool otaPendingVerify();
// Keep the running firmware: call once it has shown it works (online, update server reached, panel drawn).
void otaConfirm();
// Forget the failure counter (RTC memory written by another firmware build).
void otaResetState();
