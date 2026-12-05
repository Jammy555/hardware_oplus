/*
 * Copyright (C) 2024 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "android.hardware.bluetooth-service.qti"

#include "BluetoothHci.h"

#include <android-base/logging.h>
#include <dlfcn.h>

namespace aidl::android::hardware::bluetooth::impl {

BluetoothHci::HidlCallbackProxy::HidlCallbackProxy(
        const std::shared_ptr<::aidl::android::hardware::bluetooth::IBluetoothHciCallbacks>& cb)
    : mCb(cb) {}

::android::hardware::Return<void> BluetoothHci::HidlCallbackProxy::initializationComplete(
        ::android::hardware::bluetooth::V1_0::Status status) {
    if (mCb) {
        ::aidl::android::hardware::bluetooth::Status aidlStatus;
        switch (status) {
            case ::android::hardware::bluetooth::V1_0::Status::SUCCESS:
                aidlStatus = ::aidl::android::hardware::bluetooth::Status::SUCCESS;
                break;
            case ::android::hardware::bluetooth::V1_0::Status::TRANSPORT_ERROR:
                aidlStatus = ::aidl::android::hardware::bluetooth::Status::UNABLE_TO_OPEN_INTERFACE;
                break;
            case ::android::hardware::bluetooth::V1_0::Status::INITIALIZATION_ERROR:
                aidlStatus = ::aidl::android::hardware::bluetooth::Status::HARDWARE_INITIALIZATION_ERROR;
                break;
            default:
                aidlStatus = ::aidl::android::hardware::bluetooth::Status::UNKNOWN;
                break;
        }
        auto ret = mCb->initializationComplete(aidlStatus);
        if (!ret.isOk()) {
            LOG(ERROR) << "AIDL initializationComplete callback failed: " << ret.getDescription();
        }
    }
    return ::android::hardware::Void();
}

::android::hardware::Return<void> BluetoothHci::HidlCallbackProxy::hciEventReceived(
        const ::android::hardware::hidl_vec<uint8_t>& event) {
    if (mCb) {
        std::vector<uint8_t> data(event.begin(), event.end());
        auto ret = mCb->hciEventReceived(data);
        if (!ret.isOk()) {
            LOG(ERROR) << "AIDL hciEventReceived callback failed: " << ret.getDescription();
        }
    }
    return ::android::hardware::Void();
}

::android::hardware::Return<void> BluetoothHci::HidlCallbackProxy::aclDataReceived(
        const ::android::hardware::hidl_vec<uint8_t>& data) {
    if (mCb) {
        std::vector<uint8_t> vec(data.begin(), data.end());
        auto ret = mCb->aclDataReceived(vec);
        if (!ret.isOk()) {
            LOG(ERROR) << "AIDL aclDataReceived callback failed: " << ret.getDescription();
        }
    }
    return ::android::hardware::Void();
}

::android::hardware::Return<void> BluetoothHci::HidlCallbackProxy::scoDataReceived(
        const ::android::hardware::hidl_vec<uint8_t>& data) {
    if (mCb) {
        std::vector<uint8_t> vec(data.begin(), data.end());
        auto ret = mCb->scoDataReceived(vec);
        if (!ret.isOk()) {
            LOG(ERROR) << "AIDL scoDataReceived callback failed: " << ret.getDescription();
        }
    }
    return ::android::hardware::Void();
}

BluetoothHci::BluetoothHci() {
    void* qtiHandle = nullptr;
    mBackend = ::android::hardware::bluetooth::V1_0::IBluetoothHci::getService("default", true /* getStub */);
    if (!mBackend) {
        LOG(WARNING) << "IBluetoothHci::getService(default, true) failed, attempting dlopen fallback";
        qtiHandle = dlopen("android.hardware.bluetooth@1.0-impl-qti.so", RTLD_NOW);
        if (qtiHandle) {
            auto fetcher = reinterpret_cast<::android::hardware::bluetooth::V1_0::IBluetoothHci* (*)(const char*)>(
                    dlsym(qtiHandle, "HIDL_FETCH_IBluetoothHci"));
            if (fetcher) {
                mBackend = fetcher("default");
            }
        }
    }
    CHECK(mBackend != nullptr) << "Unable to load Qualcomm Bluetooth 1.0 hardware backend";
    LOG(INFO) << "Qualcomm Bluetooth 1.0 hardware backend successfully bound to AIDL daemon";

    if (!qtiHandle) {
        qtiHandle = dlopen("android.hardware.bluetooth@1.0-impl-qti.so", RTLD_NOLOAD | RTLD_NOW);
    }
    if (qtiHandle) {
        mDataHandlerGet = reinterpret_cast<DataHandlerGetFn>(
                dlsym(qtiHandle, "_ZN7android8hardware9bluetooth4V1_014implementation11DataHandler3GetEv"));
        mDataHandlerSendData = reinterpret_cast<DataHandlerSendDataFn>(
                dlsym(qtiHandle,
                      "_ZN7android8hardware9bluetooth4V1_014implementation11DataHandler8SendDataE12ProtocolType13HciPacketTypePKhm"));
    }
    if (mDataHandlerGet && mDataHandlerSendData) {
        LOG(INFO) << "Resolved QTI DataHandler::SendData for direct HCI ISO TX";
    } else {
        LOG(WARNING) << "QTI DataHandler ISO symbols unavailable; sendIsoData will drop packets";
    }

    mDeathRecipient = ::ndk::ScopedAIBinder_DeathRecipient(
            AIBinder_DeathRecipient_new(&BluetoothHci::onClientDied));
    AIBinder_DeathRecipient_setOnUnlinked(mDeathRecipient.get(),
                                          &BluetoothHci::onClientUnlinked);
}

