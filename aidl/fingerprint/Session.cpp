/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "android.hardware.biometrics.fingerprint-service.oplus"

#include "Session.h"

#include "CancellationSignal.h"
#include "HatUtil.h"

#include <android-base/logging.h>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <thread>
#include <utility>

namespace aidl::android::hardware::biometrics::fingerprint {

namespace {
constexpr int kLegacyErrorLockoutPermanent = 9;
constexpr int32_t kOplusGoodixReadyVendorCode = 3;
constexpr auto kCancelFallbackTimeout = std::chrono::milliseconds(200);
}  // namespace

Session::Session(LegacyHal* hal, int32_t userId, std::shared_ptr<ISessionCallback> cb)
    : mHal(hal), mUserId(userId), mCb(std::move(cb)) {}

Session::~Session() {
    if (mHal != nullptr) {
        mHal->clearListener(this);
    }
}

AcquiredInfo Session::mapAcquiredInfo(fingerprint_acquired_info_t info, int32_t* vendorCode) {
    *vendorCode = 0;
    const int raw = static_cast<int>(info);
    if (raw >= FINGERPRINT_ACQUIRED_VENDOR_BASE) {
        *vendorCode = raw - FINGERPRINT_ACQUIRED_VENDOR_BASE;
        return AcquiredInfo::VENDOR;
    }
    switch (info) {
        case FINGERPRINT_ACQUIRED_GOOD:
            return AcquiredInfo::GOOD;
        case FINGERPRINT_ACQUIRED_PARTIAL:
            return AcquiredInfo::PARTIAL;
        case FINGERPRINT_ACQUIRED_INSUFFICIENT:
            return AcquiredInfo::INSUFFICIENT;
        case FINGERPRINT_ACQUIRED_IMAGER_DIRTY:
            return AcquiredInfo::SENSOR_DIRTY;
        case FINGERPRINT_ACQUIRED_TOO_SLOW:
            return AcquiredInfo::TOO_SLOW;
        case FINGERPRINT_ACQUIRED_TOO_FAST:
            return AcquiredInfo::TOO_FAST;
        case FINGERPRINT_ACQUIRED_DETECTED:
            return AcquiredInfo::START;
        default:
            return AcquiredInfo::UNKNOWN;
    }
}

Error Session::mapError(fingerprint_error_t error, int32_t* vendorCode) {
    *vendorCode = 0;
    const int raw = static_cast<int>(error);
    if (raw >= FINGERPRINT_ERROR_VENDOR_BASE) {
        *vendorCode = raw - FINGERPRINT_ERROR_VENDOR_BASE;
        return Error::VENDOR;
    }
    switch (error) {
        case FINGERPRINT_ERROR_HW_UNAVAILABLE:
            return Error::HW_UNAVAILABLE;
        case FINGERPRINT_ERROR_UNABLE_TO_PROCESS:
            return Error::UNABLE_TO_PROCESS;
        case FINGERPRINT_ERROR_TIMEOUT:
            return Error::TIMEOUT;
        case FINGERPRINT_ERROR_NO_SPACE:
            return Error::NO_SPACE;
        case FINGERPRINT_ERROR_CANCELED:
            return Error::CANCELED;
        case FINGERPRINT_ERROR_UNABLE_TO_REMOVE:
            return Error::UNABLE_TO_REMOVE;
        default:
            return Error::HW_UNAVAILABLE;
    }
}

bool Session::completeActiveOpLocked(uint64_t expectedSeq) {
    if (mActiveOp == ActiveOp::None || mOpSeq != expectedSeq) {
        return false;
    }
    mActiveOp = ActiveOp::None;
    mCancelRequested = false;
    mCancelCv.notify_all();
    return true;
}

void Session::dispatchNextRemove() {
    int32_t nextFid = 0;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mClosed || mRemoveQueue.empty()) {
            mRemoving = false;
            return;
        }
        nextFid = mRemoveQueue.front();
        mRemoveQueue.pop_front();
    }

    const int rc = mHal->remove(static_cast<uint32_t>(mUserId), static_cast<uint32_t>(nextFid));
    if (rc != 0) {
        std::vector<int32_t> removed;
        bool hasMore = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            hasMore = !mRemoveQueue.empty();
            if (!hasMore) {
                mRemoving = false;
                removed.swap(mRemovedIds);
            }
        }
        if (hasMore) {
            dispatchNextRemove();
        } else if (mCb != nullptr) {
            mCb->onEnrollmentsRemoved(removed);
        }
    }
}

