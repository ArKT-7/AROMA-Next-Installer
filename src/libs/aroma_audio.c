/*
 * Copyright (C) 2026 AROMA-Next-Installer Contributors
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * Zero-dependency Linux kernel ALSA PCM + Control Mixer audio backend for AROMA-Next.
 * - Speaks directly to /dev/snd/pcmC*D*p and /dev/snd/controlC* via <sound/asound.h>
 *   ioctls (zero external libasound/libtinyalsa dependency).
 * - Decodes Ogg Vorbis (.ogg) natively via vendored public-domain stb_vorbis and
 *   uncompressed 16-bit PCM (.wav), with linear resampling & mono/stereo adaptation.
 * - Unified UI event names ("boot", "tap", "select", "deselect", "back", "key",
 *   "ok", "warn", "done", "shutter") resolved from selectable sound packs under
 *   META-INF/com/google/android/aroma/sounds/<pack>/<event>.{ogg,wav}, with built-in
 *   synthesized fallback if no audio file is bundled.
 * - Non-blocking detached playback (trylock) so 60-120Hz touch UI never stutters.
 */

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <sound/asound.h>
#include "../aroma.h"

#define STB_VORBIS_HEADER_ONLY
#include "../../libs/stb_vorbis/stb_vorbis.c"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- Minimal ALSA hw_params helpers (pure kernel UAPI) ---- */
static inline int ani_pcm_is_mask(int p) {
  return (p >= SNDRV_PCM_HW_PARAM_FIRST_MASK && p <= SNDRV_PCM_HW_PARAM_LAST_MASK);
}

static inline int ani_pcm_is_interval(int p) {
  return (p >= SNDRV_PCM_HW_PARAM_FIRST_INTERVAL && p <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL);
}

static inline struct snd_mask * ani_pcm_get_mask(struct snd_pcm_hw_params * p, int n) {
  return &p->masks[n - SNDRV_PCM_HW_PARAM_FIRST_MASK];
}

