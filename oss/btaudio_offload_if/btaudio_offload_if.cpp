/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define LOG_TAG "btaudio_offload_aidl"

#include <BluetoothAudioSessionControl.h>
#include <aidl/android/hardware/bluetooth/audio/AacConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/AacObjectType.h>
#include <aidl/android/hardware/bluetooth/audio/AptxAdaptiveChannelMode.h>
#include <aidl/android/hardware/bluetooth/audio/AptxAdaptiveConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/AptxConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/AudioConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/BluetoothAudioStatus.h>
#include <aidl/android/hardware/bluetooth/audio/ChannelMode.h>
#include <aidl/android/hardware/bluetooth/audio/CodecConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/CodecType.h>
#include <aidl/android/hardware/bluetooth/audio/LdacChannelMode.h>
#include <aidl/android/hardware/bluetooth/audio/LdacConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/LdacQualityIndex.h>
#include <aidl/android/hardware/bluetooth/audio/PresentationPosition.h>
#include <aidl/android/hardware/bluetooth/audio/SbcAllocMethod.h>
#include <aidl/android/hardware/bluetooth/audio/SbcChannelMode.h>
#include <aidl/android/hardware/bluetooth/audio/SbcConfiguration.h>
#include <aidl/android/hardware/bluetooth/audio/SessionType.h>
#include <cutils/properties.h>
#include <log/log.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <mutex>