void Session::onHalMessage(const fingerprint_msg_t& msg) {
    if (mCb == nullptr) {
        return;
    }

    switch (static_cast<int>(msg.type)) {
        case FINGERPRINT_ERROR: {
            mHal->setDimlayerHbm(false);
            mHal->setFpPress(false);

            const int raw = static_cast<int>(msg.data.error);
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                if (mClosed) {
                    return;
                }
                if (mActiveOp != ActiveOp::None) {
                    completeActiveOpLocked(mOpSeq);
                }
            }

            if (raw == FINGERPRINT_ERROR_LOCKOUT) {
                mCb->onLockoutTimed(30000);
            } else if (raw == kLegacyErrorLockoutPermanent) {
                mCb->onLockoutPermanent();
            } else {
                int32_t vendorCode = 0;
                const Error err = mapError(msg.data.error, &vendorCode);
                mCb->onError(err, vendorCode);
            }
            break;
        }

        case FINGERPRINT_ACQUIRED: {
            int32_t vendorCode = 0;
            const AcquiredInfo info = mapAcquiredInfo(msg.data.acquired.acquired_info, &vendorCode);
            // Drop OPlus Goodix internal auth-ready vendor signal (1003 -> VENDOR, 3)
            // matching legacy HIDL behavior so AOSP does not log or warn on screen wake.
            if (info == AcquiredInfo::VENDOR && vendorCode == kOplusGoodixReadyVendorCode) {
                return;
            }
            if (info != AcquiredInfo::UNKNOWN) {
                mCb->onAcquired(info, vendorCode);
            }
            break;
        }

        case FINGERPRINT_TEMPLATE_ENROLLING: {
            const int32_t fid = static_cast<int32_t>(msg.data.enroll.finger.fid);
            const int32_t remaining = static_cast<int32_t>(msg.data.enroll.samples_remaining);
            if (remaining == 0) {
                mHal->setDimlayerHbm(false);
                mHal->setFpPress(false);
                std::lock_guard<std::mutex> lock(mStateMutex);
                if (mActiveOp == ActiveOp::Enroll) {
                    completeActiveOpLocked(mOpSeq);
                }
            }
            mCb->onEnrollmentProgress(fid, remaining);
            break;
        }

        case FINGERPRINT_AUTHENTICATED: {
            const int32_t fid = static_cast<int32_t>(msg.data.authenticated.finger.fid);
            mHal->setFpPress(false);
            if (fid != 0) {
                mHal->setDimlayerHbm(false);
                {
                    std::lock_guard<std::mutex> lock(mStateMutex);
                    if (mActiveOp == ActiveOp::Authenticate) {
                        completeActiveOpLocked(mOpSeq);
                    }
                }
                mCb->onAuthenticationSucceeded(fid, toAidlHat(msg.data.authenticated.hat));
            } else {
                mCb->onAuthenticationFailed();
            }
            break;
        }

        case FINGERPRINT_TEMPLATE_ENUMERATING: {
            const int32_t fid = static_cast<int32_t>(msg.data.enumerated.finger.fid);
            const uint32_t remaining = msg.data.enumerated.remaining_templates;
            std::vector<int32_t> finishedIds;
            bool done = false;
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                if (fid != 0) {
                    mEnumeratedIds.push_back(fid);
                }
                if (remaining == 0) {
                    mEnumerating = false;
                    done = true;
                    finishedIds.swap(mEnumeratedIds);
                }
            }
            if (done) {
                mCb->onEnrollmentsEnumerated(finishedIds);
            }
            break;
        }

        case kOplusFingerprintMsgEnumerated: {
            const auto* oplusEnum =
                    reinterpret_cast<const oplus_fingerprint_enumerated_msg_t*>(&msg);
            const uint32_t count = std::min<uint32_t>(
                    oplusEnum->total_count,
                    static_cast<uint32_t>(std::size(oplusEnum->fingers)));
            std::vector<int32_t> finishedIds;
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                mEnumeratedIds.clear();
                for (uint32_t i = 0; i < count; ++i) {
                    const int32_t fid = static_cast<int32_t>(oplusEnum->fingers[i].fid);
                    if (fid != 0) {
                        mEnumeratedIds.push_back(fid);
                    }
                }
                mEnumerating = false;
                finishedIds.swap(mEnumeratedIds);
            }
            mCb->onEnrollmentsEnumerated(finishedIds);
            break;
        }

        case FINGERPRINT_TEMPLATE_REMOVED: {
            const int32_t fid = static_cast<int32_t>(msg.data.removed.finger.fid);
            const uint32_t remaining = msg.data.removed.remaining_templates;
            bool stepDone = false;
            bool allDone = false;
            std::vector<int32_t> finishedRemoved;
            {
                std::lock_guard<std::mutex> lock(mStateMutex);
                if (fid != 0) {
                    mRemovedIds.push_back(fid);
                }
                if (remaining == 0) {
                    if (mRemoveQueue.empty()) {
                        mRemoving = false;
                        allDone = true;
                        finishedRemoved.swap(mRemovedIds);
                    } else {
                        stepDone = true;
                    }
                }
            }
            if (allDone) {
                mCb->onEnrollmentsRemoved(finishedRemoved);
            } else if (stepDone) {
                dispatchNextRemove();
            }
            break;
        }

        default:
            break;
    }
}

