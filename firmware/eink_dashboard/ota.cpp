#include "ota.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <psa/crypto.h>

#include <memory>

#include "config.h"
#include "net.h"
#include "secrets.h"

#define LOG(...) Serial.printf(__VA_ARGS__)

// in secrets.h: the update server (Cloudflare Tunnel) and the Cloudflare Access service token
#ifndef OTA_URL
#define OTA_URL ""
#endif
#ifndef CF_ACCESS_CLIENT_ID
#define CF_ACCESS_CLIENT_ID ""
#endif
#ifndef CF_ACCESS_CLIENT_SECRET
#define CF_ACCESS_CLIENT_SECRET ""
#endif

// a release that failed this often is skipped until a newer one is published (saves the battery)
#define OTA_MAX_TRIES 3
RTC_DATA_ATTR static uint32_t s_failVersion = 0;
RTC_DATA_ATTR static uint8_t s_failCount = 0;

void otaResetState() { s_failVersion = 0; s_failCount = 0; }

// A release that was installed but is not the one running now never got confirmed (crash, watchdog,
// no server): the bootloader went back to the previous firmware. It is remembered in NVS, which,
// unlike RTC memory, survives the panic reset, so the old firmware does not install it again and again.
static uint32_t nvsGet(const char* key) {
  Preferences p;
  if (!p.begin("ota", true)) return 0;
  uint32_t v = p.getUInt(key, 0);
  p.end();
  return v;
}
static void nvsPut(const char* key, uint32_t v) {
  Preferences p;
  if (!p.begin("ota", false)) return;
  if (p.getUInt(key, 0) != v) p.putUInt(key, v);
  p.end();
}
static uint32_t rolledBackVersion() {
  uint32_t tried = nvsGet("tried");
  if (tried && tried != FW_VERSION && tried > FW_VERSION) {  // a newer USB flash also clears it
    LOG("ota: %lu was rolled back, skipping it until a newer release\n", (unsigned long)tried);
    nvsPut("bad", tried);
    nvsPut("tried", 0);
  } else if (tried && tried != FW_VERSION) {
    nvsPut("tried", 0);
  }
  return nvsGet("bad");
}

bool otaPendingVerify() {
  esp_ota_img_states_t st;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) == ESP_OK &&
         st == ESP_OTA_IMG_PENDING_VERIFY;
}

void otaConfirm() {
  if (!otaPendingVerify()) return;
  if (esp_ota_mark_app_valid_cancel_rollback() != ESP_OK) {
    LOG("ota: could not confirm firmware\n");
    return;
  }
  LOG("ota: firmware %lu confirmed\n", (unsigned long)FW_VERSION);
  nvsPut("tried", 0);
}

static String serverUrl(const String& file) {
  return String(OTA_URL) + (String(OTA_URL).endsWith("/") ? "" : "/") + file;
}

bool otaServerGet(const char* file, Buf& out, size_t maxBytes) {
  if (strncmp(OTA_URL, "https://", 8) != 0) return false;
  const HttpHeader auth[] = {{"CF-Access-Client-Id", CF_ACCESS_CLIENT_ID},
                             {"CF-Access-Client-Secret", CF_ACCESS_CLIENT_SECRET}};
  return httpGet(serverUrl(file), out, maxBytes, auth, strlen(CF_ACCESS_CLIENT_ID) ? 2 : 0);
}

#ifndef OTA_AES_KEY_BYTES
OtaResult otaCheckAndInstall(int, const char*) { return OTA_OFF; }
#else

static const uint8_t AES_KEY[32] = OTA_AES_KEY_BYTES;
static const uint8_t PUB_KEY[65] = OTA_PUBKEY_BYTES;  // uncompressed P-256 point

struct Manifest {
  uint32_t version = 0, size = 0;
  int keyId = -1;
  String file, git;
  uint8_t sha[32], nonce[12];
};

static bool unhex(const char* s, uint8_t* out, size_t n) {
  if (!s || strlen(s) != 2 * n) return false;
  for (size_t i = 0; i < n; i++) {
    char b[3] = {s[2 * i], s[2 * i + 1], 0};
    if (!isxdigit((unsigned char)b[0]) || !isxdigit((unsigned char)b[1])) return false;
    out[i] = (uint8_t)strtoul(b, nullptr, 16);
  }
  return true;
}

