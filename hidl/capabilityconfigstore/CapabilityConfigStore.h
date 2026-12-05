/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <functional>
#include <map>
#include <string>

#include <vendor/qti/hardware/capabilityconfigstore/1.0/ICapabilityConfigStore.h>

namespace vendor::qti::hardware::capabilityconfigstore::V1_0::implementation {

using ::android::hardware::Return;
using ::android::hardware::hidl_string;

/**
 * Open-source replacement for the proprietary QTI CapabilityConfigStore @1.0 HAL.
 * Loads <CapabilityStore><namespace name="..."><capability key="..." value="..."/>
 * XML files from /vendor/etc/configstore/ once at passthrough HAL instantiation.
 */
class CapabilityConfigStore : public ICapabilityConfigStore {
  public:
    explicit CapabilityConfigStore(std::string configDir = "/vendor/etc/configstore");
    ~CapabilityConfigStore() override = default;

    void loadConfigs();

    Return<void> getConfig(const hidl_string& area, const hidl_string& key,
                           getConfig_cb _hidl_cb) override;

  private:
    void parseXmlFile(const std::string& path);

    std::string mConfigDir;
    bool mDebug = false;
    std::map<std::string, std::map<std::string, std::string, std::less<>>, std::less<>> mConfigs;
};

extern "C" ICapabilityConfigStore* HIDL_FETCH_ICapabilityConfigStore(const char* name);

}  // namespace vendor::qti::hardware::capabilityconfigstore::V1_0::implementation