static inline struct snd_interval * ani_pcm_get_interval(struct snd_pcm_hw_params * p, int n) {
  return &p->intervals[n - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
}

static void ani_pcm_params_init(struct snd_pcm_hw_params * p) {
  int n;
  memset(p, 0, sizeof(*p));
  for (n = SNDRV_PCM_HW_PARAM_FIRST_MASK; n <= SNDRV_PCM_HW_PARAM_LAST_MASK; n++) {
    struct snd_mask * m = ani_pcm_get_mask(p, n);
    m->bits[0] = ~0U;
    m->bits[1] = ~0U;
  }
  for (n = SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; n <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL; n++) {
    struct snd_interval * i = ani_pcm_get_interval(p, n);
    i->min = 0;
    i->max = UINT_MAX;
    i->openmin = 0;
    i->openmax = 0;
    i->integer = 0;
    i->empty   = 0;
  }
  p->rmask = ~0U;
  p->cmask = 0;
  p->info  = ~0U;
}

static void ani_pcm_set_mask(struct snd_pcm_hw_params * p, int n, unsigned int bit) {
  if (!ani_pcm_is_mask(n) || bit >= SNDRV_MASK_MAX) return;
  struct snd_mask * m = ani_pcm_get_mask(p, n);
  m->bits[0] = 0;
  m->bits[1] = 0;
  m->bits[bit >> 5] |= (1U << (bit & 31));
}

static void ani_pcm_set_val(struct snd_pcm_hw_params * p, int n, unsigned int val) {
  if (!ani_pcm_is_interval(n)) return;
  struct snd_interval * i = ani_pcm_get_interval(p, n);
  i->min = val;
  i->max = val;
  i->integer = 1;
}

static void ani_pcm_set_min(struct snd_pcm_hw_params * p, int n, unsigned int val) {
  if (!ani_pcm_is_interval(n)) return;
  struct snd_interval * i = ani_pcm_get_interval(p, n);
  i->min = val;
}

/* ---- Conservative Recovery ALSA Mixer Speaker Unmute (/dev/snd/controlC*) ---- */
static byte ani_ci_has(const char * hay, const char * needle) {
  if (!hay || !needle || !needle[0]) return 0;
  size_t nlen = strlen(needle);
  const char * p;
  for (p = hay; *p; p++) {
    size_t k = 0;
    while (k < nlen && p[k] && tolower((unsigned char) p[k]) == tolower((unsigned char) needle[k])) {
      k++;
    }
    if (k == nlen) return 1;
  }
  return 0;
}

static int ani_mixer_enable_speaker(int card) {
  char cpath[64];
  snprintf(cpath, sizeof(cpath), "/dev/snd/controlC%d", card);
  int fd = open(cpath, O_RDWR | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) return 0;

  struct snd_ctl_elem_list list;
  memset(&list, 0, sizeof(list));
  if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0 || list.count == 0) {
    close(fd);
    return 0;
  }

  unsigned int cap = list.count;
  if (cap > 512) cap = 512;
  struct snd_ctl_elem_id * ids = (struct snd_ctl_elem_id *) calloc(cap, sizeof(struct snd_ctl_elem_id));
  if (!ids) {
    close(fd);
    return 0;
  }

  list.offset = 0;
  list.space  = cap;
  list.pids   = ids;
  if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_LIST, &list) < 0) {
    free(ids);
    close(fd);
    return 0;
  }

  int tweaked = 0;
  unsigned int i;
  for (i = 0; i < list.used; i++) {
    const char * nm = (const char *) ids[i].name;
    if (!nm[0]) continue;

    /* Never touch capture, mic, boost, calibration, protection, or mute-active switches */
    if (ani_ci_has(nm, "mic") || ani_ci_has(nm, "capture") || ani_ci_has(nm, "adc") ||
        ani_ci_has(nm, "boost") || ani_ci_has(nm, "protect") || ani_ci_has(nm, "calib") ||
        ani_ci_has(nm, "compand") || ani_ci_has(nm, "mute") || ani_ci_has(nm, "earpiece") ||
        ani_ci_has(nm, "headphone") || ani_ci_has(nm, "hph")) {
      continue;
    }

    byte is_spk = (ani_ci_has(nm, "speaker") || ani_ci_has(nm, "spk"));
    byte is_master = ani_ci_has(nm, "master playback");
    if (!is_spk && !is_master) continue;

    struct snd_ctl_elem_info info;
    memset(&info, 0, sizeof(info));
    info.id = ids[i];
    if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_INFO, &info) < 0) continue;

    struct snd_ctl_elem_value val;
    memset(&val, 0, sizeof(val));
    val.id = ids[i];
    if (ioctl(fd, SNDRV_CTL_IOCTL_ELEM_READ, &val) < 0) continue;

    if (info.type == SNDRV_CTL_ELEM_TYPE_BOOLEAN &&
        (ani_ci_has(nm, "switch") || ani_ci_has(nm, "playback") || ani_ci_has(nm, "enable"))) {
      byte changed = 0;
      unsigned int c;
      unsigned int cnt = info.count;
      if (cnt > 8) cnt = 8;
      for (c = 0; c < cnt; c++) {
        if (val.value.integer.value[c] == 0) {
          val.value.integer.value[c] = 1;
          changed = 1;
        }
      }
      if (changed && ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &val) == 0) {
        tweaked++;
      }
    }
    else if (info.type == SNDRV_CTL_ELEM_TYPE_INTEGER &&
             (ani_ci_has(nm, "playback volume") || ani_ci_has(nm, "speaker volume"))) {
      long lo = info.value.integer.min;
      long hi = info.value.integer.max;
      if (hi > lo) {
        long target = lo + ((hi - lo) * 60L) / 100L;
        byte changed = 0;
        unsigned int c;
        unsigned int cnt = info.count;
        if (cnt > 8) cnt = 8;
        for (c = 0; c < cnt; c++) {
          if (val.value.integer.value[c] <= lo) {
            val.value.integer.value[c] = target;
            changed = 1;
          }
        }
        if (changed && ioctl(fd, SNDRV_CTL_IOCTL_ELEM_WRITE, &val) == 0) {
          tweaked++;
        }
      }
    }
  }

  free(ids);
  close(fd);
  return tweaked;
}