// manifest.bin = signature (r||s, 64 bytes) + JSON; the signature covers the JSON bytes as they are
static bool verifySignature(const uint8_t* msg, size_t len, const uint8_t* sig) {
  psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
  psa_set_key_type(&a, PSA_KEY_TYPE_ECC_PUBLIC_KEY(PSA_ECC_FAMILY_SECP_R1));
  psa_set_key_bits(&a, 256);
  psa_set_key_usage_flags(&a, PSA_KEY_USAGE_VERIFY_MESSAGE);
  psa_set_key_algorithm(&a, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
  psa_key_id_t key;
  if (psa_import_key(&a, PUB_KEY, sizeof PUB_KEY, &key) != PSA_SUCCESS) return false;
  psa_status_t st = psa_verify_message(key, PSA_ALG_ECDSA(PSA_ALG_SHA_256), msg, len, sig, 64);
  psa_destroy_key(key);
  return st == PSA_SUCCESS;
}

static bool parseManifest(const Buf& b, Manifest& m) {
  if (b.len <= 64 || b.len > 4096) return false;
  if (!verifySignature(b.data + 64, b.len - 64, b.data)) {
    LOG("ota: manifest signature invalid\n");
    return false;
  }
  JsonDocument doc;
  if (deserializeJson(doc, (const char*)b.data + 64, b.len - 64)) return false;
  if (strcmp(doc["project"] | "", "eink-dashboard") != 0 || strcmp(doc["board"] | "", OTA_BOARD) != 0 ||
      strcmp(doc["layout"] | "", "s3-32-2x480000-v1") != 0) {
    LOG("ota: release is for another device\n");
    return false;
  }
  m.version = doc["version"] | 0UL;
  m.size = doc["size"] | 0UL;
  m.keyId = doc["key_id"] | -1;
  m.file = doc["file"] | "";
  m.git = doc["git"] | "";
  return m.version && m.size && m.size <= 0x480000 && m.file == "fw-" + String(m.version) + ".enc" &&
         unhex(doc["sha256"].as<const char*>(), m.sha, 32) &&
         unhex(doc["nonce"].as<const char*>(), m.nonce, 12);
}

// Receives ciphertext || tag from the HTTP client: decrypts as it arrives, hashes the plain image and
// writes it to the other app slot. Nothing is switched on here: that happens only after finish().
class OtaSink : public Stream {
 public:
  explicit OtaSink(const Manifest& m) : m_(m) {}
  ~OtaSink() {
    psa_aead_abort(&aead_);
    psa_hash_abort(&hash_);
    if (key_) psa_destroy_key(key_);
    if (Update.isRunning()) Update.abort();
  }
  bool begin() {
    psa_key_attributes_t a = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&a, PSA_KEY_TYPE_AES);
    psa_set_key_bits(&a, 256);
    psa_set_key_usage_flags(&a, PSA_KEY_USAGE_DECRYPT);
    psa_set_key_algorithm(&a, PSA_ALG_GCM);
    if (psa_import_key(&a, AES_KEY, sizeof AES_KEY, &key_) != PSA_SUCCESS) return fail("key");
    if (psa_aead_decrypt_setup(&aead_, key_, PSA_ALG_GCM) != PSA_SUCCESS ||
        psa_aead_set_nonce(&aead_, m_.nonce, sizeof m_.nonce) != PSA_SUCCESS)
      return fail("gcm setup");
    if (psa_hash_setup(&hash_, PSA_ALG_SHA_256) != PSA_SUCCESS) return fail("sha setup");
    if (!Update.begin(m_.size, U_FLASH)) return fail(Update.errorString());
    return true;
  }
  size_t write(uint8_t c) override { return write(&c, 1); }
  size_t write(const uint8_t* p, size_t n) override {
    if (failed_) return 0;
    for (size_t done = 0; done < n;) {
      if (got_ < m_.size) {  // ciphertext
        size_t take = std::min({n - done, (size_t)(m_.size - got_), sizeof out_});
        size_t len = 0;
        if (psa_aead_update(&aead_, p + done, take, out_, sizeof out_, &len) != PSA_SUCCESS || !emit(len)) return 0;
        done += take;
        got_ += take;
      } else if (got_ < m_.size + sizeof tag_) {  // the GCM tag at the end
        tag_[got_++ - m_.size] = p[done++];
      } else {
        fail("too long");
        return 0;
      }
    }
    return n;
  }
  // all checks; only then the new firmware becomes the one to boot
  bool finish() {
    if (failed_) return false;
    if (got_ != m_.size + sizeof tag_) return fail("incomplete");
    size_t len = 0;
    if (psa_aead_verify(&aead_, out_, sizeof out_, &len, tag_, sizeof tag_) != PSA_SUCCESS) return fail("GCM tag");
    if (!emit(len)) return false;
    uint8_t sha[32];
    size_t shaLen = 0;
    if (psa_hash_finish(&hash_, sha, sizeof sha, &shaLen) != PSA_SUCCESS || shaLen != 32 ||
        memcmp(sha, m_.sha, 32) != 0)
      return fail("SHA-256");
    if (written_ != m_.size) return fail("size");
    if (!Update.end()) return fail(Update.errorString());  // also checks the ESP image and its own hash
    return true;
  }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}

 private:
  bool emit(size_t len) {  // plain bytes -> hash + flash
    if (!len) return true;
    if (psa_hash_update(&hash_, out_, len) != PSA_SUCCESS) return fail("sha");
    if (Update.write(out_, len) != len) return fail(Update.errorString());
    written_ += len;
    return true;
  }
  bool fail(const char* why) {
    if (!failed_) LOG("ota: %s\n", why);
    failed_ = true;
    return false;
  }
  const Manifest& m_;
  psa_key_id_t key_ = 0;
  psa_aead_operation_t aead_ = PSA_AEAD_OPERATION_INIT;
  psa_hash_operation_t hash_ = PSA_HASH_OPERATION_INIT;
  uint8_t out_[4096];
  uint8_t tag_[16];
  uint32_t got_ = 0, written_ = 0;
  bool failed_ = false;
};

