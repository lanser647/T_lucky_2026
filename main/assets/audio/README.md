# 闹钟铃声素材

本目录保存闹钟「轻柔 / 激昂」两版铃声候选素材，全部为 **CC0 1.0**，可商用、免署名。

## 来源：wyzowl/sfx-kit

- 仓库：<https://github.com/wyzowl/sfx-kit>（CC0 1.0）
- 原始格式：48 kHz / 24-bit / 单声道 WAV
- 下载时间：2026-12-25

## 文件

| 原始文件 | 时长 | 用途候选 | 已转码（16 kHz / 16-bit / mono） |
|---|---:|---|---|
| `notification-success-soft.wav` | 0.53 s | 轻柔（温暖上行马林巴琶音） | `notification-success-soft_16k_mono.wav` / `.pcm` |
| `time-alarm.wav` | 2.31 s | 激昂（机械闹钟，锤击双铃） | `time-alarm_16k_mono.wav` / `.pcm` |

## 实测电平（未加增益）

| 文件 | 峰值 | RMS | 说明 |
|---|---:|---:|---|
| notification-success-soft | −17.0 dBFS | −30.4 dBFS | 0.3 s 后快速衰减到接近静音，整体偏短、偏轻 |
| time-alarm | −15.9 dBFS | −28.1 dBFS | 前 1.7 s 铃声稳定，2.2 s 后收尾 |

## 使用提示

- 两版原始电平都偏低（峰值约 −16/−17 dBFS），作为闹钟/倒计时铃声建议整体提升 **+10～+14 dB**（峰值到 −3～−6 dBFS），否则 30% 全局音量下偏轻。
- `notification-success-soft` 只有 0.53 s，循环播放会每 0.5 s 重复一次，更像提示音；想要更舒缓的持续轻柔铃声，可换 `notification-alert-soft.wav` 或 `sting-warm-short.wav`（1～1.7 s），或拼接加长。
- 固件嵌入用 `.pcm`（纯 PCM，无文件头），在 `main/CMakeLists.txt` 用 `EMBED_FILES` 引入，播放端 `(end - start) / 2` 即帧数。

## 转码命令（GStreamer）

```bash
gst-launch-1.0 -q filesrc location=time-alarm.wav ! wavparse ! audioconvert ! audioresample \
  ! audio/x-raw,format=S16LE,channels=1,rate=16000 ! wavenc ! filesink location=time-alarm_16k_mono.wav
```
