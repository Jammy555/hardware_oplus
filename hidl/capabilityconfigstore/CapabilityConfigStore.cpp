/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "vendor.qti.hardware.capabilityconfigstore@1.0-impl"

#include "CapabilityConfigStore.h"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <string_view>
#include <utility>
#include <vector>

#include <android-base/logging.h>
#include <android-base/properties.h>
#include <tinyxml2.h>

namespace vendor::qti::hardware::capabilityconfigstore::V1_0::implementation {

namespace {

constexpr std::string_view kXmlSuffix = ".xml";

bool hasXmlExtension(std::string_view name) {
    return name.size() > kXmlSuffix.size() &&
           name.compare(name.size() - kXmlSuffix.size(), kXmlSuffix.size(), kXmlSuffix) == 0;
}

}  // namespace

CapabilityConfigStore::CapabilityConfigStore(std::string configDir)
    : mConfigDir(std::move(configDir)) {}

void CapabilityConfigStore::parseXmlFile(const std::string& path) {
    if (mDebug) {
        LOG(INFO) << "Loading capability config file: " << path;
    }

    tinyxml2::XMLDocument doc;
    if (doc.LoadFile(path.c_str()) != tinyxml2::XML_SUCCESS) {
        LOG(ERROR) << "Failed to parse config file " << path << ": " << doc.ErrorStr();
        return;
    }

    const tinyxml2::XMLElement* root = doc.RootElement();
    if (root == nullptr) {
        LOG(ERROR) << "Empty config document: " << path;
        return;
    }
    if (std::strcmp(root->Name(), "CapabilityStore") != 0) {
        LOG(ERROR) << "Unexpected root element '" << root->Name() << "' in " << path;
        return;
    }

    for (const tinyxml2::XMLElement* nsElem = root->FirstChildElement(); nsElem != nullptr;
         nsElem = nsElem->NextSiblingElement()) {
        if (std::strcmp(nsElem->Name(), "namespace") != 0) {
            LOG(ERROR) << "Unexpected child element '" << nsElem->Name() << "' in " << path;
            continue;
        }
        const char* nsName = nsElem->Attribute("name");
        if (nsName == nullptr || nsName[0] == '\0') {
            LOG(ERROR) << "Namespace element missing non-empty 'name' attribute in " << path;
            continue;
        }

        auto& nsMap = mConfigs[nsName];
        for (const tinyxml2::XMLElement* capElem = nsElem->FirstChildElement("capability");
             capElem != nullptr; capElem = capElem->NextSiblingElement("capability")) {
            const char* key = capElem->Attribute("key");
            const char* value = capElem->Attribute("value");
            if (key == nullptr || value == nullptr) {
                continue;
            }
            if (mDebug) {
                LOG(INFO) << "Capability namespace=" << nsName << " key=" << key
                          << " value=" << value;
            }
            nsMap[key] = value;
        }
    }
}

void CapabilityConfigStore::loadConfigs() {
    mConfigs.clear();

    // Only read vendor_cap_configstore_dbg_prop on debuggable builds; SEPolicy restricts
    // vendor_hal_capabilityconfigstore_qti_default from reading it on user builds.
    mDebug = android::base::GetBoolProperty("ro.debuggable", false) &&
             android::base::GetBoolProperty("persist.vendor.cap_configstore_debug", false);

    DIR* dir = opendir(mConfigDir.c_str());
    if (dir == nullptr) {
        PLOG(ERROR) << "Could not open capability config directory: " << mConfigDir;
        return;
    }

    std::vector<std::string> files;
    for (struct dirent* entry = readdir(dir); entry != nullptr; entry = readdir(dir)) {
        if (hasXmlExtension(entry->d_name)) {
            files.emplace_back(entry->d_name);
        }
    }
    closedir(dir);

    std::sort(files.begin(), files.end());
    for (const std::string& filename : files) {
        parseXmlFile(mConfigDir + "/" + filename);
    }
}

Return<void> CapabilityConfigStore::getConfig(const hidl_string& area, const hidl_string& key,
                                              getConfig_cb _hidl_cb) {
    CommandResult result{};
    result.result_type = Result::NOT_FOUND;

    const std::string_view areaView(area.c_str(), area.size());
    const std::string_view keyView(key.c_str(), key.size());

    if (mDebug) {
        LOG(INFO) << "getConfig area=" << areaView << " key=" << keyView;
    }

    if (auto nsIt = mConfigs.find(areaView); nsIt != mConfigs.end()) {
        if (auto keyIt = nsIt->second.find(keyView); keyIt != nsIt->second.end()) {
            result.result_type = Result::SUCCESS;
            result.value = keyIt->second;
            if (mDebug) {
                LOG(INFO) << "Found capability value=" << result.value;
            }
        }
    }

    _hidl_cb(result);
    return {};
}

ICapabilityConfigStore* HIDL_FETCH_ICapabilityConfigStore(const char* /* name */) {
    auto* store = new CapabilityConfigStore();
    store->loadConfigs();
    return store;
}

}  // namespace vendor::qti::hardware::capabilityconfigstore::V1_0::implementation