/* ---- Cached PCM Device Probe (with USB-C Audio Hotplug Re-Probing) ---- */
static pthread_mutex_t ani_audio_probe_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t ani_audio_play_lock  = PTHREAD_MUTEX_INITIALIZER;
static int  ani_audio_probed = 0;
static byte ani_audio_avail  = 0;
static long long ani_audio_last_probe_ms = 0;
static int  ani_audio_card   = 0;
static char ani_audio_dev[64] = "";
static unsigned int ani_audio_rate = 48000;
static unsigned int ani_audio_channels = 2;

static long long ani_audio_now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ((long long) ts.tv_sec * 1000LL) + ((long long) ts.tv_nsec / 1000000LL);
}

static int ani_pcm_configure(int fd, unsigned int req_rate, unsigned int req_ch,
                             unsigned int * out_rate, unsigned int * out_ch,
                             unsigned int * out_period) {
  struct snd_pcm_hw_params hw;
  ani_pcm_params_init(&hw);
  ani_pcm_set_mask(&hw, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
  ani_pcm_set_mask(&hw, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
  ani_pcm_set_mask(&hw, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
  ani_pcm_set_val(&hw, SNDRV_PCM_HW_PARAM_CHANNELS, req_ch);
  ani_pcm_set_val(&hw, SNDRV_PCM_HW_PARAM_RATE, req_rate);
  ani_pcm_set_min(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, 256);
  ani_pcm_set_min(&hw, SNDRV_PCM_HW_PARAM_PERIODS, 2);

  if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hw) < 0) {
    return -1;
  }

  unsigned int period_sz = ani_pcm_get_interval(&hw, SNDRV_PCM_HW_PARAM_PERIOD_SIZE)->min;
  unsigned int buf_sz    = ani_pcm_get_interval(&hw, SNDRV_PCM_HW_PARAM_BUFFER_SIZE)->min;
  if (period_sz < 64) period_sz = 1024;
  if (buf_sz < period_sz * 2) buf_sz = period_sz * 4;

  struct snd_pcm_sw_params sw;
  memset(&sw, 0, sizeof(sw));
  sw.tstamp_mode       = SNDRV_PCM_TSTAMP_NONE;
  sw.period_step       = 1;
  sw.avail_min         = period_sz;
  sw.start_threshold   = period_sz;
  sw.stop_threshold    = buf_sz;
  sw.silence_threshold = 0;
  sw.silence_size      = 0;
  sw.boundary          = buf_sz;
  (void) ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw);
  if (ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
    return -1;
  }

  if (out_rate)   *out_rate   = ani_pcm_get_interval(&hw, SNDRV_PCM_HW_PARAM_RATE)->min;
  if (out_ch)     *out_ch     = ani_pcm_get_interval(&hw, SNDRV_PCM_HW_PARAM_CHANNELS)->min;
  if (out_period) *out_period = period_sz;
  return 0;
}