namespace {

using ::aidl::android::hardware::bluetooth::audio::AacConfiguration;
using ::aidl::android::hardware::bluetooth::audio::AptxAdaptiveChannelMode;
using ::aidl::android::hardware::bluetooth::audio::AptxAdaptiveConfiguration;
using ::aidl::android::hardware::bluetooth::audio::AptxConfiguration;
using ::aidl::android::hardware::bluetooth::audio::AudioConfiguration;
using ::aidl::android::hardware::bluetooth::audio::BluetoothAudioSessionControl;
using ::aidl::android::hardware::bluetooth::audio::BluetoothAudioStatus;
using ::aidl::android::hardware::bluetooth::audio::ChannelMode;
using ::aidl::android::hardware::bluetooth::audio::CodecConfiguration;
using ::aidl::android::hardware::bluetooth::audio::CodecType;
using ::aidl::android::hardware::bluetooth::audio::kObserversCookieUndefined;
using ::aidl::android::hardware::bluetooth::audio::LdacChannelMode;
using ::aidl::android::hardware::bluetooth::audio::LdacConfiguration;
using ::aidl::android::hardware::bluetooth::audio::LdacQualityIndex;
using ::aidl::android::hardware::bluetooth::audio::PortStatusCallbacks;
using ::aidl::android::hardware::bluetooth::audio::PresentationPosition;
using ::aidl::android::hardware::bluetooth::audio::SbcAllocMethod;
using ::aidl::android::hardware::bluetooth::audio::SbcChannelMode;
using ::aidl::android::hardware::bluetooth::audio::SbcConfiguration;
using ::aidl::android::hardware::bluetooth::audio::SessionType;

constexpr SessionType kSessionType = SessionType::A2DP_HARDWARE_OFFLOAD_ENCODING_DATAPATH;
constexpr auto kCtrlWaitTimeout = std::chrono::milliseconds(2500);
constexpr int kMaxAbrLevels = 5;
constexpr uint16_t kDefaultLdacMtu = 679;
constexpr uint32_t kDefaultAacMtu = 1005;
constexpr uint32_t kDefaultSbcBitrate = 328000;

// C ABI mirror of hardware/qcom-caf/sm8350/audio/hal/audio_extn/a2dp.c
using codec_t = uint32_t;
constexpr codec_t kCodecInvalid = 0xFFFFFFFFu;
constexpr codec_t kCodecAac = 0x04000000u;
constexpr codec_t kCodecSbc = 0x1F000000u;
constexpr codec_t kCodecAptx = 0x20000000u;
constexpr codec_t kCodecAptxHd = 0x21000000u;
constexpr codec_t kCodecLdac = 0x23000000u;
constexpr codec_t kCodecAptxAd = 620756992u;  // 0x25000000 (ENC_CODEC_TYPE_APTX_ADAPTIVE)

struct aac_frame_size_control_t {
  uint32_t ctl_type;
  uint32_t ctl_value;
};

struct bit_rate_level_map_t {
  uint32_t link_quality_level;
  uint32_t bitrate;
};

struct quality_level_to_bitrate_info {
  uint32_t num_levels;
  bit_rate_level_map_t bit_rate_level_map[kMaxAbrLevels];
};

struct audio_sbc_encoder_config {
  uint32_t subband;
  uint32_t blk_len;
  uint16_t sampling_rate;
  uint8_t channels;
  uint8_t alloc;
  uint8_t min_bitpool;
  uint8_t max_bitpool;
  uint32_t bitrate;
  uint32_t bits_per_sample;
};

struct audio_aptx_default_config {
  uint16_t sampling_rate;
  uint8_t channels;
  uint32_t bitrate;
  uint32_t bits_per_sample;
};

struct audio_aptx_ad_config {
  uint32_t sampling_rate;
  uint32_t mtu;
  int32_t channel_mode;
  uint32_t min_sink_modeA;
  uint32_t max_sink_modeA;
  uint32_t min_sink_modeB;
  uint32_t max_sink_modeB;
  uint32_t min_sink_modeC;
  uint32_t max_sink_modeC;
  uint32_t encoder_mode;
  uint8_t TTP_modeA_low;
  uint8_t TTP_modeA_high;
  uint8_t TTP_modeB_low;
  uint8_t TTP_modeB_high;
  uint8_t TTP_TWS_low;
  uint8_t TTP_TWS_high;
  uint32_t bits_per_sample;
  uint32_t input_mode;
  uint32_t fade_duration;
  uint8_t sink_cap[11];
};

struct audio_aac_encoder_config {
  uint32_t enc_mode;
  uint16_t format_flag;
  uint16_t channels;
  uint32_t sampling_rate;
  uint32_t bitrate;
  uint32_t bits_per_sample;
};

struct audio_aac_encoder_config_v3 {
  audio_aac_encoder_config audio_aac_enc_cfg;
  aac_frame_size_control_t frame_ctl;
  uint8_t size_control_struct;
  aac_frame_size_control_t* frame_ptr_ctl;
};

struct audio_ldac_encoder_config {
  uint32_t sampling_rate;
  uint32_t bit_rate;
  uint16_t channel_mode;
  uint16_t mtu;
  uint32_t bits_per_sample;
  bool is_abr_enabled;
  quality_level_to_bitrate_info level_to_bitrate_map;
};

enum class StreamState { STANDBY, STARTING, STARTED, SUSPENDING };

struct OffloadState {
  std::mutex lock;
  std::mutex reg_lock;
  std::condition_variable cv;
  uint16_t cookie = kObserversCookieUndefined;
  StreamState state = StreamState::STANDBY;
  bool ack_pending = false;
  BluetoothAudioStatus ack_status = BluetoothAudioStatus::UNKNOWN;
  uint64_t ctrl_seq = 0;

