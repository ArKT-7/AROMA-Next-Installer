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
 * Zero-dependency Linux kernel ALSA PCM audio backend for AROMA-Next.
 * Speaks directly to /dev/snd/pcmC*D*p via <sound/asound.h> ioctls so
 * static arm64 / arm32 recovery binaries need zero external libraries.
 *
 * Supports synthesized UI micro-sounds ("tap", "ok", "warn", "done") and
 * uncompressed 16-bit PCM .wav playback (filesystem or ZIP resource) on a
 * detached thread so touch rendering never stalls. Gracefully auto-hides
 * if the recovery kernel exposes no working PCM playback node.
 */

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
#include <unistd.h>
#include <sound/asound.h>
#include "../aroma.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ---- Minimal ALSA hw_params helpers (tinyalsa-style, pure UAPI) ---- */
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

/* ---- Cached PCM Device Probe ---- */
static pthread_mutex_t ani_audio_probe_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t ani_audio_play_lock  = PTHREAD_MUTEX_INITIALIZER;
static int  ani_audio_probed = 0;
static byte ani_audio_avail  = 0;
static char ani_audio_dev[64] = "";
static unsigned int ani_audio_rate = 48000;
static unsigned int ani_audio_channels = 2;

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
  if (ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw) < 0) {
    /* Some drivers still work after HW_PARAMS + PREPARE; continue best-effort */
  }
  if (ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
    return -1;
  }

  if (out_rate)   *out_rate   = ani_pcm_get_interval(&hw, SNDRV_PCM_HW_PARAM_RATE)->min;
  if (out_ch)     *out_ch     = ani_pcm_get_interval(&hw, SNDRV_PCM_HW_PARAM_CHANNELS)->min;
  if (out_period) *out_period = period_sz;
  return 0;
}

static void ani_audio_probe_locked(void) {
  if (ani_audio_probed) return;
  ani_audio_probed = 1;
  ani_audio_avail  = 0;

  static const unsigned int rates[] = { 48000, 44100 };
  static const unsigned int chans[] = { 2, 1 };

  int card, dev;
  for (card = 0; card < 3; card++) {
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
            snprintf(ani_audio_dev, sizeof(ani_audio_dev), "%s", path);
            ani_audio_rate     = got_r ? got_r : rates[ri];
            ani_audio_channels = got_c ? got_c : chans[ci];
            ani_audio_avail    = 1;
            close(fd);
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
  ani_audio_probe_locked();
  byte ok = ani_audio_avail;
  pthread_mutex_unlock(&ani_audio_probe_lock);
  return ok;
}

/* ---- PCM Write Helper ---- */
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

/* ---- Tone Synthesizer (16-bit PCM with Hann envelope) ---- */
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

/* ---- WAV Loader (16-bit PCM RIFF/WAVE from FS or ZIP) ---- */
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

  int fd = open(ani_audio_dev, O_RDWR | O_CLOEXEC);
  if (fd < 0) return 0;

  unsigned int got_r = 0, got_c = 0, got_p = 1024;
  byte need_convert = 0;
  if (ani_pcm_configure(fd, wav_rate, wav_ch, &got_r, &got_c, &got_p) != 0) {
    if (ani_pcm_configure(fd, ani_audio_rate, ani_audio_channels, &got_r, &got_c, &got_p) != 0) {
      close(fd);
      return 0;
    }
    need_convert = 1;
  }

  unsigned int src_frames = pcm_bytes / (wav_ch * 2U);
  unsigned int max_src = wav_rate * 4U; /* Cap at 4 seconds max */
  if (src_frames > max_src) src_frames = max_src;

  if (!need_convert && got_r == wav_rate && got_c == wav_ch) {
    ani_pcm_write_s16(fd, (const int16_t *) pcm_data, src_frames, wav_ch, got_p);
  }
  else {
    unsigned int dst_frames = (unsigned int)(((uint64_t) src_frames * got_r) / wav_rate);
    if (dst_frames > got_r * 4U) dst_frames = got_r * 4U;
    int16_t * out = (int16_t *) malloc((size_t) dst_frames * got_c * sizeof(int16_t));
    if (out) {
      const int16_t * src = (const int16_t *) pcm_data;
      unsigned int i;
      for (i = 0; i < dst_frames; i++) {
        unsigned int si = (unsigned int)(((uint64_t) i * src_frames) / dst_frames);
        if (si >= src_frames) si = src_frames - 1;
        int16_t l = src[(size_t) si * wav_ch];
        int16_t r = (wav_ch == 2) ? src[(size_t) si * wav_ch + 1] : l;
        if (got_c == 1) {
          out[i] = (int16_t)(((int) l + (int) r) / 2);
        }
        else {
          out[(size_t) i * 2]     = l;
          out[(size_t) i * 2 + 1] = r;
        }
      }
      ani_pcm_write_s16(fd, out, dst_frames, got_c, got_p);
      free(out);
    }
  }

  close(fd);
  return 1;
}