OtaResult otaCheckAndInstall(int batteryPct, const char* lastFrame) {
  if (!strlen(OTA_URL)) return OTA_OFF;
  if (strncmp(OTA_URL, "https://", 8) != 0) return OTA_ERROR;
  if (psa_crypto_init() != PSA_SUCCESS) {
    LOG("ota: no crypto\n");
    return OTA_ERROR;
  }
  char status[64];
  snprintf(status, sizeof status, "%lu %s %.23s", (unsigned long)FW_VERSION,
           otaPendingVerify() ? "pending" : "running", lastFrame);
  const HttpHeader auth[] = {{"X-Dashboard-Status", status},
                             {"CF-Access-Client-Id", CF_ACCESS_CLIENT_ID},
                             {"CF-Access-Client-Secret", CF_ACCESS_CLIENT_SECRET}};
  const size_t nAuth = strlen(CF_ACCESS_CLIENT_ID) ? 3 : 1;

  uint32_t t0 = millis();
  Buf b;
  Manifest m;
  bool ok = httpGet(serverUrl("manifest.bin"), b, 4096, auth, nAuth) && parseManifest(b, m);
  b.clear();
  if (!ok) {
    LOG("ota: no valid manifest (%u ms)\n", (unsigned)(millis() - t0));
    return OTA_ERROR;
  }
  LOG("ota: running %lu, server has %lu (%s) in %u ms\n", (unsigned long)FW_VERSION, (unsigned long)m.version,
      m.git.c_str(), (unsigned)(millis() - t0));
  if (m.keyId != OTA_KEY_ID) return OTA_ERROR;
  if (m.version <= FW_VERSION) return OTA_CURRENT;
  const uint32_t bad = rolledBackVersion();

  const esp_partition_t* slot = esp_ota_get_next_update_partition(nullptr);
  const char* hold = nullptr;
  if (!slot || slot->size != 0x480000 || m.size > slot->size) hold = "wrong app partition";
  else if (batteryPct >= 0 && batteryPct < OTA_MIN_BATTERY_PCT) hold = "battery too low";
  else if (millis() > OTA_LATEST_START_MS) hold = "no time left in this wake-up";
  else if (m.version == s_failVersion && s_failCount >= OTA_MAX_TRIES) hold = "failed too often, waiting for a newer release";
  else if (m.version == bad) hold = "rolled back earlier, waiting for a newer release";
  else if (otaPendingVerify()) hold = "running firmware not confirmed yet";
  if (hold) {
    LOG("ota: %lu waits: %s\n", (unsigned long)m.version, hold);
    return OTA_HELD;
  }

  t0 = millis();
  bool installed = false;
  {
    std::unique_ptr<OtaSink> sink(new OtaSink(m));  // 4 KB buffer: on the heap, not the loop task's stack
    installed = sink->begin() && httpStream(serverUrl(m.file), *sink, auth, nAuth) && sink->finish();
  }
  if (!installed) {
    if (s_failVersion != m.version) { s_failVersion = m.version; s_failCount = 0; }
    s_failCount++;
    LOG("ota: update to %lu failed (try %d of %d)\n", (unsigned long)m.version, s_failCount, OTA_MAX_TRIES);
    return OTA_ERROR;
  }
  nvsPut("tried", m.version);
  LOG("ota: %lu (%u bytes) checked and installed in %u ms\n", (unsigned long)m.version, (unsigned)m.size,
      (unsigned)(millis() - t0));
  return OTA_INSTALLED;
}
#endif