void BluetoothHci::onClientDied(void* cookie) {
    LOG(WARNING) << "Bluetooth stack client died, closing QTI HCI backend";
    auto* self = static_cast<BluetoothHci*>(cookie);
    if (self) {
        self->close();
    }
}

void BluetoothHci::onClientUnlinked(void* /*cookie*/) {}

void BluetoothHci::closeLocked() {
    if (mAidlCb) {
        AIBinder_unlinkToDeath(mAidlCb->asBinder().get(), mDeathRecipient.get(), this);
        mAidlCb.reset();
    }
    if (mInitialized && mBackend) {
        auto ret = mBackend->close();
        if (!ret.isOk()) {
            LOG(WARNING) << "HIDL close failed: " << ret.description();
        }
        mInitialized = false;
    }
    mHidlCallbackProxy.clear();
}

BluetoothHci::~BluetoothHci() {
    close();
}

::ndk::ScopedAStatus BluetoothHci::initialize(
        const std::shared_ptr<::aidl::android::hardware::bluetooth::IBluetoothHciCallbacks>& cb) {
    if (!mBackend) {
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }
    if (!cb) {
        LOG(ERROR) << "BluetoothHci::initialize called with null callback";
        return ndk::ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
    }

    std::lock_guard<std::mutex> lock(mMutex);
    if (mInitialized || mAidlCb) {
        LOG(WARNING) << "Stale Bluetooth HCI session active during initialize(); closing first";
        closeLocked();
    }

    mAidlCb = cb;
    mHidlCallbackProxy = new HidlCallbackProxy(cb);
    mInitialized = true;
    AIBinder_linkToDeath(cb->asBinder().get(), mDeathRecipient.get(), this);

    auto ret = mBackend->initialize(mHidlCallbackProxy);
    if (!ret.isOk()) {
        LOG(ERROR) << "HIDL BluetoothHci::initialize failed: " << ret.description();
        closeLocked();
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    return ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus BluetoothHci::sendHciCommand(const std::vector<uint8_t>& packet) {
    if (!mBackend) {
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    ::android::hardware::hidl_vec<uint8_t> hidlPacket;
    hidlPacket.setToExternal(const_cast<uint8_t*>(packet.data()), packet.size());

    auto ret = mBackend->sendHciCommand(hidlPacket);
    if (!ret.isOk()) {
        LOG(ERROR) << "HIDL sendHciCommand failed: " << ret.description();
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    return ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus BluetoothHci::sendAclData(const std::vector<uint8_t>& packet) {
    if (!mBackend) {
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    ::android::hardware::hidl_vec<uint8_t> hidlPacket;
    hidlPacket.setToExternal(const_cast<uint8_t*>(packet.data()), packet.size());

    auto ret = mBackend->sendAclData(hidlPacket);
    if (!ret.isOk()) {
        LOG(ERROR) << "HIDL sendAclData failed: " << ret.description();
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    return ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus BluetoothHci::sendScoData(const std::vector<uint8_t>& packet) {
    if (!mBackend) {
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    ::android::hardware::hidl_vec<uint8_t> hidlPacket;
    hidlPacket.setToExternal(const_cast<uint8_t*>(packet.data()), packet.size());

    auto ret = mBackend->sendScoData(hidlPacket);
    if (!ret.isOk()) {
        LOG(ERROR) << "HIDL sendScoData failed: " << ret.description();
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }

    return ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus BluetoothHci::sendIsoData(const std::vector<uint8_t>& packet) {
    if (!mBackend) {
        return ndk::ScopedAStatus::fromServiceSpecificError(-1);
    }
    if (packet.empty()) {
        return ndk::ScopedAStatus::ok();
    }

    if (mDataHandlerGet && mDataHandlerSendData) {
        void* dh = mDataHandlerGet();
        if (!dh) {
            LOG(ERROR) << "DataHandler::Get() returned null for ISO TX";
            return ndk::ScopedAStatus::fromServiceSpecificError(-1);
        }
        // Verified from @1.0-impl-qti.so disassembly: TYPE_BT=0, HCI_PACKET_TYPE_ISO_DATA=5
        constexpr int kProtocolTypeBt = 0;
        constexpr int kHciPacketTypeIso = 5;
        size_t written = mDataHandlerSendData(dh, kProtocolTypeBt, kHciPacketTypeIso,
                                              packet.data(), packet.size());
        if (written == 0) {
            LOG(ERROR) << "DataHandler::SendData(ISO) failed (0 bytes written)";
            return ndk::ScopedAStatus::fromServiceSpecificError(-1);
        }
        return ndk::ScopedAStatus::ok();
    }

    LOG(WARNING) << "sendIsoData: DataHandler symbols unavailable, dropping ISO packet";
    return ndk::ScopedAStatus::ok();
}

::ndk::ScopedAStatus BluetoothHci::close() {
    std::lock_guard<std::mutex> lock(mMutex);
    closeLocked();
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::bluetooth::impl