static void ani_audio_probe_locked(byte force_reprobe) {
  if (ag_android_is_active()) {
    ani_audio_probed   = 1;
    ani_audio_avail    = 1;
    ani_audio_rate     = 48000;
    ani_audio_channels = 2;
    snprintf(ani_audio_dev, sizeof(ani_audio_dev), "android-audiotrack");
    return;
  }
  if (ani_audio_avail && !force_reprobe) return;
  long long now = ani_audio_now_ms();
  if (ani_audio_probed && !force_reprobe && (now - ani_audio_last_probe_ms) < 2000LL) {
    return;
  }
  ani_audio_probed = 1;
  ani_audio_last_probe_ms = now;
  ani_audio_avail  = 0;

  static const unsigned int rates[] = { 48000, 44100 };
  static const unsigned int chans[] = { 2, 1 };

  int card, dev;
  for (card = 0; card < 4; card++) {
    for (dev = 0; dev < 8; dev++) {
      char path[64];
      snprintf(path, sizeof(path), "/dev/snd/pcmC%dD%dp", card, dev);
      int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
      if (fd < 0) continue;

      size_t ri, ci;
      for (ri = 0; ri < sizeof(rates) / sizeof(rates[0]); ri++) {
        for (ci = 0; ci < sizeof(chans) / sizeof(chans[0]); ci++) {
          unsigned int got_r = 0, got_c = 0, got_p = 0;
          if (ani_pcm_configure(fd, rates[ri], chans[ci], &got_r, &got_c, &got_p) == 0) {
            ani_audio_card     = card;
            snprintf(ani_audio_dev, sizeof(ani_audio_dev), "%s", path);
            ani_audio_rate     = got_r ? got_r : rates[ri];
            ani_audio_channels = got_c ? got_c : chans[ci];
            ani_audio_avail    = 1;
            close(fd);
            int mx = ani_mixer_enable_speaker(card);
            LOGS("Audio: ready dev=%s rate=%u ch=%u mixer_tweaks=%d\n",
                 ani_audio_dev, ani_audio_rate, ani_audio_channels, mx);
            return;
          }
        }
      }
      close(fd);
    }
  }
}

byte ani_audio_available(void) {
  pthread_mutex_lock(&ani_audio_probe_lock);
  ani_audio_probe_locked(0);
  byte ok = ani_audio_avail;
  pthread_mutex_unlock(&ani_audio_probe_lock);
  return ok;
}

byte ani_audio_reprobe_now(void) {
  pthread_mutex_lock(&ani_audio_probe_lock);
  ani_audio_probe_locked(1);
  byte ok = ani_audio_avail;
  pthread_mutex_unlock(&ani_audio_probe_lock);
  return ok;
}

/* ---- PCM Playback with Linear Resampling & Channel Conversion ---- */
static void ani_pcm_write_s16(int fd, const int16_t * frames, unsigned int total_frames,
                              unsigned int channels, unsigned int period_sz) {
  unsigned int pos = 0;
  unsigned int chunk = (period_sz >= 64 && period_sz <= 4096) ? period_sz : 1024;
  int retries = 0;
  while (pos < total_frames) {
    unsigned int n = total_frames - pos;
    if (n > chunk) n = chunk;
    struct snd_xferi x;
    memset(&x, 0, sizeof(x));
    x.buf    = (void *)(frames + ((size_t) pos * channels));
    x.frames = n;
    if (ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) < 0) {
      if (errno == EPIPE && retries < 3) {
        ioctl(fd, SNDRV_PCM_IOCTL_PREPARE);
        retries++;
        continue;
      }
      if (errno == EAGAIN && retries < 12) {
        usleep(10000);
        retries++;
        continue;
      }
      break;
    }
    if (x.result == 0) break;
    pos += (unsigned int) x.result;
  }
  ioctl(fd, SNDRV_PCM_IOCTL_DRAIN);
}