  audio_sbc_encoder_config sbc_cfg{};
  audio_aac_encoder_config_v3 aac_cfg{};
  aac_frame_size_control_t aac_vbr_ctl{};
  audio_aptx_default_config aptx_cfg{};
  audio_aptx_ad_config aptx_ad_cfg{};
  audio_ldac_encoder_config ldac_cfg{};
};

OffloadState g_state;

uint32_t sanitizeBitrate(int32_t bitrate, uint32_t fallback) {
  return (bitrate > 0 && static_cast<uint32_t>(bitrate) < 0x01000000u)
             ? static_cast<uint32_t>(bitrate)
             : fallback;
}

uint16_t clampMtu(int32_t peer_mtu, uint16_t max_mtu) {
  if (peer_mtu <= 0 || peer_mtu > max_mtu) return max_mtu;
  return static_cast<uint16_t>(peer_mtu);
}

uint16_t ensureRegistered() {
  {
    std::lock_guard<std::mutex> guard(g_state.lock);
    if (g_state.cookie != kObserversCookieUndefined) return g_state.cookie;
  }

  std::lock_guard<std::mutex> reg_guard(g_state.reg_lock);
  {
    std::lock_guard<std::mutex> guard(g_state.lock);
    if (g_state.cookie != kObserversCookieUndefined) return g_state.cookie;
  }

  PortStatusCallbacks cbacks = {
      .control_result_cb_ =
          [](uint16_t cookie, bool start_resp, BluetoothAudioStatus status) {
            std::lock_guard<std::mutex> guard(g_state.lock);
            if (cookie != g_state.cookie) return;
            g_state.ack_status = status;
            g_state.ack_pending = false;
            if (start_resp) {
              g_state.state = (status == BluetoothAudioStatus::SUCCESS)
                                  ? StreamState::STARTED
                                  : StreamState::STANDBY;
            } else {
              g_state.state = StreamState::STANDBY;
            }
            g_state.cv.notify_all();
          },
      .session_changed_cb_ =
          [](uint16_t cookie) {
            // Query AIDL session outside g_state.lock to avoid AB-BA / re-entrant deadlocks.
            const bool ready = BluetoothAudioSessionControl::IsSessionReady(kSessionType);
            std::lock_guard<std::mutex> guard(g_state.lock);
            if (cookie != g_state.cookie) return;
            g_state.state = StreamState::STANDBY;
            if (!ready) {
              g_state.ack_pending = false;
              g_state.ack_status = BluetoothAudioStatus::FAILURE;
            }
            g_state.cv.notify_all();
          },
      .audio_configuration_changed_cb_ =
          [](uint16_t cookie) {
            std::lock_guard<std::mutex> guard(g_state.lock);
            if (cookie != g_state.cookie) return;
            g_state.state = StreamState::STANDBY;
            g_state.cv.notify_all();
          },
      .low_latency_mode_allowed_cb_ = [](uint16_t /*cookie*/, bool /*allowed*/) {},
  };
  const uint16_t cookie =
      BluetoothAudioSessionControl::RegisterControlResultCback(kSessionType, cbacks);
  std::lock_guard<std::mutex> guard(g_state.lock);
  g_state.cookie = cookie;
  return g_state.cookie;
}

bool waitForAckLocked(std::unique_lock<std::mutex>& lk, uint64_t seq) {
  bool done = g_state.cv.wait_for(lk, kCtrlWaitTimeout, [&] {
    return !g_state.ack_pending || g_state.ctrl_seq != seq;
  });
  return done && g_state.ctrl_seq == seq && g_state.ack_status == BluetoothAudioStatus::SUCCESS;
}

void* fillSbcConfig(const CodecConfiguration& cfg, codec_t* codec_type) {
  const auto& sbc = cfg.config.get<CodecConfiguration::CodecSpecific::sbcConfig>();
  auto& out = g_state.sbc_cfg;
  out = {};
  out.sampling_rate = static_cast<uint16_t>(sbc.sampleRateHz);
  out.subband = static_cast<uint32_t>(sbc.numSubbands);
  out.blk_len = static_cast<uint32_t>(sbc.blockLength);
  out.min_bitpool = static_cast<uint8_t>(sbc.minBitpool);
  out.max_bitpool = static_cast<uint8_t>(sbc.maxBitpool);
  out.bits_per_sample = static_cast<uint32_t>(sbc.bitsPerSample);
  out.bitrate = sanitizeBitrate(cfg.encodedAudioBitrate, kDefaultSbcBitrate);
  // a2dp.c maps 0 -> SNR, non-zero -> LOUDNESS
  out.alloc = (sbc.allocMethod == SbcAllocMethod::ALLOC_MD_L) ? 1 : 0;

  switch (sbc.channelMode) {
    case SbcChannelMode::MONO:
      out.channels = 0;
      break;
    case SbcChannelMode::DUAL:
      out.channels = 1;
      break;
    case SbcChannelMode::STEREO:
      out.channels = 2;
      break;
    case SbcChannelMode::JOINT_STEREO:
    default:
      out.channels = 3;
      break;
  }

  *codec_type = kCodecSbc;
  return &out;
}

void* fillAacConfig(const CodecConfiguration& cfg, codec_t* codec_type) {
  const auto& aac = cfg.config.get<CodecConfiguration::CodecSpecific::aacConfig>();
  auto& out = g_state.aac_cfg;
  out = {};
  out.audio_aac_enc_cfg.enc_mode = 0;     // MEDIA_FMT_AAC_AOT_LC
  out.audio_aac_enc_cfg.format_flag = 4;  // ADTS
  out.audio_aac_enc_cfg.channels = (aac.channelMode == ChannelMode::MONO) ? 1 : 2;
  out.audio_aac_enc_cfg.sampling_rate = static_cast<uint32_t>(aac.sampleRateHz);
  out.audio_aac_enc_cfg.bitrate = sanitizeBitrate(cfg.encodedAudioBitrate, 0);
  out.audio_aac_enc_cfg.bits_per_sample = static_cast<uint32_t>(aac.bitsPerSample);
  out.frame_ctl.ctl_type = 0;  // MTU_SIZE
  out.frame_ctl.ctl_value = clampMtu(cfg.peerMtu, kDefaultAacMtu);
  out.size_control_struct = 1;
  g_state.aac_vbr_ctl = {.ctl_type = 2 /*BIT_RATE_MODE*/,
                         .ctl_value = aac.variableBitRateEnabled ? 1u : 0u};
  out.frame_ptr_ctl = &g_state.aac_vbr_ctl;

  *codec_type = kCodecAac;
  return &out;
}

void* fillAptxConfig(const CodecConfiguration& cfg, codec_t* codec_type) {
  const auto& aptx = cfg.config.get<CodecConfiguration::CodecSpecific::aptxConfig>();
  auto& out = g_state.aptx_cfg;
  out = {};
  out.sampling_rate = static_cast<uint16_t>(aptx.sampleRateHz);
  out.channels = (aptx.channelMode == ChannelMode::MONO) ? 1 : 2;
  out.bitrate = sanitizeBitrate(cfg.encodedAudioBitrate, 0);
  out.bits_per_sample = static_cast<uint32_t>(aptx.bitsPerSample);

  *codec_type = (cfg.codecType == CodecType::APTX_HD) ? kCodecAptxHd : kCodecAptx;
  return &out;
}

void* fillLdacConfig(const CodecConfiguration& cfg, codec_t* codec_type) {
  const auto& ldac = cfg.config.get<CodecConfiguration::CodecSpecific::ldacConfig>();
  auto& out = g_state.ldac_cfg;
  out = {};
  out.sampling_rate = static_cast<uint32_t>(ldac.sampleRateHz);
  out.bit_rate = sanitizeBitrate(cfg.encodedAudioBitrate, 0);
  out.mtu = clampMtu(cfg.peerMtu, kDefaultLdacMtu);
  out.bits_per_sample = static_cast<uint32_t>(ldac.bitsPerSample);
  out.is_abr_enabled = (ldac.qualityIndex == LdacQualityIndex::ABR);

  switch (ldac.channelMode) {
    case LdacChannelMode::MONO:
      out.channel_mode = 4;
      break;
    case LdacChannelMode::DUAL:
      out.channel_mode = 2;
      break;
    case LdacChannelMode::STEREO:
    default:
      out.channel_mode = 1;
      break;
  }

  // Match QTI V2_1::ldac_codec_parser ABR bitrate ladder
  const bool is_44k_base = (ldac.sampleRateHz == 44100 || ldac.sampleRateHz == 88200);
  static constexpr uint32_t kLut44k[kMaxAbrLevels] = {303000, 363000, 452000, 606000, 909000};
  static constexpr uint32_t kLut48k[kMaxAbrLevels] = {330000, 396000, 492000, 660000, 990000};
  const uint32_t* lut = is_44k_base ? kLut44k : kLut48k;
  out.level_to_bitrate_map.num_levels = kMaxAbrLevels;
  for (int i = 0; i < kMaxAbrLevels; ++i) {
    out.level_to_bitrate_map.bit_rate_level_map[i] = {
        .link_quality_level = static_cast<uint32_t>(kMaxAbrLevels - i),
        .bitrate = lut[kMaxAbrLevels - 1 - i],
    };
  }
  if (out.is_abr_enabled) {
    out.bit_rate = lut[kMaxAbrLevels - 1];
  }

  *codec_type = kCodecLdac;
  return &out;
}

void* fillAptxAdaptiveConfig(const CodecConfiguration& cfg, codec_t* codec_type) {
  const auto& ad = cfg.config.get<CodecConfiguration::CodecSpecific::aptxAdaptiveConfig>();
  auto& out = g_state.aptx_ad_cfg;
  out = {};

  switch (ad.sampleRateHz) {
    case 44100:
      out.sampling_rate = 2;  // APTX_AD_44_1
      break;
    case 96000:
      out.sampling_rate = 3;  // APTX_AD_96
      break;
    case 48000:
    default:
      out.sampling_rate = 1;  // APTX_AD_48
      break;
  }

  out.mtu = static_cast<uint32_t>(std::max(0, cfg.peerMtu));
  out.channel_mode = static_cast<int32_t>(ad.channelMode);
  if (ad.channelMode == AptxAdaptiveChannelMode::UNKNOWN) {
    out.channel_mode = 0;  // APTX_AD_CHANNEL_JOINT_STEREO
  }
  out.encoder_mode = static_cast<uint32_t>(ad.aptxMode);
  out.bits_per_sample = static_cast<uint32_t>(ad.bitsPerSample);
  out.input_mode = static_cast<uint32_t>(ad.inputMode);
  out.fade_duration = static_cast<uint32_t>(ad.inputFadeDurationMs);

  const uint8_t min_ll = static_cast<uint8_t>(ad.sinkBufferingMs.minLowLatency);
  const uint8_t max_ll = static_cast<uint8_t>(ad.sinkBufferingMs.maxLowLatency);
  const uint8_t min_hq = static_cast<uint8_t>(ad.sinkBufferingMs.minHighQuality);
  const uint8_t max_hq = static_cast<uint8_t>(ad.sinkBufferingMs.maxHighQuality);
  const uint8_t min_tws = static_cast<uint8_t>(ad.sinkBufferingMs.minTws);
  const uint8_t max_tws = static_cast<uint8_t>(ad.sinkBufferingMs.maxTws);

  const bool r2_1 = property_get_bool("persist.vendor.qcom.bluetooth.aptxadaptiver2_1_support", false);
  out.min_sink_modeA = min_ll;
  out.max_sink_modeA = r2_1 ? (static_cast<uint32_t>(max_ll) << 1) : max_ll;
  out.min_sink_modeB = min_hq;
  out.max_sink_modeB = r2_1 ? (static_cast<uint32_t>(max_hq) << 1) : max_hq;
  out.min_sink_modeC = min_tws;
  out.max_sink_modeC = r2_1 ? (static_cast<uint32_t>(max_tws) << 1) : max_tws;

  out.TTP_modeA_low = static_cast<uint8_t>(ad.ttp.lowLowLatency);
  out.TTP_modeA_high = static_cast<uint8_t>(ad.ttp.highLowLatency);
  out.TTP_modeB_low = static_cast<uint8_t>(ad.ttp.lowHighQuality);
  out.TTP_modeB_high = static_cast<uint8_t>(ad.ttp.highHighQuality);
  out.TTP_TWS_low = static_cast<uint8_t>(ad.ttp.lowTws);
  out.TTP_TWS_high = static_cast<uint8_t>(ad.ttp.highTws);

  const size_t n = std::min(ad.aptxAdaptiveConfigStream.size(), sizeof(out.sink_cap));
  if (n > 0) {
    std::memcpy(out.sink_cap, ad.aptxAdaptiveConfigStream.data(), n);
  }
  if (r2_1) {
    out.max_sink_modeC |= (static_cast<uint32_t>(out.sink_cap[0]) << 8) | out.sink_cap[1];
  }

  *codec_type = kCodecAptxAd;
  return &out;
}

}  // namespace

