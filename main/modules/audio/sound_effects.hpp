#pragma once

#include <cstddef>
#include <cstdint>

namespace t_lucky {

// 枚举顺序同时表示排队优先级。
enum class SoundEffect : uint8_t { Click, WoodFish, Complete };

constexpr uint32_t tEffectSampleRateHz = 16000;

// 从全局帧序号开始填充交错双声道 PCM，返回实际帧数。缓冲区至少容纳 2 × capacity_frames 个采样点。
size_t renderEffect(SoundEffect effect, size_t first_frame, int16_t *pcm, size_t capacity_frames);

}