static byte ani_play_pcm_s16(const int16_t * src, unsigned int src_frames,
                             unsigned int src_rate, unsigned int src_ch) {
  if (!src || src_frames == 0 || src_rate < 8000 || src_rate > 96000 || (src_ch != 1 && src_ch != 2)) {
    return 0;
  }
  if (ag_android_is_active()) {
    byte ok = ag_android_play_pcm(src, src_frames, src_rate, src_ch);
    if (getenv("AROMA_ANDROID_DEBUG")) {
      LOGS("Audio(android): frames=%u rate=%u ch=%u -> ok=%u\n", src_frames, src_rate, src_ch, (unsigned) ok);
    }
    return ok;
  }
  int fd = open(ani_audio_dev, O_RDWR | O_CLOEXEC);
  if (fd < 0) return 0;

  unsigned int got_r = 0, got_c = 0, got_p = 1024;
  byte need_convert = 0;
  if (ani_pcm_configure(fd, src_rate, src_ch, &got_r, &got_c, &got_p) != 0) {
    if (ani_pcm_configure(fd, ani_audio_rate, ani_audio_channels, &got_r, &got_c, &got_p) != 0) {
      close(fd);
      return 0;
    }
    need_convert = 1;
  }

  unsigned int max_src = src_rate * 4U; /* Cap at 4 seconds max */
  if (src_frames > max_src) src_frames = max_src;

  if (!need_convert && got_r == src_rate && got_c == src_ch) {
    ani_pcm_write_s16(fd, src, src_frames, src_ch, got_p);
  }
  else {
    unsigned int dst_frames = (unsigned int)(((uint64_t) src_frames * got_r) / src_rate);
    if (dst_frames == 0) dst_frames = 1;
    if (dst_frames > got_r * 4U) dst_frames = got_r * 4U;
    int16_t * out = (int16_t *) malloc((size_t) dst_frames * got_c * sizeof(int16_t));
    if (out) {
      double ratio = (double)(src_frames > 1 ? (src_frames - 1) : 1) /
                     (double)(dst_frames > 1 ? (dst_frames - 1) : 1);
      unsigned int i;
      for (i = 0; i < dst_frames; i++) {
        double fpos = (double) i * ratio;
        unsigned int i0 = (unsigned int) fpos;
        unsigned int i1 = (i0 + 1 < src_frames) ? (i0 + 1) : (src_frames - 1);
        double frac = fpos - (double) i0;

        double l0 = (double) src[(size_t) i0 * src_ch];
        double l1 = (double) src[(size_t) i1 * src_ch];
        double l  = l0 + (l1 - l0) * frac;

        double r = l;
        if (src_ch == 2) {
          double r0 = (double) src[(size_t) i0 * 2 + 1];
          double r1 = (double) src[(size_t) i1 * 2 + 1];
          r = r0 + (r1 - r0) * frac;
        }

        if (got_c == 1) {
          double m = 0.5 * (l + r);
          if (m > 32767.0) m = 32767.0;
          if (m < -32768.0) m = -32768.0;
          out[i] = (int16_t) m;
        }
        else {
          if (l > 32767.0) l = 32767.0;
          if (l < -32768.0) l = -32768.0;
          if (r > 32767.0) r = 32767.0;
          if (r < -32768.0) r = -32768.0;
          out[(size_t) i * 2]     = (int16_t) l;
          out[(size_t) i * 2 + 1] = (int16_t) r;
        }
      }
      ani_pcm_write_s16(fd, out, dst_frames, got_c, got_p);
      free(out);
    }
  }

  close(fd);
  return 1;
}