static char ani_audio_pending_spec[256] = "";

static void * ani_audio_play_thread(void * arg) {
  (void) arg;
  char spec[256];
  snprintf(spec, sizeof(spec), "%s", ani_audio_pending_spec);

  /* Check if spec is a .wav file path or ZIP resource */
  byte is_wav = (strchr(spec, '/') != NULL || strstr(spec, ".wav") != NULL || strstr(spec, ".WAV") != NULL);
  if (is_wav) {
    byte played = 0;
    FILE * f = fopen(spec, "rb");
    if (f) {
      fseek(f, 0, SEEK_END);
      long sz = ftell(f);
      fseek(f, 0, SEEK_SET);
      if (sz > 44 && sz <= (4 * 1024 * 1024)) {
        unsigned char * buf = (unsigned char *) malloc((size_t) sz);
        if (buf) {
          if (fread(buf, 1, (size_t) sz, f) == (size_t) sz) {
            played = ani_play_wav_bytes(buf, (size_t) sz);
          }
          free(buf);
        }
      }
      fclose(f);
    }
    if (!played) {
      AZMEM zm;
      if (az_readmem(&zm, spec, 0)) {
        played = ani_play_wav_bytes(zm.data, (size_t) zm.sz);
        free(zm.data);
      }
      else {
        char zpath[320];
        snprintf(zpath, sizeof(zpath), "%s/%s", AROMA_DIR, spec);
        if (az_readmem(&zm, zpath, 0)) {
          played = ani_play_wav_bytes(zm.data, (size_t) zm.sz);
          free(zm.data);
        }
      }
    }
    pthread_mutex_unlock(&ani_audio_play_lock);
    return NULL;
  }

  /* Synthesized UI micro-sounds */
  int fd = open(ani_audio_dev, O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    pthread_mutex_unlock(&ani_audio_play_lock);
    return NULL;
  }

  unsigned int rate = ani_audio_rate, ch = ani_audio_channels, period = 1024;
  if (ani_pcm_configure(fd, ani_audio_rate, ani_audio_channels, &rate, &ch, &period) == 0) {
    unsigned int max_frames = rate / 2; /* 500 ms buffer */
    int16_t * pcm = (int16_t *) calloc((size_t) max_frames * ch, sizeof(int16_t));
    if (pcm) {
      unsigned int pos = 0;
      if (strcmp(spec, "ok") == 0 || strcmp(spec, "confirm") == 0 || strcmp(spec, "success") == 0) {
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 587.3f, 587.3f, 55, 0.22f);
        ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 880.0f, 880.0f, 75, 0.22f);
      }
      else if (strcmp(spec, "warn") == 0 || strcmp(spec, "error") == 0 || strcmp(spec, "alert") == 0) {
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 330.0f, 310.0f, 80, 0.24f);
        ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 25);
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 247.0f, 220.0f, 95, 0.24f);
      }
      else if (strcmp(spec, "done") == 0 || strcmp(spec, "finish") == 0) {
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 523.25f, 523.25f, 70, 0.22f);
        ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 659.25f, 659.25f, 70, 0.22f);
        ani_synth_append_silence(pcm, &pos, max_frames, rate, ch, 15);
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 783.99f, 783.99f, 110, 0.24f);
      }
      else {
        /* Default: soft micro-tap ("tap" / "click") */
        ani_synth_append_tone(pcm, &pos, max_frames, rate, ch, 920.0f, 620.0f, 22, 0.18f);
      }
      if (pos > 0) {
        ani_pcm_write_s16(fd, pcm, pos, ch, period);
      }
      free(pcm);
    }
  }
  close(fd);
  pthread_mutex_unlock(&ani_audio_play_lock);
  return NULL;
}

void ani_audio_play(const char * spec) {
  if (!spec || !spec[0]) return;
  if (!ani_settings_get_sound()) return;
  if (!ani_audio_available()) return;

  /* Non-blocking trylock: drop overlapping micro-sounds so UI stays 120Hz smooth */
  if (pthread_mutex_trylock(&ani_audio_play_lock) != 0) {
    return;
  }
  snprintf(ani_audio_pending_spec, sizeof(ani_audio_pending_spec), "%s", spec);

  pthread_t tid;
  if (pthread_create(&tid, NULL, ani_audio_play_thread, NULL) == 0) {
    pthread_detach(tid);
  }
  else {
    pthread_mutex_unlock(&ani_audio_play_lock);
  }
}