extern "C" {

void bt_audio_pre_init(void) {
  ALOGD("%s: using AIDL BluetoothAudio session", __func__);
}

int audio_stream_open(void) {
  const uint16_t cookie = ensureRegistered();
  if (cookie == kObserversCookieUndefined) {
    ALOGE("%s: failed to register AIDL observer", __func__);
    return -1;
  }
  std::lock_guard<std::mutex> guard(g_state.lock);
  g_state.state = StreamState::STANDBY;
  return 0;
}

int audio_stream_close(void) {
  std::lock_guard<std::mutex> reg_guard(g_state.reg_lock);
  uint16_t cookie = kObserversCookieUndefined;
  {
    std::lock_guard<std::mutex> guard(g_state.lock);
    cookie = g_state.cookie;
    g_state.cookie = kObserversCookieUndefined;
    g_state.state = StreamState::STANDBY;
    g_state.ack_pending = false;
    ++g_state.ctrl_seq;
    g_state.cv.notify_all();
  }
  if (cookie != kObserversCookieUndefined) {
    BluetoothAudioSessionControl::UnregisterControlResultCback(kSessionType, cookie);
  }
  return 1;
}

int audio_stream_start(void) {
  ensureRegistered();
  if (!BluetoothAudioSessionControl::IsSessionReady(kSessionType)) {
    ALOGW("%s: AIDL offload session not ready", __func__);
    return -1;
  }
  uint64_t seq = 0;
  {
    std::lock_guard<std::mutex> guard(g_state.lock);
    if (g_state.state == StreamState::STARTED) {
      return 0;
    }
    g_state.state = StreamState::STARTING;
    g_state.ack_pending = true;
    g_state.ack_status = BluetoothAudioStatus::UNKNOWN;
    seq = ++g_state.ctrl_seq;
  }

  // Unlock g_state.lock before synchronous AIDL IPC so re-entrant callbacks cannot deadlock.
  if (!BluetoothAudioSessionControl::StartStream(kSessionType, false)) {
    std::lock_guard<std::mutex> guard(g_state.lock);
    if (g_state.ctrl_seq == seq) {
      g_state.ack_pending = false;
      g_state.state = StreamState::STANDBY;
      g_state.cv.notify_all();
    }
    return -1;
  }
  std::unique_lock<std::mutex> lk(g_state.lock);
  return waitForAckLocked(lk, seq) ? 0 : -1;
}

int audio_start_stream(void) {
  return audio_stream_start();
}

int audio_stream_stop(void) {
  {
    std::lock_guard<std::mutex> guard(g_state.lock);
    ++g_state.ctrl_seq;
    g_state.state = StreamState::STANDBY;
    g_state.ack_pending = false;
    g_state.cv.notify_all();
  }
  BluetoothAudioSessionControl::StopStream(kSessionType);
  std::lock_guard<std::mutex> guard(g_state.lock);
  g_state.state = StreamState::STANDBY;
  g_state.ack_pending = false;
  g_state.cv.notify_all();
  return 0;
}

int audio_stop_stream(void) {
  return audio_stream_stop();
}

int audio_stream_suspend(void) {
  if (!BluetoothAudioSessionControl::IsSessionReady(kSessionType)) {
    std::lock_guard<std::mutex> guard(g_state.lock);
    ++g_state.ctrl_seq;
    g_state.state = StreamState::STANDBY;
    g_state.ack_pending = false;
    g_state.cv.notify_all();
    return 0;
  }
  uint64_t seq = 0;
  {
    std::lock_guard<std::mutex> guard(g_state.lock);
    g_state.state = StreamState::SUSPENDING;
    g_state.ack_pending = true;
    g_state.ack_status = BluetoothAudioStatus::UNKNOWN;
    seq = ++g_state.ctrl_seq;
  }

  if (!BluetoothAudioSessionControl::SuspendStream(kSessionType)) {
    std::lock_guard<std::mutex> guard(g_state.lock);
    if (g_state.ctrl_seq == seq) {
      g_state.ack_pending = false;
      g_state.state = StreamState::STANDBY;
      g_state.cv.notify_all();
    }
    return -1;
  }
  std::unique_lock<std::mutex> lk(g_state.lock);
  return waitForAckLocked(lk, seq) ? 0 : -1;
}

int audio_suspend_stream(void) {
  return audio_stream_suspend();
}

void audio_handoff_triggered(void) {
  std::lock_guard<std::mutex> guard(g_state.lock);
  g_state.state = StreamState::STANDBY;
}

void clear_a2dpsuspend_flag(void) {
  std::lock_guard<std::mutex> guard(g_state.lock);
  if (g_state.state == StreamState::SUSPENDING) {
    g_state.state = StreamState::STANDBY;
  }
}

void clear_a2dp_suspend_flag(void) {
  clear_a2dpsuspend_flag();
}

void* audio_get_codec_config(uint8_t* multicast_status, uint8_t* num_dev, codec_t* codec_type) {
  if (multicast_status) *multicast_status = 0;
  if (num_dev) *num_dev = 1;
  if (codec_type) *codec_type = kCodecInvalid;
  if (!codec_type) return nullptr;

  if (!BluetoothAudioSessionControl::IsSessionReady(kSessionType)) {
    return nullptr;
  }

  const AudioConfiguration audio_cfg = BluetoothAudioSessionControl::GetAudioConfig(kSessionType);
  if (audio_cfg.getTag() != AudioConfiguration::a2dpConfig) {
    return nullptr;
  }

  const CodecConfiguration& cfg = audio_cfg.get<AudioConfiguration::a2dpConfig>();
  std::lock_guard<std::mutex> guard(g_state.lock);
  switch (cfg.codecType) {
    case CodecType::SBC:
      return fillSbcConfig(cfg, codec_type);
    case CodecType::AAC:
      return fillAacConfig(cfg, codec_type);
    case CodecType::APTX:
    case CodecType::APTX_HD:
      return fillAptxConfig(cfg, codec_type);
    case CodecType::LDAC:
      return fillLdacConfig(cfg, codec_type);
    case CodecType::APTX_ADAPTIVE:
      return fillAptxAdaptiveConfig(cfg, codec_type);
    default:
      ALOGW("%s: unsupported AIDL CodecType=%d", __func__, static_cast<int>(cfg.codecType));
      return nullptr;
  }
}

int audio_check_a2dp_ready(void) {
  return BluetoothAudioSessionControl::IsSessionReady(kSessionType) ? 1 : 0;
}

uint16_t audio_get_a2dp_sink_latency(void) {
  PresentationPosition pos{};
  if (!BluetoothAudioSessionControl::GetPresentationPosition(kSessionType, pos)) {
    return 0;
  }
  return static_cast<uint16_t>(std::max<int64_t>(0, pos.remoteDeviceAudioDelayNanos / 1000000));
}

uint16_t audio_sink_get_a2dp_latency(void) {
  return audio_get_a2dp_sink_latency();
}

int audio_is_scrambling_enabled(void) {
  if (BluetoothAudioSessionControl::IsSessionReady(kSessionType)) {
    const AudioConfiguration audio_cfg = BluetoothAudioSessionControl::GetAudioConfig(kSessionType);
    if (audio_cfg.getTag() == AudioConfiguration::a2dpConfig &&
        audio_cfg.get<AudioConfiguration::a2dpConfig>().codecType == CodecType::APTX_ADAPTIVE) {
      return 0;
    }
  }
  return property_get_bool("persist.vendor.qcom.bluetooth.scram.enabled", false) ? 1 : 0;
}

bool isTwsMonomodeEnable(void) {
  return false;
}

}  // extern "C"