/* ---- WAV & Ogg Vorbis Decoders ---- */
static uint16_t ani_rd_u16(const unsigned char * p) {
  return (uint16_t) p[0] | ((uint16_t) p[1] << 8);
}
static uint32_t ani_rd_u32(const unsigned char * p) {
  return (uint32_t) p[0] | ((uint32_t) p[1] << 8) |
         ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

static byte ani_play_wav_bytes(const unsigned char * raw, size_t raw_sz) {
  if (!raw || raw_sz < 44) return 0;
  if (memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0) return 0;

  uint16_t audio_fmt = 0, wav_ch = 0, bits = 0;
  uint32_t wav_rate  = 0;
  const unsigned char * pcm_data = NULL;
  uint32_t pcm_bytes = 0;

  size_t off = 12;
  while (off + 8 <= raw_sz) {
    const unsigned char * chdr = raw + off;
    uint32_t csz = ani_rd_u32(chdr + 4);
    off += 8;
    if (off + csz > raw_sz) break;
    if (memcmp(chdr, "fmt ", 4) == 0 && csz >= 16) {
      audio_fmt = ani_rd_u16(raw + off + 0);
      wav_ch    = ani_rd_u16(raw + off + 2);
      wav_rate  = ani_rd_u32(raw + off + 4);
      bits      = ani_rd_u16(raw + off + 14);
    }
    else if (memcmp(chdr, "data", 4) == 0) {
      pcm_data  = raw + off;
      pcm_bytes = csz;
    }
    off += csz + (csz & 1U);
  }

  if (audio_fmt != 1 || bits != 16 || (wav_ch != 1 && wav_ch != 2) ||
      wav_rate < 8000 || wav_rate > 96000 || !pcm_data || pcm_bytes < 4) {
    return 0;
  }

  unsigned int frames = pcm_bytes / (wav_ch * 2U);
  return ani_play_pcm_s16((const int16_t *) pcm_data, frames, wav_rate, wav_ch);
}

static byte ani_play_ogg_bytes(const unsigned char * raw, size_t raw_sz) {
  if (!raw || raw_sz < 32 || memcmp(raw, "OggS", 4) != 0) return 0;
  int ch = 0, rate = 0;
  short * decoded = NULL;
  int samples = stb_vorbis_decode_memory(raw, (int) raw_sz, &ch, &rate, &decoded);
  if (samples <= 0 || !decoded) {
    if (decoded) free(decoded);
    return 0;
  }
  byte ok = ani_play_pcm_s16((const int16_t *) decoded, (unsigned int) samples,
                             (unsigned int) rate, (unsigned int) ch);
  free(decoded);
  return ok;
}

static byte ani_play_encoded_bytes(const unsigned char * raw, size_t raw_sz) {
  if (!raw || raw_sz < 32) return 0;
  if (memcmp(raw, "OggS", 4) == 0) return ani_play_ogg_bytes(raw, raw_sz);
  if (memcmp(raw, "RIFF", 4) == 0) return ani_play_wav_bytes(raw, raw_sz);
  return 0;
}

static byte ani_play_zip_resource(const char * zip_path) {
  AZMEM zm;
  if (!az_readmem(&zm, (char *) zip_path, 1)) return 0;
  byte ok = ani_play_encoded_bytes(zm.data, (size_t) zm.sz);
  free(zm.data);
  return ok;
}

/* ---- Built-in Synthesizer Fallback (zero-asset safety net) ---- */
static void ani_synth_append_tone(int16_t * buf, unsigned int * io_pos, unsigned int max_frames,
                                  unsigned int rate, unsigned int ch,
                                  float freq_start, float freq_end, int dur_ms, float amp) {
  unsigned int n = (unsigned int)(((uint64_t) rate * (uint64_t) dur_ms) / 1000ULL);
  if (*io_pos + n > max_frames) {
    n = (max_frames > *io_pos) ? (max_frames - *io_pos) : 0;
  }
  if (n == 0) return;

  double phase = 0.0;
  unsigned int i;
  for (i = 0; i < n; i++) {
    double t   = (double) i / (double) n;
    double env = 0.5 * (1.0 - cos(2.0 * M_PI * t));
    double f   = (double) freq_start + ((double)(freq_end - freq_start) * t);
    phase     += (2.0 * M_PI * f) / (double) rate;
    double s   = sin(phase) * env * (double) amp * 32767.0;
    if (s > 32767.0)  s = 32767.0;
    if (s < -32768.0) s = -32768.0;
    int16_t v = (int16_t) s;
    size_t base = ((size_t)(*io_pos + i)) * ch;
    buf[base] = v;
    if (ch >= 2) buf[base + 1] = v;
  }
  *io_pos += n;
}

static void ani_synth_append_silence(int16_t * buf, unsigned int * io_pos, unsigned int max_frames,
                                     unsigned int rate, unsigned int ch, int dur_ms) {
  unsigned int n = (unsigned int)(((uint64_t) rate * (uint64_t) dur_ms) / 1000ULL);
  if (*io_pos + n > max_frames) {
    n = (max_frames > *io_pos) ? (max_frames - *io_pos) : 0;
  }
  if (n == 0) return;
  memset(buf + ((size_t)(*io_pos) * ch), 0, (size_t) n * ch * sizeof(int16_t));
  *io_pos += n;
}

static void ani_play_synth_fallback(const char * ev) {
  unsigned int rate = ani_audio_rate, ch = ani_audio_channels;
  unsigned int max_frames = rate; /* 1s buffer */
  int16_t * pcm = (int16_t *) calloc((size_t) max_frames * ch, sizeof(int16_t));
  if (!pcm) return;

  unsigned int pos = 0;
  if (strcmp(ev, "boot") == 0) {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 523.25f, 523.25f, 75, 0.22f);
    ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 659.25f, 659.25f, 75, 0.22f);
    ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 783.99f, 783.99f, 110, 0.24f);
  }
  else if (strcmp(ev, "ok") == 0) {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 587.3f, 587.3f, 55, 0.22f);
    ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 880.0f, 880.0f, 75, 0.22f);
  }
  else if (strcmp(ev, "warn") == 0) {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 330.0f, 310.0f, 80, 0.24f);
    ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 25);
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 247.0f, 220.0f, 95, 0.24f);
  }
  else if (strcmp(ev, "done") == 0) {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 523.25f, 523.25f, 70, 0.22f);
    ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 659.25f, 659.25f, 70, 0.22f);
    ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 783.99f, 783.99f, 110, 0.24f);
  }
  else if (strcmp(ev, "select") == 0) {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 560.0f, 880.0f, 38, 0.20f);
  }
  else if (strcmp(ev, "deselect") == 0 || strcmp(ev, "back") == 0) {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 740.0f, 440.0f, 38, 0.19f);
  }
  else {
    ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 960.0f, 620.0f, 22, 0.18f);
  }

  if (pos > 0) {
    ani_play_pcm_s16(pcm, pos, rate, ch);
  }
  free(pcm);
}

