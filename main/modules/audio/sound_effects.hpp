#pragma once

#include <cstddef>
#include <cstdint>

#include "modules/alarm/alarm_scheduler.hpp"

namespace t_lucky {

// 枚举顺序同时表示排队优先级。
enum class SoundEffect : uint8_t { Click, WoodFish, Complete };

constexpr uint32_t tEffectSampleRateHz = 16000;

// 从全局帧序号开始填充交错双声道 PCM，返回实际帧数。缓冲区至少容纳 2 × capacity_frames 个采样点。
size_t renderEffect(SoundEffect effect, size_t first_frame, int16_t *pcm, size_t capacity_frames);

// 直接从 Flash 只读段按帧读取单声道铃声并扩为交错双声道 PCM，不整段拷贝到 RAM。
size_t ringtoneFrames(AlarmTone tone);
size_t readRingtoneChunk(AlarmTone tone, size_t first_frame, int16_t *pcm, size_t capacity_frames);

}