void Session::cancelOperation(uint64_t opSeq) {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mClosed || mActiveOp == ActiveOp::None || mOpSeq != opSeq || mCancelRequested) {
            return;
        }
        mCancelRequested = true;
    }

    const int rc = mHal->cancel();
    if (rc != 0) {
        bool emitCanceled = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            emitCanceled = completeActiveOpLocked(opSeq);
        }
        if (emitCanceled && mCb != nullptr) {
            mCb->onError(Error::CANCELED, 0);
        }
        return;
    }

    // Legacy Goodix HAL may occasionally skip FINGERPRINT_ERROR_CANCELED if idle;
    // release BiometricScheduler cleanly after a short grace period without duplicating onError.
    std::weak_ptr<Session> self = this->ref<Session>();
    std::thread([self, opSeq]() {
        auto session = self.lock();
        if (!session) {
            return;
        }
        bool emitFallback = false;
        {
            std::unique_lock<std::mutex> lock(session->mStateMutex);
            session->mCancelCv.wait_for(lock, kCancelFallbackTimeout, [&]() {
                return session->mClosed || session->mActiveOp == ActiveOp::None ||
                       session->mOpSeq != opSeq;
            });
            if (!session->mClosed && session->mActiveOp != ActiveOp::None &&
                session->mOpSeq == opSeq) {
                emitFallback = session->completeActiveOpLocked(opSeq);
            }
        }
        if (emitFallback && session->mCb != nullptr) {
            session->mCb->onError(Error::CANCELED, 0);
        }
    }).detach();
}