/* ---- Canonical Event Mapping & Async Playback ---- */
static const char * ani_canonical_event(const char * spec) {
  if (strcmp(spec, "click") == 0) return "tap";
  if (strcmp(spec, "confirm") == 0 || strcmp(spec, "success") == 0) return "ok";
  if (strcmp(spec, "error") == 0 || strcmp(spec, "alert") == 0) return "warn";
  if (strcmp(spec, "finish") == 0) return "done";
  return spec;
}

static char ani_audio_pending_spec[256] = "";
static char ani_audio_pending_pack[64]  = "";

static byte ani_try_pack_event(const char * pack, const char * ev) {
  char zpath[320];
  snprintf(zpath, sizeof(zpath), "%s/sounds/%s/%s.ogg", AROMA_DIR, pack, ev);
  if (ani_play_zip_resource(zpath)) return 1;
  snprintf(zpath, sizeof(zpath), "%s/sounds/%s/%s.wav", AROMA_DIR, pack, ev);
  if (ani_play_zip_resource(zpath)) return 1;
  return 0;
}

static void * ani_audio_play_thread(void * arg) {
  (void) arg;
  char spec[256];
  char pack[64];
  snprintf(spec, sizeof(spec), "%s", ani_audio_pending_spec);
  snprintf(pack, sizeof(pack), "%s", ani_audio_pending_pack);

  /* Direct file path / ZIP resource (.ogg or .wav) */
  byte is_path = (strchr(spec, '/') != NULL ||
                  strstr(spec, ".ogg") != NULL || strstr(spec, ".OGG") != NULL ||
                  strstr(spec, ".wav") != NULL || strstr(spec, ".WAV") != NULL);
  if (is_path) {
    byte played = 0;
    FILE * f = fopen(spec, "rb");
    if (f) {
      fseek(f, 0, SEEK_END);
      long sz = ftell(f);
      fseek(f, 0, SEEK_SET);
      if (sz > 32 && sz <= (4 * 1024 * 1024)) {
        unsigned char * buf = (unsigned char *) malloc((size_t) sz);
        if (buf) {
          if (fread(buf, 1, (size_t) sz, f) == (size_t) sz) {
            played = ani_play_encoded_bytes(buf, (size_t) sz);
          }
          free(buf);
        }
      }
      fclose(f);
    }
    if (!played) {
      if (!ani_play_zip_resource(spec)) {
        char zpath[320];
        snprintf(zpath, sizeof(zpath), "%s/%s", AROMA_DIR, spec);
        (void) ani_play_zip_resource(zpath);
      }
    }
    pthread_mutex_unlock(&ani_audio_play_lock);
    return NULL;
  }

  const char * ev = ani_canonical_event(spec);
  if (!pack[0]) {
    snprintf(pack, sizeof(pack), "%s", ani_settings_get_sound_pack());
  }
  if (!pack[0]) {
    snprintf(pack, sizeof(pack), "ani");
  }

  /* 1. Try selected sound pack (.ogg then .wav) */
  byte played = ani_try_pack_event(pack, ev);
  /* 2. Fallback to default "ani" pack if custom pack omitted an event */
  if (!played && strcmp(pack, "ani") != 0) {
    played = ani_try_pack_event("ani", ev);
  }
  /* 3. Final fallback: built-in synth */
  if (!played) {
    ani_play_synth_fallback(ev);
  }

  pthread_mutex_unlock(&ani_audio_play_lock);
  return NULL;
}

