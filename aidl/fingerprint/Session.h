/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include "LegacyHal.h"

#include <aidl/android/hardware/biometrics/fingerprint/BnSession.h>
#include <aidl/android/hardware/biometrics/fingerprint/ISessionCallback.h>

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <vector>

namespace aidl::android::hardware::biometrics::fingerprint {

class Session : public BnSession, public ILegacyHalListener {
  public:
    Session(LegacyHal* hal, int32_t userId, std::shared_ptr<ISessionCallback> cb);
    ~Session() override;

    void onHalMessage(const fingerprint_msg_t& msg) override;
    void cancelOperation(uint64_t opSeq);

    ndk::ScopedAStatus generateChallenge() override;
    ndk::ScopedAStatus revokeChallenge(int64_t challenge) override;
    ndk::ScopedAStatus enroll(
            const ::aidl::android::hardware::keymaster::HardwareAuthToken& hat,
            std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>*
                    out) override;
    ndk::ScopedAStatus authenticate(
            int64_t operationId,
            std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>*
                    out) override;
    ndk::ScopedAStatus detectInteraction(
            std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>*
                    out) override;
    ndk::ScopedAStatus enumerateEnrollments() override;
    ndk::ScopedAStatus removeEnrollments(const std::vector<int32_t>& enrollmentIds) override;
    ndk::ScopedAStatus getAuthenticatorId() override;
    ndk::ScopedAStatus invalidateAuthenticatorId() override;
    ndk::ScopedAStatus resetLockout(
            const ::aidl::android::hardware::keymaster::HardwareAuthToken& hat) override;
    ndk::ScopedAStatus close() override;

    ndk::ScopedAStatus onPointerDown(int32_t pointerId, int32_t x, int32_t y, float minor,
                                     float major) override;
    ndk::ScopedAStatus onPointerUp(int32_t pointerId) override;
    ndk::ScopedAStatus onUiReady() override;

    ndk::ScopedAStatus authenticateWithContext(
            int64_t operationId,
            const ::aidl::android::hardware::biometrics::common::OperationContext& context,
            std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>*
                    out) override;
    ndk::ScopedAStatus enrollWithContext(
            const ::aidl::android::hardware::keymaster::HardwareAuthToken& hat,
            const ::aidl::android::hardware::biometrics::common::OperationContext& context,
            std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>*
                    out) override;
    ndk::ScopedAStatus detectInteractionWithContext(
            const ::aidl::android::hardware::biometrics::common::OperationContext& context,
            std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>*
                    out) override;
    ndk::ScopedAStatus onPointerDownWithContext(const PointerContext& context) override;
    ndk::ScopedAStatus onPointerUpWithContext(const PointerContext& context) override;
    ndk::ScopedAStatus onContextChanged(
            const ::aidl::android::hardware::biometrics::common::OperationContext& context)
            override;
    ndk::ScopedAStatus onPointerCancelWithContext(const PointerContext& context) override;
    ndk::ScopedAStatus setIgnoreDisplayTouches(bool shouldIgnore) override;

  private:
    enum class ActiveOp {
        None,
        Enroll,
        Authenticate,
    };

    static AcquiredInfo mapAcquiredInfo(fingerprint_acquired_info_t info, int32_t* vendorCode);
    static Error mapError(fingerprint_error_t error, int32_t* vendorCode);

    void dispatchNextRemove();
    bool completeActiveOpLocked(uint64_t expectedSeq);

    LegacyHal* mHal;
    int32_t mUserId;
    std::shared_ptr<ISessionCallback> mCb;

    std::mutex mStateMutex;
    std::condition_variable mCancelCv;
    ActiveOp mActiveOp = ActiveOp::None;
    uint64_t mOpSeq = 0;
    bool mCancelRequested = false;
    bool mClosed = false;
    bool mIgnoreTouches = false;

    bool mEnumerating = false;
    std::vector<int32_t> mEnumeratedIds;

    std::deque<int32_t> mRemoveQueue;
    bool mRemoving = false;
    std::vector<int32_t> mRemovedIds;
};

}  // namespace aidl::android::hardware::biometrics::fingerprint
