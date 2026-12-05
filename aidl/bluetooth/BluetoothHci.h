/*
 * Copyright (C) 2024 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <aidl/android/hardware/bluetooth/BnBluetoothHci.h>
#include <aidl/android/hardware/bluetooth/IBluetoothHciCallbacks.h>
#include <aidl/android/hardware/bluetooth/Status.h>
#include <android/binder_auto_utils.h>
#include <android/hardware/bluetooth/1.0/IBluetoothHci.h>
#include <android/hardware/bluetooth/1.0/IBluetoothHciCallbacks.h>
#include <utils/StrongPointer.h>

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <vector>

namespace aidl::android::hardware::bluetooth::impl {

class BluetoothHci : public BnBluetoothHci {
  public:
    BluetoothHci();
    ~BluetoothHci() override;

    ::ndk::ScopedAStatus initialize(
            const std::shared_ptr<::aidl::android::hardware::bluetooth::IBluetoothHciCallbacks>& cb) override;
    ::ndk::ScopedAStatus sendHciCommand(const std::vector<uint8_t>& packet) override;
    ::ndk::ScopedAStatus sendAclData(const std::vector<uint8_t>& packet) override;
    ::ndk::ScopedAStatus sendScoData(const std::vector<uint8_t>& packet) override;
    ::ndk::ScopedAStatus sendIsoData(const std::vector<uint8_t>& packet) override;
    ::ndk::ScopedAStatus close() override;

  private:
    class HidlCallbackProxy : public ::android::hardware::bluetooth::V1_0::IBluetoothHciCallbacks {
      public:
        explicit HidlCallbackProxy(
                const std::shared_ptr<::aidl::android::hardware::bluetooth::IBluetoothHciCallbacks>& cb);
        ~HidlCallbackProxy() override = default;

        ::android::hardware::Return<void> initializationComplete(
                ::android::hardware::bluetooth::V1_0::Status status) override;
        ::android::hardware::Return<void> hciEventReceived(
                const ::android::hardware::hidl_vec<uint8_t>& event) override;
        ::android::hardware::Return<void> aclDataReceived(
                const ::android::hardware::hidl_vec<uint8_t>& data) override;
        ::android::hardware::Return<void> scoDataReceived(
                const ::android::hardware::hidl_vec<uint8_t>& data) override;

      private:
        std::shared_ptr<::aidl::android::hardware::bluetooth::IBluetoothHciCallbacks> mCb;
    };

    using DataHandlerGetFn = void* (*)();
    using DataHandlerSendDataFn = size_t (*)(void* /*this*/, int /*ProtocolType*/,
                                             int /*HciPacketType*/, const uint8_t* /*data*/,
                                             size_t /*len*/);

    void closeLocked();
    static void onClientDied(void* cookie);
    static void onClientUnlinked(void* cookie);

    std::mutex mMutex;
    ::android::sp<::android::hardware::bluetooth::V1_0::IBluetoothHci> mBackend;
    ::android::sp<HidlCallbackProxy> mHidlCallbackProxy;
    std::shared_ptr<::aidl::android::hardware::bluetooth::IBluetoothHciCallbacks> mAidlCb;
    ::ndk::ScopedAIBinder_DeathRecipient mDeathRecipient;
    bool mInitialized = false;
    DataHandlerGetFn mDataHandlerGet = nullptr;
    DataHandlerSendDataFn mDataHandlerSendData = nullptr;
};

}  // namespace aidl::android::hardware::bluetooth::impl