static void ani_audio_dispatch(const char * spec, const char * pack_override, byte ignore_mute) {
  if (!spec || !spec[0]) return;
  if (a_volkey_mode()) return;
  if (!ignore_mute && !ani_settings_get_sound()) return;
  if (!ani_audio_available()) return;

  /* Non-blocking trylock: drop overlapping micro-sounds so 120Hz UI stays fluid */
  if (pthread_mutex_trylock(&ani_audio_play_lock) != 0) {
    return;
  }
  snprintf(ani_audio_pending_spec, sizeof(ani_audio_pending_spec), "%s", spec);
  snprintf(ani_audio_pending_pack, sizeof(ani_audio_pending_pack), "%s",
           (pack_override && pack_override[0]) ? pack_override : ani_settings_get_sound_pack());

  pthread_t tid;
  if (pthread_create(&tid, NULL, ani_audio_play_thread, NULL) == 0) {
    pthread_detach(tid);
  }
  else {
    pthread_mutex_unlock(&ani_audio_play_lock);
  }
}

void ani_audio_play(const char * spec) {
  ani_audio_dispatch(spec, NULL, 0);
}

void ani_audio_preview_pack(const char * pack_id) {
  if (!pack_id || !pack_id[0] || strcmp(pack_id, "silent") == 0) return;
  ani_audio_dispatch("ok", pack_id, 1);
}

byte ani_sound_pack_exists(const char * pack_id) {
  if (!pack_id || !pack_id[0]) return 0;
  if (strcmp(pack_id, "silent") == 0) return 1;
  char zpath[320];
  snprintf(zpath, sizeof(zpath), "%s/sounds/%s/tap.ogg", AROMA_DIR, pack_id);
  if (az_entry_exists(zpath)) return 1;
  snprintf(zpath, sizeof(zpath), "%s/sounds/%s/tap.wav", AROMA_DIR, pack_id);
  if (az_entry_exists(zpath)) return 1;
  return 0;
}