ndk::ScopedAStatus Session::generateChallenge() {
    const int64_t challenge = static_cast<int64_t>(mHal->preEnroll());
    if (mCb != nullptr) {
        mCb->onChallengeGenerated(challenge);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::revokeChallenge(int64_t challenge) {
    mHal->postEnroll();
    if (mCb != nullptr) {
        mCb->onChallengeRevoked(challenge);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::enroll(
        const ::aidl::android::hardware::keymaster::HardwareAuthToken& hat,
        std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>* out) {
    uint64_t seq = 0;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mActiveOp = ActiveOp::Enroll;
        mCancelRequested = false;
        seq = ++mOpSeq;
    }

    if (out != nullptr) {
        *out = ndk::SharedRefBase::make<CancellationSignal>(this->ref<Session>(), seq);
    }

    const hw_auth_token_t legacyHat = toLegacyHat(hat);
    const int rc = mHal->enroll(legacyHat, static_cast<uint32_t>(mUserId), 60);
    if (rc != 0) {
        bool emitErr = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            emitErr = completeActiveOpLocked(seq);
        }
        if (emitErr && mCb != nullptr) {
            mCb->onError(Error::UNABLE_TO_PROCESS, 0);
        }
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::authenticate(
        int64_t operationId,
        std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>* out) {
    uint64_t seq = 0;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mActiveOp = ActiveOp::Authenticate;
        mCancelRequested = false;
        seq = ++mOpSeq;
    }

    if (out != nullptr) {
        *out = ndk::SharedRefBase::make<CancellationSignal>(this->ref<Session>(), seq);
    }

    const int rc = mHal->authenticate(static_cast<uint64_t>(operationId),
                                      static_cast<uint32_t>(mUserId));
    if (rc != 0) {
        bool emitErr = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            emitErr = completeActiveOpLocked(seq);
        }
        if (emitErr && mCb != nullptr) {
            mCb->onError(Error::HW_UNAVAILABLE, 0);
        }
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::detectInteraction(
        std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>* out) {
    uint64_t seq = 0;
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        seq = mOpSeq;
    }
    if (out != nullptr) {
        *out = ndk::SharedRefBase::make<CancellationSignal>(this->ref<Session>(), seq);
    }
    if (mCb != nullptr) {
        mCb->onError(Error::UNABLE_TO_PROCESS, 0);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::enumerateEnrollments() {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mEnumerating = true;
        mEnumeratedIds.clear();
    }
    const int rc = mHal->enumerate();
    if (rc != 0) {
        bool needFallback = false;
        {
            std::lock_guard<std::mutex> lock(mStateMutex);
            if (mEnumerating) {
                mEnumerating = false;
                mEnumeratedIds.clear();
                needFallback = true;
            }
        }
        if (needFallback && mCb != nullptr) {
            mCb->onEnrollmentsEnumerated({});
        }
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::removeEnrollments(const std::vector<int32_t>& enrollmentIds) {
    if (enrollmentIds.empty()) {
        if (mCb != nullptr) {
            mCb->onEnrollmentsRemoved({});
        }
        return ndk::ScopedAStatus::ok();
    }

    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mRemoving = true;
        mRemovedIds.clear();
        mRemoveQueue.assign(enrollmentIds.begin(), enrollmentIds.end());
    }
    dispatchNextRemove();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::getAuthenticatorId() {
    const int64_t authId = static_cast<int64_t>(mHal->getAuthenticatorId());
    if (mCb != nullptr) {
        mCb->onAuthenticatorIdRetrieved(authId);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::invalidateAuthenticatorId() {
    const int64_t authId = static_cast<int64_t>(mHal->getAuthenticatorId());
    if (mCb != nullptr) {
        mCb->onAuthenticatorIdInvalidated(authId);
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::resetLockout(
        const ::aidl::android::hardware::keymaster::HardwareAuthToken& /*hat*/) {
    if (mCb != nullptr) {
        mCb->onLockoutCleared();
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::close() {
    mHal->setDimlayerHbm(false);
    mHal->setFpPress(false);
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        mClosed = true;
        mActiveOp = ActiveOp::None;
        mCancelCv.notify_all();
    }
    mHal->clearListener(this);
    if (mCb != nullptr) {
        mCb->onSessionClosed();
    }
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::onPointerDown(int32_t /*pointerId*/, int32_t /*x*/, int32_t /*y*/,
                                          float /*minor*/, float /*major*/) {
    {
        std::lock_guard<std::mutex> lock(mStateMutex);
        if (mClosed || mIgnoreTouches) {
            return ndk::ScopedAStatus::ok();
        }
    }
    mHal->setDimlayerHbm(true);
    mHal->setFpPress(true);
    mHal->touchDown();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::onPointerUp(int32_t /*pointerId*/) {
    mHal->setDimlayerHbm(false);
    mHal->setFpPress(false);
    mHal->touchUp();
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::onUiReady() {
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::authenticateWithContext(
        int64_t operationId,
        const ::aidl::android::hardware::biometrics::common::OperationContext& /*context*/,
        std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>* out) {
    return authenticate(operationId, out);
}

ndk::ScopedAStatus Session::enrollWithContext(
        const ::aidl::android::hardware::keymaster::HardwareAuthToken& hat,
        const ::aidl::android::hardware::biometrics::common::OperationContext& /*context*/,
        std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>* out) {
    return enroll(hat, out);
}

ndk::ScopedAStatus Session::detectInteractionWithContext(
        const ::aidl::android::hardware::biometrics::common::OperationContext& /*context*/,
        std::shared_ptr<::aidl::android::hardware::biometrics::common::ICancellationSignal>* out) {
    return detectInteraction(out);
}

ndk::ScopedAStatus Session::onPointerDownWithContext(const PointerContext& context) {
    return onPointerDown(context.pointerId, static_cast<int32_t>(context.x),
                         static_cast<int32_t>(context.y), context.minor, context.major);
}

ndk::ScopedAStatus Session::onPointerUpWithContext(const PointerContext& context) {
    return onPointerUp(context.pointerId);
}

ndk::ScopedAStatus Session::onContextChanged(
        const ::aidl::android::hardware::biometrics::common::OperationContext& /*context*/) {
    return ndk::ScopedAStatus::ok();
}

ndk::ScopedAStatus Session::onPointerCancelWithContext(const PointerContext& context) {
    return onPointerUp(context.pointerId);
}

ndk::ScopedAStatus Session::setIgnoreDisplayTouches(bool shouldIgnore) {
    std::lock_guard<std::mutex> lock(mStateMutex);
    mIgnoreTouches = shouldIgnore;
    return ndk::ScopedAStatus::ok();
}

}  // namespace aidl::android::hardware::biometrics::fingerprint
