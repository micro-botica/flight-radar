// Firmware update over Wi-Fi: which files are accepted and release versions.
#include <stdio.h>
#include <string.h>

#include <string>

#include "../src/data/ota_core.h"
#include "test_check.h"

namespace {

// The first bytes of an ESP32-S3 app image as the build makes it.
void appHeader(uint8_t* h) {
  memset(h, 0, ota::kHeaderBytes);
  h[0] = 0xE9;  // image magic
  h[1] = 6;     // segment count
  h[12] = 9;    // chip id: ESP32-S3
  h[32] = 0x32;  // app description magic 0xABCD5432, little endian
  h[33] = 0x54;
  h[34] = 0xCD;
  h[35] = 0xAB;
}

}  // namespace

static void testFileNames() {
  puts("only the update file of a release (or a .bin build) is accepted");
  CHECK(ota::checkFileName("flight-radar-v1.2.0-update.bin") == ota::Check::Ok);
  CHECK(ota::checkFileName("firmware.bin") == ota::Check::Ok);
  CHECK(ota::checkFileName("FIRMWARE.BIN") == ota::Check::Ok);
  CHECK(ota::checkFileName("flight-radar-v1.2.0-full.bin") == ota::Check::FullImage);
  CHECK(ota::checkFileName("flight-radar-v1.2.0-FULL.bin") == ota::Check::FullImage);
  CHECK(ota::checkFileName("SHA256SUMS.txt") == ota::Check::NotBin);
  CHECK(ota::checkFileName("") == ota::Check::NotBin);
  CHECK(ota::checkFileName(nullptr) == ota::Check::NotBin);
  CHECK(ota::checkFileName("bin") == ota::Check::NotBin);
}

static void testHeader() {
  puts("the header must be an ESP32-S3 app image");
  uint8_t h[ota::kHeaderBytes];
  appHeader(h);
  CHECK(ota::checkHeader(h, sizeof(h)) == ota::Check::Ok);
  CHECK(ota::checkHeader(h, sizeof(h) - 1) == ota::Check::TooSmall);
  CHECK(ota::checkHeader(nullptr, 100) == ota::Check::TooSmall);

  appHeader(h);
  h[0] = 0x00;
  CHECK(ota::checkHeader(h, sizeof(h)) == ota::Check::NotAnApp);

  // A full image starts with the bootloader: image magic, but no app
  // description at offset 32.
  appHeader(h);
  h[32] = 0x00;
  CHECK(ota::checkHeader(h, sizeof(h)) == ota::Check::NotAnApp);

  appHeader(h);
  h[12] = 0;  // ESP32
  CHECK(ota::checkHeader(h, sizeof(h)) == ota::Check::WrongChip);
}

static void testSize() {
  puts("the file must fit in the update partition");
  const size_t partition = 0x640000;
  CHECK(ota::checkSize(0, partition) == ota::Check::TooSmall);
  CHECK(ota::checkSize(10, partition) == ota::Check::TooSmall);
  CHECK(ota::checkSize(1500000, partition) == ota::Check::Ok);
  CHECK(ota::checkSize(partition, partition) == ota::Check::Ok);
  CHECK(ota::checkSize(partition + 1, partition) == ota::Check::TooLarge);
}

static void testErrorTexts() {
  puts("every rejection has a message");
  CHECK(std::string(ota::errorText(ota::Check::Ok)).empty());
  const ota::Check bad[] = {ota::Check::NotBin,   ota::Check::FullImage, ota::Check::TooSmall,
                            ota::Check::TooLarge, ota::Check::NotAnApp,  ota::Check::WrongChip};
  for (ota::Check c : bad) CHECK(!std::string(ota::errorText(c)).empty());
}

static void testParseVersion() {
  puts("release versions are parsed like the release workflow");
  ota::Version v;
  CHECK(ota::parseVersion("v1.2.3", v));
  CHECK(v.major == 1 && v.minor == 2 && v.patch == 3 && v.pre.empty());
  CHECK(ota::parseVersion("v0.10.0-beta1", v));
  CHECK(v.major == 0 && v.minor == 10 && v.patch == 0 && v.pre == "beta1");
  CHECK(ota::parseVersion("v1.0.0-rc.2", v));
  CHECK(v.pre == "rc.2");

  CHECK(!ota::parseVersion("dev", v));
  CHECK(!ota::parseVersion("1.2.3", v));
  CHECK(!ota::parseVersion("v1.2", v));
  CHECK(!ota::parseVersion("v1.2.3-", v));
  CHECK(!ota::parseVersion("v1.2.3-beta 1", v));
  CHECK(!ota::parseVersion("v1.2.3.4", v));
  CHECK(!ota::parseVersion("", v));
}

static void testCompareVersions() {
  puts("versions compare by number, a pre-release before its release");
  auto cmp = [](const char* a, const char* b) {
    ota::Version va, vb;
    ota::parseVersion(a, va);
    ota::parseVersion(b, vb);
    return ota::compareVersions(va, vb);
  };
  CHECK(cmp("v1.2.0", "v1.2.0") == 0);
  CHECK(cmp("v1.2.0", "v1.10.0") == -1);
  CHECK(cmp("v2.0.0", "v1.9.9") == 1);
  CHECK(cmp("v1.2.1", "v1.2.0") == 1);
  CHECK(cmp("v1.2.0-beta1", "v1.2.0") == -1);
  CHECK(cmp("v1.2.0", "v1.2.0-beta1") == 1);
  CHECK(cmp("v1.2.0-beta1", "v1.2.0-beta2") == -1);
}

static void testVersionFromFileName() {
  puts("the version is read from a release file name");
  std::string v;
  CHECK(ota::versionFromFileName("flight-radar-v1.2.0-update.bin", v));
  CHECK(v == "v1.2.0");
  CHECK(ota::versionFromFileName("flight-radar-v0.2.0-beta1-update.bin", v));
  CHECK(v == "v0.2.0-beta1");
  CHECK(!ota::versionFromFileName("firmware.bin", v));
  CHECK(!ota::versionFromFileName("flight-radar-v1.2.0-full.bin", v));
  CHECK(!ota::versionFromFileName("flight-radar-v1.2.0-update (1).bin", v));
  CHECK(!ota::versionFromFileName("flight-radar--update.bin", v));
  CHECK(!ota::versionFromFileName(nullptr, v));
}

void runOtaTests() {
  testFileNames();
  testHeader();
  testSize();
  testErrorTexts();
  testParseVersion();
  testCompareVersions();
  testVersionFromFileName();
}
