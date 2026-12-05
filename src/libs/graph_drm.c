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
 * Pure-ioctl Linux DRM/KMS dumb-buffer backend for AROMA-Next.
 * Zero external libdrm dependency so static arm64-v8a / armeabi-v7a
 * recovery binaries work directly against /dev/dri/card*.
 *
 * Supports Atomic KMS (double-buffered dumb buffers, disabling/restoring
 * recovery overlay planes, clean restore before RMFB so parent recovery
 * never hits -EINVAL on handback) with fallback to legacy SETCRTC + DIRTYFB,
 * Exynos/gs201 pixel format quirk handling, and inherited DRM master FDs.
 */

#ifndef __AROMA_GRAPH_DRM_C__
#define __AROMA_GRAPH_DRM_C__

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/elf.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/ptrace.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <drm/drm.h>
#include <drm/drm_fourcc.h>
#include <drm/drm_mode.h>
#ifdef __x86_64__
#include <sys/user.h>
#endif

extern unsigned char ag_android_is_booted_env(void);
extern unsigned char a_is_paused_pid(int pid);
extern void a_emergency_resume_ancestors(void);

#ifndef __NR_pidfd_open
#define __NR_pidfd_open 434
#endif
#ifndef __NR_pidfd_getfd
#define __NR_pidfd_getfd 438
#endif

#ifndef DRM_MODE_CONNECTED
#define DRM_MODE_CONNECTED 1
#endif
#ifndef DRM_MODE_TYPE_PREFERRED
#define DRM_MODE_TYPE_PREFERRED (1 << 3)
#endif

#define AROMA_DRM_MAX_EXTRA_PLANES 16
#define AROMA_DRM_MAX_TILE_PLANES  8

typedef struct {
  uint32_t plane_id;
  uint32_t prop_fb_id;
  uint32_t prop_crtc_id;
  uint32_t prop_src_x;
  uint32_t prop_src_y;
  uint32_t prop_src_w;
  uint32_t prop_src_h;
  uint32_t prop_crtc_x;
  uint32_t prop_crtc_y;
  uint32_t prop_crtc_w;
  uint32_t prop_crtc_h;
  uint64_t saved_fb_id;
  uint64_t saved_crtc_id;
  uint64_t saved_src_x;
  uint64_t saved_src_y;
  uint64_t saved_src_w;
  uint64_t saved_src_h;
  uint64_t saved_crtc_x;
  uint64_t saved_crtc_y;
  uint64_t saved_crtc_w;
  uint64_t saved_crtc_h;
} AROMA_DRM_PLANE_SAVED;

typedef struct {
  int                     fd;
  uint32_t                conn_id;
  uint32_t                crtc_id;
  uint32_t                crtc_idx;
  uint32_t                pixel_format;
  uint32_t                fb_ids[2];
  uint32_t                handles[2];
  uint32_t                pitch;
  uint32_t                width;
  uint32_t                height;
  uint64_t                size;
  unsigned char         * maps[2];
  unsigned char           has_buf1;
  int                     front_idx;
  struct drm_mode_modeinfo mode;
  struct drm_mode_crtc    saved_crtc;
  unsigned char           has_saved_crtc;
  unsigned char           is_master;
  unsigned char           inherited_fd;
  unsigned char           stole_master;
  unsigned char           self_paused_owner;
  pid_t                   master_owner_pid;
  pid_t                   master_owner_tid;
  unsigned long           master_owner_svc_pc;
  int                     master_owner_fd;
  int                     master_owner_dup_fd;
  unsigned char           use_atomic;
  unsigned char           atomic_mode;
  unsigned char           is_exynos;
  uint32_t                mode_blob_id;
  uint32_t                conn_prop_crtc;
  uint32_t                crtc_prop_active;
  uint32_t                crtc_prop_mode_id;
  AROMA_DRM_PLANE_SAVED   prim_plane;
  AROMA_DRM_PLANE_SAVED   tile_planes[AROMA_DRM_MAX_TILE_PLANES];
  int                     tile_plane_count;
  AROMA_DRM_PLANE_SAVED   extra_planes[AROMA_DRM_MAX_EXTRA_PLANES];
  int                     extra_plane_count;
  unsigned char           r_shift;
  unsigned char           g_shift;
  unsigned char           b_shift;
  unsigned char           a_shift;
} AROMA_DRM_CTX;

static AROMA_DRM_CTX ag_drm = {
  .fd                  = -1,
  .master_owner_fd     = -1,
  .master_owner_dup_fd = -1
};
static pthread_mutex_t ag_drm_lock = PTHREAD_MUTEX_INITIALIZER;
static char ag_drm_card_path[64] = "/dev/dri/card0";

static void ag_drm_reset_ctx(void) {
  memset(&ag_drm, 0, sizeof(ag_drm));
  ag_drm.fd                  = -1;
  ag_drm.master_owner_fd     = -1;
  ag_drm.master_owner_dup_fd = -1;
}

/* ---- DRM/KMS First-Commit Auto-Watchdog ----------------------------------
 * Guards the first DRM Atomic Commit / legacy SETCRTC against broken vendor
 * display drivers that deadlock indefinitely in the kernel ioctl.
 * If the commit does not return within ~1800 ms (override: AROMA_DRM_WATCHDOG_MS),
 * writes diagnostics to /tmp/ani-drm.log and calls _exit(77) so update-binary
 * switches cleanly to the native Volume-Key Selector (--volkey).
 * ------------------------------------------------------------------------ */
typedef struct {
  pthread_t        tid;
  pthread_mutex_t  mtx;
  pthread_cond_t   cnd;
  unsigned char    started;
  unsigned char    done;
  int              timeout_ms;
  char             stage[48];
  unsigned char    atomic_mode;
} AROMA_DRM_WATCHDOG;

static int ag_drm_ioctl(int fd, unsigned long req, void * arg);
static void ag_drm_drop_and_close_fd(void);
static void ag_drm_restore_owner_master(unsigned char signal_safe);

static int ag_drm_watchdog_timeout_ms(void) {
  const char * env = getenv("AROMA_DRM_WATCHDOG_MS");
  if (env && env[0]) {
    int v = atoi(env);
    if (v <= 0) return 0; /* explicitly disabled */
    if (v < 400) v = 400;
    if (v > 15000) v = 15000;
    return v;
  }
  return 1800;
}

static void ag_drm_wd_write(int fd, const char * buf, size_t len) {
  size_t off = 0;
  while (off < len) {
    ssize_t w = write(fd, buf + off, len - off);
    if (w > 0) {
      off += (size_t) w;
    }
    else if (w < 0 && errno == EINTR) {
      continue;
    }
    else {
      break;
    }
  }
}

static void * ag_drm_watchdog_thread(void * arg) {
  AROMA_DRM_WATCHDOG * wd = (AROMA_DRM_WATCHDOG *) arg;
  struct timespec ts;
  clock_gettime(CLOCK_REALTIME, &ts);
  long long nsec = (long long) ts.tv_nsec + ((long long) wd->timeout_ms * 1000000LL);
  ts.tv_sec  += (time_t)(nsec / 1000000000LL);
  ts.tv_nsec  = (long)(nsec % 1000000000LL);

  pthread_mutex_lock(&wd->mtx);
  while (!wd->done) {
    int rc = pthread_cond_timedwait(&wd->cnd, &wd->mtx, &ts);
    if (rc == ETIMEDOUT) {
      break;
    }
  }
  unsigned char is_done = wd->done;
  pthread_mutex_unlock(&wd->mtx);

  if (!is_done) {
    char buf[512];
    int n = snprintf(buf, sizeof(buf),
                     "AROMA-Next DRM/KMS Watchdog Triggered\n"
                     "stage=%s\n"
                     "card=%s\n"
                     "inherited_fd=%u\n"
                     "conn_id=%u crtc_id=%u plane_id=%u\n"
                     "mode=%ux%u@%uHz fmt=0x%08x\n"
                     "atomic_mode=%u overlays=%d\n"
                     "timeout_ms=%d\n"
                     "action=exit(77) -> automatic --volkey fallback\n",
                     wd->stage, ag_drm_card_path, (unsigned) ag_drm.inherited_fd,
                     ag_drm.conn_id, ag_drm.crtc_id, ag_drm.prim_plane.plane_id,
                     ag_drm.width, ag_drm.height, ag_drm.mode.vrefresh, ag_drm.pixel_format,
                     (unsigned) wd->atomic_mode, ag_drm.extra_plane_count, wd->timeout_ms);
    if (n > 0) {
      size_t len = ((size_t) n >= sizeof(buf)) ? (sizeof(buf) - 1) : (size_t) n;
      int log_fd = open("/tmp/ani-drm.log", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
      if (log_fd >= 0) {
        ag_drm_wd_write(log_fd, buf, len);
        close(log_fd);
      }
    }
    n = snprintf(buf, sizeof(buf),
                 "aroma/e: DRM/KMS watchdog timeout (%dms) during %s on %s (conn=%u crtc=%u plane=%u %ux%u) -> exiting 77 for --volkey fallback\n",
                 wd->timeout_ms, wd->stage, ag_drm_card_path,
                 ag_drm.conn_id, ag_drm.crtc_id, ag_drm.prim_plane.plane_id,
                 ag_drm.width, ag_drm.height);
    if (n > 0) {
      size_t len = ((size_t) n >= sizeof(buf)) ? (sizeof(buf) - 1) : (size_t) n;
      ag_drm_wd_write(STDOUT_FILENO, buf, len);
    }
    ag_drm_drop_and_close_fd();
    ag_drm_restore_owner_master(1);
    a_emergency_resume_ancestors();
    _exit(77);
  }
  return NULL;
}

static void ag_drm_watchdog_begin(AROMA_DRM_WATCHDOG * wd, const char * stage, unsigned char atomic_mode) {
  memset(wd, 0, sizeof(*wd));
  wd->timeout_ms = ag_drm_watchdog_timeout_ms();
  if (wd->timeout_ms <= 0) {
    return;
  }
  snprintf(wd->stage, sizeof(wd->stage), "%s", stage ? stage : "commit");
  wd->atomic_mode = atomic_mode;
  pthread_mutex_init(&wd->mtx, NULL);
  pthread_cond_init(&wd->cnd, NULL);
  if (pthread_create(&wd->tid, NULL, ag_drm_watchdog_thread, wd) == 0) {
    wd->started = 1;
  }
  else {
    pthread_cond_destroy(&wd->cnd);
    pthread_mutex_destroy(&wd->mtx);
  }
}

static void ag_drm_watchdog_end(AROMA_DRM_WATCHDOG * wd) {
  if (!wd->started) {
    return;
  }
  pthread_mutex_lock(&wd->mtx);
  wd->done = 1;
  pthread_cond_signal(&wd->cnd);
  pthread_mutex_unlock(&wd->mtx);
  pthread_join(wd->tid, NULL);
  pthread_cond_destroy(&wd->cnd);
  pthread_mutex_destroy(&wd->mtx);
  wd->started = 0;
}

static int ag_drm_ioctl(int fd, unsigned long req, void * arg) {
  int r;
  do {
    r = ioctl(fd, req, arg);
  } while (r == -1 && (errno == EINTR || errno == EAGAIN));
  return r;
}

static uint32_t ag_drm_find_prop(int fd, uint32_t obj_id, uint32_t obj_type,
                                 const char * target_name, uint64_t * out_val) {
  struct drm_mode_obj_get_properties op;
  memset(&op, 0, sizeof(op));
  op.obj_id   = obj_id;
  op.obj_type = obj_type;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &op) != 0 || op.count_props == 0) {
    return 0;
  }

  uint32_t * props = calloc(op.count_props, sizeof(uint32_t));
  uint64_t * vals  = calloc(op.count_props, sizeof(uint64_t));
  if (!props || !vals) {
    free(props);
    free(vals);
    return 0;
  }

  op.props_ptr       = (uint64_t)(uintptr_t) props;
  op.prop_values_ptr = (uint64_t)(uintptr_t) vals;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_OBJ_GETPROPERTIES, &op) != 0) {
    free(props);
    free(vals);
    return 0;
  }

  uint32_t found_id = 0;
  uint32_t i;
  for (i = 0; i < op.count_props; i++) {
    struct drm_mode_get_property gp;
    memset(&gp, 0, sizeof(gp));
    gp.prop_id = props[i];
    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPROPERTY, &gp) == 0) {
      if (strcmp(gp.name, target_name) == 0) {
        found_id = props[i];
        if (out_val) {
          *out_val = vals[i];
        }
        break;
      }
    }
  }

  free(props);
  free(vals);
  return found_id;
}

static void ag_drm_push_prop(uint32_t * prop_ids, uint64_t * prop_vals, int * n_props,
                             int max_props, uint32_t id, uint64_t val) {
  if (id != 0 && *n_props < max_props) {
    prop_ids[*n_props]  = id;
    prop_vals[*n_props] = val;
    (*n_props)++;
  }
}

static void ag_drm_load_plane_props(int fd, uint32_t plane_id, AROMA_DRM_PLANE_SAVED * out) {
  memset(out, 0, sizeof(*out));
  out->plane_id     = plane_id;
  out->prop_fb_id   = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "FB_ID", &out->saved_fb_id);
  out->prop_crtc_id = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_ID", &out->saved_crtc_id);
  out->prop_src_x   = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_X", &out->saved_src_x);
  out->prop_src_y   = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_Y", &out->saved_src_y);
  out->prop_src_w   = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_W", &out->saved_src_w);
  out->prop_src_h   = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "SRC_H", &out->saved_src_h);
  out->prop_crtc_x  = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_X", &out->saved_crtc_x);
  out->prop_crtc_y  = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_Y", &out->saved_crtc_y);
  out->prop_crtc_w  = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_W", &out->saved_crtc_w);
  out->prop_crtc_h  = ag_drm_find_prop(fd, plane_id, DRM_MODE_OBJECT_PLANE, "CRTC_H", &out->saved_crtc_h);
}

static void ag_drm_push_saved_plane(uint32_t * prop_ids, uint64_t * prop_vals, int * n_props,
                                    int max_props, const AROMA_DRM_PLANE_SAVED * pl,
                                    uint64_t fb_id, uint32_t fallback_crtc_id,
                                    unsigned char set_geom) {
  ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_fb_id, fb_id);
  if (set_geom) {
    uint64_t crtc_val = pl->saved_crtc_id ? pl->saved_crtc_id : (uint64_t) fallback_crtc_id;
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_crtc_id, crtc_val);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_src_x, pl->saved_src_x);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_src_y, pl->saved_src_y);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_src_w, pl->saved_src_w);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_src_h, pl->saved_src_h);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_crtc_x, pl->saved_crtc_x);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_crtc_y, pl->saved_crtc_y);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_crtc_w, pl->saved_crtc_w);
    ag_drm_push_prop(prop_ids, prop_vals, n_props, max_props, pl->prop_crtc_h, pl->saved_crtc_h);
  }
}

static int ag_drm_atomic_commit_internal(uint32_t fb_id,
                                         unsigned char set_plane_geom,
                                         unsigned char include_crtc,
                                         unsigned char include_extra,
                                         unsigned char restore_saved,
                                         uint32_t flags) {
  enum { MAX_PROPS = 512 };
  uint32_t objs[4 + AROMA_DRM_MAX_EXTRA_PLANES + AROMA_DRM_MAX_TILE_PLANES];
  uint32_t cnts[4 + AROMA_DRM_MAX_EXTRA_PLANES + AROMA_DRM_MAX_TILE_PLANES];
  uint32_t prop_ids[MAX_PROPS];
  uint64_t prop_vals[MAX_PROPS];
  int n_objs  = 0;
  int n_props = 0;

  if (ag_drm.prim_plane.plane_id == 0 || ag_drm.prim_plane.prop_fb_id == 0) {
    errno = EINVAL;
    return -1;
  }

  if (include_crtc) {
    if (ag_drm.conn_prop_crtc != 0 && ag_drm.crtc_prop_active != 0 &&
        ag_drm.crtc_prop_mode_id != 0 && ag_drm.mode_blob_id != 0) {
      int sp = n_props;
      ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.conn_prop_crtc, ag_drm.crtc_id);
      objs[n_objs] = ag_drm.conn_id;
      cnts[n_objs] = (uint32_t)(n_props - sp);
      n_objs++;

      sp = n_props;
      ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.crtc_prop_active, 1);
      ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.crtc_prop_mode_id, ag_drm.mode_blob_id);
      objs[n_objs] = ag_drm.crtc_id;
      cnts[n_objs] = (uint32_t)(n_props - sp);
      n_objs++;
    }
  }

  if (include_extra) {
    int k;
    for (k = 0; k < ag_drm.extra_plane_count; k++) {
      AROMA_DRM_PLANE_SAVED * ep = &ag_drm.extra_planes[k];
      if (ep->prop_fb_id == 0 || ep->prop_crtc_id == 0) {
        continue;
      }
      int sp = n_props;
      if (restore_saved) {
        ag_drm_push_saved_plane(prop_ids, prop_vals, &n_props, MAX_PROPS,
                                ep, ep->saved_fb_id, ag_drm.crtc_id, 1);
      }
      else {
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ep->prop_fb_id, 0);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ep->prop_crtc_id, 0);
      }
      objs[n_objs] = ep->plane_id;
      cnts[n_objs] = (uint32_t)(n_props - sp);
      n_objs++;
    }
  }

  /* Primary plane properties */
  {
    int sp = n_props;
    objs[n_objs] = ag_drm.prim_plane.plane_id;
    if ((ag_drm.tile_plane_count > 0 || restore_saved) &&
        ag_drm.prim_plane.saved_crtc_w != 0 &&
        ag_drm.prim_plane.saved_crtc_h != 0) {
      ag_drm_push_saved_plane(prop_ids, prop_vals, &n_props, MAX_PROPS,
                              &ag_drm.prim_plane, fb_id, ag_drm.crtc_id, set_plane_geom);
    }
    else {
      ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_fb_id, fb_id);
      if (set_plane_geom) {
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_crtc_id, ag_drm.crtc_id);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_src_x, 0);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_src_y, 0);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_src_w, ((uint64_t) ag_drm.width) << 16);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_src_h, ((uint64_t) ag_drm.height) << 16);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_crtc_x, 0);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_crtc_y, 0);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_crtc_w, ag_drm.width);
        ag_drm_push_prop(prop_ids, prop_vals, &n_props, MAX_PROPS, ag_drm.prim_plane.prop_crtc_h, ag_drm.height);
      }
    }
    cnts[n_objs] = (uint32_t)(n_props - sp);
    n_objs++;
  }

  /* Sibling primary tile planes (e.g. Qualcomm SDE dual-pipe / split-display) */
  {
    int t;
    for (t = 0; t < ag_drm.tile_plane_count; t++) {
      const AROMA_DRM_PLANE_SAVED * tp = &ag_drm.tile_planes[t];
      if (tp->plane_id == 0 || tp->prop_fb_id == 0) {
        continue;
      }
      int sp = n_props;
      uint64_t use_fb = restore_saved ? tp->saved_fb_id : (uint64_t) fb_id;
      objs[n_objs] = tp->plane_id;
      ag_drm_push_saved_plane(prop_ids, prop_vals, &n_props, MAX_PROPS,
                              tp, use_fb, ag_drm.crtc_id, set_plane_geom);
      cnts[n_objs] = (uint32_t)(n_props - sp);
      n_objs++;
    }
  }

  struct drm_mode_atomic atom;
  memset(&atom, 0, sizeof(atom));
  atom.flags           = flags;
  atom.count_objs      = (uint32_t) n_objs;
  atom.objs_ptr        = (uint64_t)(uintptr_t) objs;
  atom.count_props_ptr = (uint64_t)(uintptr_t) cnts;
  atom.props_ptr       = (uint64_t)(uintptr_t) prop_ids;
  atom.prop_values_ptr = (uint64_t)(uintptr_t) prop_vals;

  return ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_MODE_ATOMIC, &atom);
}

static unsigned char ag_drm_alloc_buf(int fd, int idx, uint32_t pref_fmt);

static void ag_drm_destroy_bufs(int fd) {
  int i;
  for (i = 0; i < 2; i++) {
    if (ag_drm.maps[i] != NULL && ag_drm.maps[i] != MAP_FAILED && ag_drm.size > 0) {
      munmap(ag_drm.maps[i], (size_t) ag_drm.size);
    }
    ag_drm.maps[i] = NULL;
    if (ag_drm.fb_ids[i] != 0) {
      uint32_t fb_id = ag_drm.fb_ids[i];
      ag_drm_ioctl(fd, DRM_IOCTL_MODE_RMFB, &fb_id);
      ag_drm.fb_ids[i] = 0;
    }
    if (ag_drm.handles[i] != 0) {
      struct drm_mode_destroy_dumb dreq;
      memset(&dreq, 0, sizeof(dreq));
      dreq.handle = ag_drm.handles[i];
      ag_drm_ioctl(fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dreq);
      ag_drm.handles[i] = 0;
    }
  }
  ag_drm.has_buf1 = 0;
}

static uint32_t ag_drm_pick_plane_format(int fd, uint32_t plane_id, uint32_t cur_fmt) {
  struct drm_mode_get_plane p;
  memset(&p, 0, sizeof(p));
  p.plane_id = plane_id;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPLANE, &p) != 0 || p.count_format_types == 0) {
    return cur_fmt;
  }
  uint32_t * fmts = calloc(p.count_format_types, sizeof(uint32_t));
  if (!fmts) {
    return cur_fmt;
  }
  p.format_type_ptr = (uint64_t)(uintptr_t) fmts;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPLANE, &p) != 0) {
    free(fmts);
    return cur_fmt;
  }

  uint32_t j;
  for (j = 0; j < p.count_format_types; j++) {
    if (fmts[j] == cur_fmt) {
      free(fmts);
      return cur_fmt;
    }
  }

  static const uint32_t candidates[] = {
    DRM_FORMAT_XRGB8888,
    DRM_FORMAT_ARGB8888,
    DRM_FORMAT_XBGR8888,
    DRM_FORMAT_ABGR8888,
#ifdef DRM_FORMAT_RGBA8888
    DRM_FORMAT_RGBA8888,
#endif
  };
  size_t c;
  for (c = 0; c < sizeof(candidates) / sizeof(candidates[0]); c++) {
    for (j = 0; j < p.count_format_types; j++) {
      if (fmts[j] == candidates[c]) {
        free(fmts);
        return candidates[c];
      }
    }
  }

  free(fmts);
  return cur_fmt;
}

static unsigned char ag_drm_setup_atomic(uint32_t * io_fb_id) {
  int fd = ag_drm.fd;
  struct drm_set_client_cap cap;

  memset(&cap, 0, sizeof(cap));
  cap.capability = DRM_CLIENT_CAP_UNIVERSAL_PLANES;
  cap.value      = 1;
  ag_drm_ioctl(fd, DRM_IOCTL_SET_CLIENT_CAP, &cap);

  memset(&cap, 0, sizeof(cap));
  cap.capability = DRM_CLIENT_CAP_ATOMIC;
  cap.value      = 1;
  if (ag_drm_ioctl(fd, DRM_IOCTL_SET_CLIENT_CAP, &cap) != 0) {
    return 0;
  }

  struct drm_mode_get_plane_res pres;
  memset(&pres, 0, sizeof(pres));
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &pres) != 0 || pres.count_planes == 0) {
    return 0;
  }

  uint32_t * plane_ids = calloc(pres.count_planes, sizeof(uint32_t));
  if (!plane_ids) {
    return 0;
  }
  pres.plane_id_ptr = (uint64_t)(uintptr_t) plane_ids;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPLANERESOURCES, &pres) != 0) {
    free(plane_ids);
    return 0;
  }

  uint32_t i;
  uint32_t active_prim_id = 0, active_prim_fb = 0;
  uint32_t active_any_id  = 0, active_any_fb  = 0;
  uint32_t poss_prim_id   = 0, poss_prim_fb   = 0;
  memset(&ag_drm.prim_plane, 0, sizeof(ag_drm.prim_plane));
  memset(ag_drm.tile_planes, 0, sizeof(ag_drm.tile_planes));
  ag_drm.tile_plane_count  = 0;
  ag_drm.extra_plane_count = 0;

  /* Pass 1: find the plane already driving this CRTC so Qualcomm/SDE and
   * multi-primary-plane drivers don't pick an unused/incompatible SSPP plane.
   */
  for (i = 0; i < pres.count_planes; i++) {
    struct drm_mode_get_plane p;
    memset(&p, 0, sizeof(p));
    p.plane_id = plane_ids[i];
    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPLANE, &p) != 0) {
      continue;
    }

    uint64_t ptype = 0;
    ag_drm_find_prop(fd, p.plane_id, DRM_MODE_OBJECT_PLANE, "type", &ptype);
    if (p.crtc_id == ag_drm.crtc_id && p.fb_id != 0) {
      if (ptype == 1 && active_prim_id == 0) {
        active_prim_id = p.plane_id;
        active_prim_fb = p.fb_id;
      }
      else if (active_any_id == 0) {
        active_any_id = p.plane_id;
        active_any_fb = p.fb_id;
      }
    }
    if (ptype == 1 && (p.possible_crtcs & (1u << ag_drm.crtc_idx)) && poss_prim_id == 0) {
      poss_prim_id = p.plane_id;
      poss_prim_fb = p.fb_id;
    }
  }

  uint32_t chosen_prim_id = 0;
  uint32_t chosen_prim_fb = 0;
  if (active_prim_id != 0) {
    chosen_prim_id = active_prim_id;
    chosen_prim_fb = active_prim_fb;
  }
  else if (active_any_id != 0) {
    chosen_prim_id = active_any_id;
    chosen_prim_fb = active_any_fb;
  }
  else {
    chosen_prim_id = poss_prim_id;
    chosen_prim_fb = poss_prim_fb;
  }

  if (chosen_prim_id != 0) {
    ag_drm_load_plane_props(fd, chosen_prim_id, &ag_drm.prim_plane);
    if (ag_drm.prim_plane.saved_fb_id == 0 && chosen_prim_fb != 0) {
      ag_drm.prim_plane.saved_fb_id = chosen_prim_fb;
    }
  }

  /* Pass 2: separate sibling primary tile planes (dual/quad pipe split-display)
   * from independent overlay planes that should be hidden while AROMA runs.
   */
  unsigned char prim_is_tiled = (ag_drm.prim_plane.saved_crtc_w > 0 &&
                                 ag_drm.prim_plane.saved_crtc_h > 0 &&
                                 (ag_drm.prim_plane.saved_crtc_w < ag_drm.width ||
                                  ag_drm.prim_plane.saved_crtc_h < ag_drm.height));
  for (i = 0; i < pres.count_planes; i++) {
    if (plane_ids[i] == ag_drm.prim_plane.plane_id) {
      continue;
    }
    struct drm_mode_get_plane p;
    memset(&p, 0, sizeof(p));
    p.plane_id = plane_ids[i];
    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETPLANE, &p) != 0) {
      continue;
    }
    if (p.crtc_id == ag_drm.crtc_id && p.fb_id != 0) {
      AROMA_DRM_PLANE_SAVED cand;
      ag_drm_load_plane_props(fd, p.plane_id, &cand);
      if (cand.saved_fb_id == 0) {
        cand.saved_fb_id = p.fb_id;
      }
      if (!cand.prop_fb_id || !cand.prop_crtc_id) {
        continue;
      }
      uint64_t ptype = 0;
      ag_drm_find_prop(fd, p.plane_id, DRM_MODE_OBJECT_PLANE, "type", &ptype);
      unsigned char same_fb = (ag_drm.prim_plane.saved_fb_id != 0 &&
                               cand.saved_fb_id == ag_drm.prim_plane.saved_fb_id);
      unsigned char is_subrect = (cand.saved_crtc_w > 0 && cand.saved_crtc_h > 0 &&
                                  (cand.saved_crtc_w < ag_drm.width ||
                                   cand.saved_crtc_h < ag_drm.height));
      if (prim_is_tiled && (ptype == 1 || same_fb) && is_subrect &&
          ag_drm.tile_plane_count < AROMA_DRM_MAX_TILE_PLANES) {
        ag_drm.tile_planes[ag_drm.tile_plane_count++] = cand;
      }
      else if (ag_drm.extra_plane_count < AROMA_DRM_MAX_EXTRA_PLANES) {
        ag_drm.extra_planes[ag_drm.extra_plane_count++] = cand;
      }
    }
  }
  free(plane_ids);

  if (ag_drm.prim_plane.plane_id == 0) {
    fprintf(stdout, "aroma/w: DRM no suitable plane found for crtc=%u (idx=%u)\n",
            ag_drm.crtc_id, ag_drm.crtc_idx);
    return 0;
  }

  /* Ensure dumb buffer format is actually supported by the selected plane */
  uint32_t wanted_fmt = ag_drm_pick_plane_format(fd, ag_drm.prim_plane.plane_id, ag_drm.pixel_format);
  if (wanted_fmt != 0 && wanted_fmt != ag_drm.pixel_format) {
    fprintf(stdout, "aroma/s: DRM switching buffer format 0x%08x -> 0x%08x for plane=%u\n",
            ag_drm.pixel_format, wanted_fmt, ag_drm.prim_plane.plane_id);
    ag_drm_destroy_bufs(fd);
    if (!ag_drm_alloc_buf(fd, 0, wanted_fmt)) {
      return 0;
    }
    ag_drm.has_buf1  = ag_drm_alloc_buf(fd, 1, ag_drm.pixel_format);
    ag_drm.front_idx = 0;
    *io_fb_id        = ag_drm.fb_ids[0];
  }

  ag_drm.conn_prop_crtc    = ag_drm_find_prop(fd, ag_drm.conn_id, DRM_MODE_OBJECT_CONNECTOR, "CRTC_ID", NULL);
  ag_drm.crtc_prop_active  = ag_drm_find_prop(fd, ag_drm.crtc_id, DRM_MODE_OBJECT_CRTC, "ACTIVE", NULL);
  ag_drm.crtc_prop_mode_id = ag_drm_find_prop(fd, ag_drm.crtc_id, DRM_MODE_OBJECT_CRTC, "MODE_ID", NULL);

  struct drm_mode_create_blob b;
  memset(&b, 0, sizeof(b));
  b.data   = (uint64_t)(uintptr_t) &ag_drm.mode;
  b.length = sizeof(ag_drm.mode);
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_CREATEPROPBLOB, &b) == 0) {
    ag_drm.mode_blob_id = b.blob_id;
  }

  typedef struct {
    unsigned char set_geom;
    unsigned char inc_crtc;
    unsigned char inc_extra;
    uint32_t      flags;
  } AROMA_DRM_ATTEMPT;
  AROMA_DRM_ATTEMPT attempts[4];
  if ((ag_drm.inherited_fd || ag_drm.stole_master) && ag_drm.has_saved_crtc &&
      ag_drm.saved_crtc.mode_valid && ag_drm.prim_plane.saved_fb_id != 0) {
    /* Active recovery CRTC: prefer updating planes without forcing a modeset */
    attempts[0] = (AROMA_DRM_ATTEMPT){ 1, 0, 1, 0 };
    attempts[1] = (AROMA_DRM_ATTEMPT){ 1, 1, 1, DRM_MODE_ATOMIC_ALLOW_MODESET };
    attempts[2] = (AROMA_DRM_ATTEMPT){ 1, 0, 0, 0 };
    attempts[3] = (AROMA_DRM_ATTEMPT){ 0, 0, 0, 0 };
  }
  else {
    attempts[0] = (AROMA_DRM_ATTEMPT){ 1, 1, 1, DRM_MODE_ATOMIC_ALLOW_MODESET };
    attempts[1] = (AROMA_DRM_ATTEMPT){ 1, 0, 1, 0 };
    attempts[2] = (AROMA_DRM_ATTEMPT){ 1, 0, 0, 0 };
    attempts[3] = (AROMA_DRM_ATTEMPT){ 0, 0, 0, 0 };
  }
  unsigned char a;
  unsigned char ok = 0;
  for (a = 0; a < 4; a++) {
    if (attempts[a].set_geom == 0 && ag_drm.prim_plane.saved_fb_id == 0) {
      continue;
    }
    AROMA_DRM_WATCHDOG wd;
    ag_drm_watchdog_begin(&wd, "first-atomic-commit", a);
    int rc = ag_drm_atomic_commit_internal(*io_fb_id, attempts[a].set_geom, attempts[a].inc_crtc,
                                           attempts[a].inc_extra, 0, attempts[a].flags);
    int saved_err = errno;
    ag_drm_watchdog_end(&wd);
    if (rc == 0) {
      ag_drm.atomic_mode = (attempts[a].inc_crtc ? 0 :
                            (attempts[a].inc_extra ? 1 :
                             (attempts[a].set_geom ? 2 : 3)));
      ok = 1;
      break;
    }
    errno = saved_err;
    fprintf(stdout, "aroma/w: DRM Atomic commit attempt %u failed (errno=%d: %s)\n",
            a, errno, strerror(errno));
  }
  if (!ok) {
    fprintf(stdout, "aroma/w: DRM Atomic failed all attempts (plane=%u, saved_fb=%llu, tiles=%d, overlays=%d), falling back to SETCRTC\n",
            ag_drm.prim_plane.plane_id, (unsigned long long) ag_drm.prim_plane.saved_fb_id,
            ag_drm.tile_plane_count, ag_drm.extra_plane_count);
    return 0;
  }

  ag_drm.use_atomic = 1;
  fprintf(stdout, "aroma/s: DRM: Atomic KMS active (amode=%u, plane=%u, saved_fb=%llu, geom=%llu,%llu+%llux%llu, tiles=%d, overlays=%d, doublebuf=%u)\n",
          ag_drm.atomic_mode, ag_drm.prim_plane.plane_id,
          (unsigned long long) ag_drm.prim_plane.saved_fb_id,
          (unsigned long long) ag_drm.prim_plane.saved_crtc_x,
          (unsigned long long) ag_drm.prim_plane.saved_crtc_y,
          (unsigned long long) ag_drm.prim_plane.saved_crtc_w,
          (unsigned long long) ag_drm.prim_plane.saved_crtc_h,
          ag_drm.tile_plane_count, ag_drm.extra_plane_count, ag_drm.has_buf1);
  return 1;
}

static unsigned char ag_drm_alloc_buf(int fd, int idx, uint32_t pref_fmt) {
  struct drm_mode_create_dumb creq;
  memset(&creq, 0, sizeof(creq));
  creq.width  = ag_drm.width;
  creq.height = ag_drm.height;
  creq.bpp    = 32;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &creq) != 0) {
    if (idx == 0) {
      fprintf(stdout, "aroma/w: DRM CREATE_DUMB[%d] failed (errno=%d: %s)\n",
              idx, errno, strerror(errno));
    }
    return 0;
  }
  ag_drm.handles[idx] = creq.handle;
  if (idx == 0) {
    ag_drm.pitch = creq.pitch;
    ag_drm.size  = creq.size;
  }

  /* Exynos/Google Tensor (gs201) DPU defines formats in byte-order rather than
   * little-endian bit order: RGBA8888=[R,G,B,A] (0,8,16,24) and XRGB8888=[X,R,G,B] (8,16,24,0).
   */
  struct {
    uint32_t fmt;
    unsigned char r, g, b, a;
  } fmts_exynos[] = {
#ifdef DRM_FORMAT_RGBA8888
    { DRM_FORMAT_RGBA8888, 0,  8,  16, 24 },
#endif
    { DRM_FORMAT_XRGB8888, 8,  16, 24, 0  },
    { DRM_FORMAT_ARGB8888, 8,  16, 24, 0  },
    { DRM_FORMAT_ABGR8888, 0,  8,  16, 24 },
  }, fmts_std[] = {
    { DRM_FORMAT_XRGB8888, 16, 8,  0,  24 },
    { DRM_FORMAT_XBGR8888, 0,  8,  16, 24 },
    { DRM_FORMAT_ABGR8888, 0,  8,  16, 24 },
    { DRM_FORMAT_ARGB8888, 16, 8,  0,  24 },
#ifdef DRM_FORMAT_RGBA8888
    { DRM_FORMAT_RGBA8888, 24, 16, 8,  0  },
#endif
  };

  size_t count = ag_drm.is_exynos ? (sizeof(fmts_exynos) / sizeof(fmts_exynos[0]))
                                  : (sizeof(fmts_std) / sizeof(fmts_std[0]));
  unsigned char fb_ok = 0;
  size_t fi;
  for (fi = 0; fi < count; fi++) {
    uint32_t fmt      = ag_drm.is_exynos ? fmts_exynos[fi].fmt : fmts_std[fi].fmt;
    unsigned char rs  = ag_drm.is_exynos ? fmts_exynos[fi].r   : fmts_std[fi].r;
    unsigned char gs  = ag_drm.is_exynos ? fmts_exynos[fi].g   : fmts_std[fi].g;
    unsigned char bs  = ag_drm.is_exynos ? fmts_exynos[fi].b   : fmts_std[fi].b;
    unsigned char as  = ag_drm.is_exynos ? fmts_exynos[fi].a   : fmts_std[fi].a;

    if (pref_fmt != 0 && fmt != pref_fmt) {
      continue;
    }
    struct drm_mode_fb_cmd2 fb2;
    memset(&fb2, 0, sizeof(fb2));
    fb2.width        = ag_drm.width;
    fb2.height       = ag_drm.height;
    fb2.pixel_format = fmt;
    fb2.handles[0]   = ag_drm.handles[idx];
    fb2.pitches[0]   = creq.pitch;
    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_ADDFB2, &fb2) == 0) {
      ag_drm.fb_ids[idx] = fb2.fb_id;
      if (idx == 0) {
        ag_drm.pixel_format = fmt;
        ag_drm.r_shift      = rs;
        ag_drm.g_shift      = gs;
        ag_drm.b_shift      = bs;
        ag_drm.a_shift      = as;
      }
      fb_ok = 1;
      break;
    }
  }
  if (!fb_ok && pref_fmt == 0) {
    struct drm_mode_fb_cmd fbreq;
    memset(&fbreq, 0, sizeof(fbreq));
    fbreq.width  = ag_drm.width;
    fbreq.height = ag_drm.height;
    fbreq.pitch  = creq.pitch;
    fbreq.bpp    = 32;
    fbreq.depth  = 24;
    fbreq.handle = ag_drm.handles[idx];
    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_ADDFB, &fbreq) == 0) {
      ag_drm.fb_ids[idx]  = fbreq.fb_id;
      ag_drm.pixel_format = 0;
      ag_drm.r_shift      = 16;
      ag_drm.g_shift      = 8;
      ag_drm.b_shift      = 0;
      ag_drm.a_shift      = 24;
      fb_ok = 1;
    }
  }
  if (!fb_ok) {
    if (idx == 0) {
      fprintf(stdout, "aroma/w: DRM ADDFB/ADDFB2 failed (errno=%d: %s)\n", errno, strerror(errno));
    }
    return 0;
  }

  struct drm_mode_map_dumb mreq;
  memset(&mreq, 0, sizeof(mreq));
  mreq.handle = ag_drm.handles[idx];
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &mreq) != 0) {
    if (idx == 0) {
      fprintf(stdout, "aroma/w: DRM MAP_DUMB[%d] failed (errno=%d: %s)\n", idx, errno, strerror(errno));
    }
    return 0;
  }

  ag_drm.maps[idx] = (unsigned char *) mmap(0, (size_t) creq.size, PROT_READ | PROT_WRITE,
                                            MAP_SHARED, fd, (off_t) mreq.offset);
  if (ag_drm.maps[idx] == MAP_FAILED) {
    ag_drm.maps[idx] = NULL;
    if (idx == 0) {
      fprintf(stdout, "aroma/w: DRM mmap[%d] failed (errno=%d: %s)\n", idx, errno, strerror(errno));
    }
    return 0;
  }
  memset(ag_drm.maps[idx], 0, (size_t) creq.size);
  return 1;
}

/* Fallback for AOSP/LineageOS recovery when recovery holds DRM master */

static void ag_drm_wait_pid_stopped(pid_t pid, int max_ms) {
  char tdir_path[64];
  snprintf(tdir_path, sizeof(tdir_path), "/proc/%d/task", (int) pid);
  int elapsed = 0;
  while (elapsed < max_ms) {
    DIR * d = opendir(tdir_path);
    if (!d) {
      return;
    }
    unsigned char all_stopped = 1;
    struct dirent * de;
    while ((de = readdir(d)) != NULL) {
      if (de->d_name[0] < '0' || de->d_name[0] > '9') {
        continue;
      }
      char st_path[96], buf[512];
      snprintf(st_path, sizeof(st_path), "/proc/%d/task/%s/stat", (int) pid, de->d_name);
      FILE * fp = fopen(st_path, "r");
      if (!fp) {
        continue;
      }
      if (fgets(buf, sizeof(buf), fp)) {
        char * rp = strrchr(buf, ')');
        if (rp && rp[1] == ' ' && rp[2] != '\0') {
          char st_ch = rp[2];
          if (st_ch != 'T' && st_ch != 't' && st_ch != 'Z' && st_ch != 'X') {
            all_stopped = 0;
          }
        }
      }
      fclose(fp);
      if (!all_stopped) {
        break;
      }
    }
    closedir(d);
    if (all_stopped) {
      return;
    }
    usleep(1000);
    elapsed++;
  }
}

static unsigned char ag_drm_is_erestart(long r0) {
  return (r0 == -512L || r0 == -513L || r0 == -514L || r0 == -516L);
}

static int ag_drm_waitpid_timeout(pid_t tid, int * out_st, int max_ms) {
  int elapsed_us = 0;
  int limit_us   = max_ms * 1000;
  while (1) {
    int st = 0;
    pid_t w = waitpid(tid, &st, __WALL | WNOHANG);
    if (w == tid) {
      if (out_st) {
        *out_st = st;
      }
      return 0;
    }
    if (w < 0) {
      if (errno == EINTR) {
        continue;
      }
      return -1;
    }
    if (elapsed_us >= limit_us) {
      errno = ETIMEDOUT;
      return -1;
    }
    struct timespec ts;
    ts.tv_sec  = 0;
    ts.tv_nsec = 100000L;
    nanosleep(&ts, NULL);
    elapsed_us += 100;
  }
}

static int ag_drm_wait_syscall_stop(pid_t tid) {
  int st = 0;
  int guard = 0;
  while (guard++ < 64) {
    if (ag_drm_waitpid_timeout(tid, &st, 150) != 0) {
      return -1;
    }
    if (WIFSTOPPED(st) && WSTOPSIG(st) == (SIGTRAP | 0x80)) {
      return 0;
    }
    if (!WIFSTOPPED(st)) {
      return -1;
    }
    int sig = WSTOPSIG(st);
    if (sig == SIGSTOP || sig == SIGTRAP) {
      sig = 0;
    }
    if (ptrace(PTRACE_SYSCALL, tid, NULL, (void *)(uintptr_t) sig) != 0) {
      return -1;
    }
  }
  return -1;
}

#if defined(__aarch64__) || defined(__arm__) || defined(__x86_64__)
static unsigned long ag_drm_scan_svc_in_maps(pid_t pid, unsigned char prefer_libc_vdso) {
  char maps_path[64], mem_path[64];
  snprintf(maps_path, sizeof(maps_path), "/proc/%d/maps", (int) pid);
  snprintf(mem_path, sizeof(mem_path), "/proc/%d/mem", (int) pid);
  FILE * fp = fopen(maps_path, "r");
  if (!fp) {
    return 0;
  }
  int mem_fd = open(mem_path, O_RDONLY | O_CLOEXEC);
  if (mem_fd < 0) {
    fclose(fp);
    return 0;
  }

  char line[512];
  unsigned long found = 0;
  while (!found && fgets(line, sizeof(line), fp)) {
    unsigned long start = 0, end = 0;
    char perms[8] = {0};
    if (sscanf(line, "%lx-%lx %7s", &start, &end, perms) != 3) {
      continue;
    }
    if (perms[0] != 'r' || perms[2] != 'x') {
      continue;
    }
    if (prefer_libc_vdso && !strstr(line, "libc.so") && !strstr(line, "[vdso]")) {
      continue;
    }
    unsigned char buf[4096];
    unsigned long addr;
    for (addr = start; addr < end && !found; addr += sizeof(buf)) {
      size_t chunk = ((end - addr) > sizeof(buf)) ? sizeof(buf) : (size_t)(end - addr);
      ssize_t n = pread(mem_fd, buf, chunk, (off_t) addr);
      if (n < 4) {
        break;
      }
#ifdef __x86_64__
      ssize_t off;
      for (off = 0; off + 2 <= n; off++) {
        if (buf[off] == 0x0f && buf[off + 1] == 0x05) {
          found = addr + (unsigned long) off;
          break;
        }
      }
#else
      ssize_t off;
      for (off = 0; off + 4 <= n; off += 4) {
        uint32_t insn;
        memcpy(&insn, buf + off, 4);
#ifdef __aarch64__
        if (insn == 0xd4000001U) {
#else
        if (insn == 0xef000000U) {
#endif
          found = addr + (unsigned long) off;
          break;
        }
      }
#endif
    }
  }
  close(mem_fd);
  fclose(fp);
  return found;
}

static unsigned long ag_drm_find_svc_gadget(pid_t pid) {
  unsigned long pc = ag_drm_scan_svc_in_maps(pid, 1);
  return pc ? pc : ag_drm_scan_svc_in_maps(pid, 0);
}
#endif

static int ag_drm_ptrace_attach(pid_t tid, int detach_sig) {
  if (ptrace(PTRACE_ATTACH, tid, NULL, NULL) != 0) {
    return -1;
  }
  int st = 0;
  if (ag_drm_waitpid_timeout(tid, &st, 150) != 0) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }
  if (!WIFSTOPPED(st)) {
    return -1;
  }
  ptrace(PTRACE_SETOPTIONS, tid, NULL, (void *)(uintptr_t) PTRACE_O_TRACESYSGOOD);
  return 0;
}

static int ag_drm_ptrace_step(pid_t tid) {
  if (ptrace(PTRACE_SYSCALL, tid, NULL, NULL) != 0) {
    return -1;
  }
  return ag_drm_wait_syscall_stop(tid);
}

#if defined(__aarch64__)
#ifndef NT_PRSTATUS
#define NT_PRSTATUS 1
#endif
#ifndef NT_ARM_SYSTEM_CALL
#define NT_ARM_SYSTEM_CALL 0x404
#endif

typedef struct {
  uint64_t regs[31];
  uint64_t sp;
  uint64_t pc;
  uint64_t pstate;
} ag_arm64_pt_regs;

static int ag_drm_arm64_get_regs(pid_t tid, ag_arm64_pt_regs * r, int * sysno) {
  struct iovec iov = { r, sizeof(*r) };
  if (ptrace(PTRACE_GETREGSET, tid, (void *)(uintptr_t) NT_PRSTATUS, &iov) != 0) {
    return -1;
  }
  struct iovec siov = { sysno, sizeof(*sysno) };
  if (ptrace(PTRACE_GETREGSET, tid, (void *)(uintptr_t) NT_ARM_SYSTEM_CALL, &siov) != 0) {
    return -1;
  }
  return 0;
}

static int ag_drm_arm64_set_regs(pid_t tid, const ag_arm64_pt_regs * r, int sysno) {
  struct iovec iov = { (void *) r, sizeof(*r) };
  if (ptrace(PTRACE_SETREGSET, tid, (void *)(uintptr_t) NT_PRSTATUS, &iov) != 0) {
    return -1;
  }
  struct iovec siov = { &sysno, sizeof(sysno) };
  if (ptrace(PTRACE_SETREGSET, tid, (void *)(uintptr_t) NT_ARM_SYSTEM_CALL, &siov) != 0) {
    return -1;
  }
  return 0;
}

static int ag_drm_remote_ioctl_tid(pid_t pid, pid_t tid, unsigned long * io_svc_pc,
                                   int target_fd, unsigned long req, unsigned long arg,
                                   int64_t * out_ret, int detach_sig) {
  if (ag_drm_ptrace_attach(tid, detach_sig) != 0) {
    return -1;
  }

  ag_arm64_pt_regs orig_regs;
  int orig_sysno = -1;
  if (ag_drm_arm64_get_regs(tid, &orig_regs, &orig_sysno) != 0) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }

  /* Unwind blocked ERESTART syscall so the kernel replays it cleanly on detach */
  if (orig_sysno >= 0 && ag_drm_is_erestart((long)(int64_t) orig_regs.regs[0])) {
    if (ag_drm_ptrace_step(tid) != 0) {
      ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
      return -1;
    }
    ag_arm64_pt_regs enter_regs;
    int enter_sysno = -1;
    if (ag_drm_arm64_get_regs(tid, &enter_regs, &enter_sysno) != 0) {
      ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
      return -1;
    }
    ag_arm64_pt_regs call_regs = enter_regs;
    call_regs.regs[0] = (uint64_t)(int64_t) target_fd;
    call_regs.regs[1] = (uint64_t) req;
    call_regs.regs[2] = (uint64_t) arg;
    call_regs.regs[8] = (uint64_t) SYS_ioctl;

    int rc = -1;
    if (ag_drm_arm64_set_regs(tid, &call_regs, SYS_ioctl) == 0 &&
        ag_drm_ptrace_step(tid) == 0) {
      ag_arm64_pt_regs exit_regs;
      int exit_sysno = -1;
      if (ag_drm_arm64_get_regs(tid, &exit_regs, &exit_sysno) == 0) {
        *out_ret = (int64_t) exit_regs.regs[0];
        rc = 0;
      }
    }
    enter_regs.pc -= 4;
    enter_regs.regs[8] = (uint64_t) enter_sysno;
    ag_drm_arm64_set_regs(tid, &enter_regs, -1);
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return rc;
  }

  unsigned long svc_pc = (io_svc_pc && *io_svc_pc) ? *io_svc_pc : ag_drm_find_svc_gadget(pid);
  if (!svc_pc) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }
  if (io_svc_pc) {
    *io_svc_pc = svc_pc;
  }
  ag_arm64_pt_regs call_regs = orig_regs;
  call_regs.pc      = (uint64_t) svc_pc;
  call_regs.regs[0] = (uint64_t)(int64_t) target_fd;
  call_regs.regs[1] = (uint64_t) req;
  call_regs.regs[2] = (uint64_t) arg;
  call_regs.regs[8] = (uint64_t) SYS_ioctl;

  int rc = -1;
  if (ag_drm_arm64_set_regs(tid, &call_regs, -1) == 0 &&
      ag_drm_ptrace_step(tid) == 0 &&
      ag_drm_ptrace_step(tid) == 0) {
    ag_arm64_pt_regs exit_regs;
    int exit_sysno = -1;
    if (ag_drm_arm64_get_regs(tid, &exit_regs, &exit_sysno) == 0) {
      *out_ret = (int64_t) exit_regs.regs[0];
      rc = 0;
    }
  }
  ag_drm_arm64_set_regs(tid, &orig_regs, orig_sysno);
  ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
  return rc;
}
#elif defined(__arm__)
#ifndef PTRACE_GETREGS
#define PTRACE_GETREGS 12
#endif
#ifndef PTRACE_SETREGS
#define PTRACE_SETREGS 13
#endif
#ifndef PTRACE_SET_SYSCALL
#define PTRACE_SET_SYSCALL 23
#endif

static int ag_drm_remote_ioctl_tid(pid_t pid, pid_t tid, unsigned long * io_svc_pc,
                                   int target_fd, unsigned long req, unsigned long arg,
                                   int64_t * out_ret, int detach_sig) {
  if (ag_drm_ptrace_attach(tid, detach_sig) != 0) {
    return -1;
  }

  unsigned long orig_regs[18];
  if (ptrace(PTRACE_GETREGS, tid, NULL, orig_regs) != 0) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }
  if (ag_drm_is_erestart((long) orig_regs[0])) {
    if (ag_drm_ptrace_step(tid) != 0) {
      ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
      return -1;
    }
    unsigned long enter_regs[18];
    if (ptrace(PTRACE_GETREGS, tid, NULL, enter_regs) != 0) {
      ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
      return -1;
    }
    unsigned long saved_sysno = enter_regs[7];
    unsigned long call_regs[18];
    memcpy(call_regs, enter_regs, sizeof(call_regs));
    call_regs[0] = (unsigned long) target_fd;
    call_regs[1] = req;
    call_regs[2] = arg;
    call_regs[7] = (unsigned long) SYS_ioctl;

    int rc = -1;
    if (ptrace(PTRACE_SETREGS, tid, NULL, call_regs) == 0 &&
        ptrace(PTRACE_SET_SYSCALL, tid, NULL, (void *)(uintptr_t) SYS_ioctl) == 0 &&
        ag_drm_ptrace_step(tid) == 0) {
      unsigned long exit_regs[18];
      if (ptrace(PTRACE_GETREGS, tid, NULL, exit_regs) == 0) {
        *out_ret = (int64_t)(long) exit_regs[0];
        rc = 0;
      }
    }
    enter_regs[15] -= (enter_regs[16] & 0x20UL) ? 2UL : 4UL;
    enter_regs[7] = saved_sysno;
    ptrace(PTRACE_SETREGS, tid, NULL, enter_regs);
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return rc;
  }

  unsigned long svc_pc = (io_svc_pc && *io_svc_pc) ? *io_svc_pc : ag_drm_find_svc_gadget(pid);
  if (!svc_pc) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }
  if (io_svc_pc) {
    *io_svc_pc = svc_pc;
  }
  unsigned long call_regs[18];
  memcpy(call_regs, orig_regs, sizeof(call_regs));
  call_regs[15] = svc_pc;
  call_regs[16] &= ~0x20UL; /* ARM mode for 32-bit svc #0 gadget */
  call_regs[0] = (unsigned long) target_fd;
  call_regs[1] = req;
  call_regs[2] = arg;
  call_regs[7] = (unsigned long) SYS_ioctl;

  int rc = -1;
  if (ptrace(PTRACE_SETREGS, tid, NULL, call_regs) == 0 &&
      ag_drm_ptrace_step(tid) == 0 &&
      ag_drm_ptrace_step(tid) == 0) {
    unsigned long exit_regs[18];
    if (ptrace(PTRACE_GETREGS, tid, NULL, exit_regs) == 0) {
      *out_ret = (int64_t)(long) exit_regs[0];
      rc = 0;
    }
  }
  ptrace(PTRACE_SETREGS, tid, NULL, orig_regs);
  ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
  return rc;
}
#elif defined(__x86_64__)
static int ag_drm_remote_ioctl_tid(pid_t pid, pid_t tid, unsigned long * io_svc_pc,
                                   int target_fd, unsigned long req, unsigned long arg,
                                   int64_t * out_ret, int detach_sig) {
  if (ag_drm_ptrace_attach(tid, detach_sig) != 0) {
    return -1;
  }

  struct user_regs_struct orig_regs;
  if (ptrace(PTRACE_GETREGS, tid, NULL, &orig_regs) != 0) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }
  if ((long) orig_regs.orig_rax >= 0 && ag_drm_is_erestart((long) orig_regs.rax)) {
    if (ag_drm_ptrace_step(tid) != 0) {
      ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
      return -1;
    }
    struct user_regs_struct enter_regs, call_regs, exit_regs;
    if (ptrace(PTRACE_GETREGS, tid, NULL, &enter_regs) != 0) {
      ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
      return -1;
    }
    call_regs = enter_regs;
    call_regs.orig_rax = (unsigned long long) SYS_ioctl;
    call_regs.rax      = (unsigned long long) SYS_ioctl;
    call_regs.rdi      = (unsigned long long)(long long) target_fd;
    call_regs.rsi      = (unsigned long long) req;
    call_regs.rdx      = (unsigned long long) arg;

    int rc = -1;
    if (ptrace(PTRACE_SETREGS, tid, NULL, &call_regs) == 0 &&
        ag_drm_ptrace_step(tid) == 0 &&
        ptrace(PTRACE_GETREGS, tid, NULL, &exit_regs) == 0) {
      *out_ret = (int64_t)(long long) exit_regs.rax;
      rc = 0;
    }
    enter_regs.rip -= 2;
    enter_regs.rax = enter_regs.orig_rax;
    ptrace(PTRACE_SETREGS, tid, NULL, &enter_regs);
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return rc;
  }

  unsigned long svc_pc = (io_svc_pc && *io_svc_pc) ? *io_svc_pc : ag_drm_find_svc_gadget(pid);
  if (!svc_pc) {
    ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
    return -1;
  }
  if (io_svc_pc) {
    *io_svc_pc = svc_pc;
  }
  struct user_regs_struct call_regs = orig_regs, exit_regs;
  call_regs.rip = (unsigned long long) svc_pc;
  call_regs.rax = (unsigned long long) SYS_ioctl;
  call_regs.rdi = (unsigned long long)(long long) target_fd;
  call_regs.rsi = (unsigned long long) req;
  call_regs.rdx = (unsigned long long) arg;

  int rc = -1;
  if (ptrace(PTRACE_SETREGS, tid, NULL, &call_regs) == 0 &&
      ag_drm_ptrace_step(tid) == 0 &&
      ag_drm_ptrace_step(tid) == 0 &&
      ptrace(PTRACE_GETREGS, tid, NULL, &exit_regs) == 0) {
    *out_ret = (int64_t)(long long) exit_regs.rax;
    rc = 0;
  }
  ptrace(PTRACE_SETREGS, tid, NULL, &orig_regs);
  ptrace(PTRACE_DETACH, tid, NULL, (void *)(uintptr_t) detach_sig);
  return rc;
}
#else
static int ag_drm_remote_ioctl_tid(pid_t pid, pid_t tid, unsigned long * io_svc_pc,
                                   int target_fd, unsigned long req, unsigned long arg,
                                   int64_t * out_ret, int detach_sig) {
  (void) pid; (void) tid; (void) io_svc_pc; (void) target_fd; (void) req; (void) arg; (void) out_ret; (void) detach_sig;
  return -1;
}
#endif

static int ag_drm_remote_ioctl(pid_t pid, unsigned long * io_svc_pc, int target_fd, unsigned long req,
                               unsigned long arg, int64_t * out_ret, pid_t * out_tid, int detach_sig) {
  unsigned long local_svc_pc = io_svc_pc ? *io_svc_pc : 0;
  if (ag_drm_remote_ioctl_tid(pid, pid, &local_svc_pc, target_fd, req, arg, out_ret, detach_sig) == 0) {
    if (io_svc_pc && local_svc_pc) *io_svc_pc = local_svc_pc;
    if (out_tid) *out_tid = pid;
    return 0;
  }
  char tdir_path[64];
  snprintf(tdir_path, sizeof(tdir_path), "/proc/%d/task", (int) pid);
  DIR * d = opendir(tdir_path);
  if (!d) {
    return -1;
  }
  struct dirent * de;
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] < '0' || de->d_name[0] > '9') {
      continue;
    }
    pid_t tid = (pid_t) atoi(de->d_name);
    if (tid <= 1 || tid == pid) {
      continue;
    }
    if (ag_drm_remote_ioctl_tid(pid, tid, &local_svc_pc, target_fd, req, arg, out_ret, detach_sig) == 0) {
      if (io_svc_pc && local_svc_pc) *io_svc_pc = local_svc_pc;
      if (out_tid) *out_tid = tid;
      closedir(d);
      return 0;
    }
  }
  closedir(d);
  return -1;
}

static unsigned char ag_drm_comm_is_blocked(pid_t pid, char * comm_out, size_t comm_sz) {
  char path[64];
  comm_out[0] = '\0';
  snprintf(path, sizeof(path), "/proc/%d/comm", (int) pid);
  FILE * fp = fopen(path, "r");
  if (!fp) {
    return 1;
  }
  if (fgets(comm_out, (int) comm_sz, fp)) {
    size_t len = strlen(comm_out);
    while (len > 0 && (comm_out[len - 1] == '\n' || comm_out[len - 1] == '\r')) {
      comm_out[--len] = '\0';
    }
  }
  fclose(fp);
  if (comm_out[0] == '\0') {
    return 1;
  }
  if (strcmp(comm_out, "init") == 0 ||
      strcmp(comm_out, "adbd") == 0 ||
      strcmp(comm_out, "surfaceflinger") == 0 ||
      strstr(comm_out, "composer") != NULL) {
    return 1;
  }
  return 0;
}

static unsigned char ag_drm_try_steal_from_pid(int our_fd, pid_t pid, const char * card_path) {
  char comm[64];
  if (ag_drm_comm_is_blocked(pid, comm, sizeof(comm))) {
    return 0;
  }

  char fddir[64];
  snprintf(fddir, sizeof(fddir), "/proc/%d/fd", (int) pid);
  DIR * d = opendir(fddir);
  if (!d) {
    return 0;
  }

  int cand_fds[16];
  int n_cands = 0;
  struct dirent * de;
  while ((de = readdir(d)) != NULL && n_cands < 16) {
    if (de->d_name[0] < '0' || de->d_name[0] > '9') {
      continue;
    }
    char lp[96], target[128];
    snprintf(lp, sizeof(lp), "/proc/%d/fd/%s", (int) pid, de->d_name);
    ssize_t len = readlink(lp, target, sizeof(target) - 1);
    if (len > 0) {
      target[len] = '\0';
      if (strcmp(target, card_path) == 0) {
        cand_fds[n_cands++] = atoi(de->d_name);
      }
    }
  }
  closedir(d);

  if (n_cands == 0) {
    return 0;
  }

  unsigned char we_paused = 0;
  if (!a_is_paused_pid((int) pid)) {
    if (kill(pid, SIGSTOP) == 0) {
      we_paused = 1;
    }
  }
  if (we_paused || a_is_paused_pid((int) pid)) {
    ag_drm_wait_pid_stopped(pid, 50);
  }

  int i;
  for (i = 0; i < n_cands; i++) {
    int target_fd = cand_fds[i];

    /* Method 1: Linux 5.6+ pidfd_getfd (no ptrace needed) */
    int pidfd = (int) syscall(__NR_pidfd_open, pid, 0);
    if (pidfd >= 0) {
      int dup_fd = (int) syscall(__NR_pidfd_getfd, pidfd, target_fd, 0);
      close(pidfd);
      if (dup_fd >= 0) {
        if (ag_drm_ioctl(dup_fd, DRM_IOCTL_DROP_MASTER, NULL) == 0) {
          if (ag_drm_ioctl(our_fd, DRM_IOCTL_SET_MASTER, NULL) == 0) {
            ag_drm.master_owner_pid    = pid;
            ag_drm.master_owner_fd     = target_fd;
            ag_drm.master_owner_dup_fd = dup_fd;
            ag_drm.stole_master        = 1;
            ag_drm.self_paused_owner   = we_paused;
            fprintf(stdout, "aroma/s: DRM: Acquired master from pid=%d (%s fd=%d) via pidfd_getfd\n",
                    (int) pid, comm, target_fd);
            return 1;
          }
          ag_drm_ioctl(dup_fd, DRM_IOCTL_SET_MASTER, NULL);
        }
        close(dup_fd);
      }
    }

    /* Method 2: ptrace ioctl(DROP_MASTER) for Linux < 5.6 (e.g. 4.14/4.19/5.4) */
    int64_t rret = -1;
    pid_t used_tid = 0;
    unsigned long svc_pc = 0;
    if (ag_drm_remote_ioctl(pid, &svc_pc, target_fd, DRM_IOCTL_DROP_MASTER, 0, &rret, &used_tid, SIGSTOP) == 0 && rret == 0) {
      if (ag_drm_ioctl(our_fd, DRM_IOCTL_SET_MASTER, NULL) == 0) {
        ag_drm.master_owner_pid    = pid;
        ag_drm.master_owner_tid    = used_tid;
#if defined(__aarch64__) || defined(__arm__) || defined(__x86_64__)
        ag_drm.master_owner_svc_pc = svc_pc ? svc_pc : ag_drm_find_svc_gadget(pid);
#endif
        ag_drm.master_owner_fd     = target_fd;
        ag_drm.master_owner_dup_fd = -1;
        ag_drm.stole_master        = 1;
        ag_drm.self_paused_owner   = we_paused;
        fprintf(stdout, "aroma/s: DRM: Acquired master from pid=%d (%s fd=%d) via ptrace\n",
                (int) pid, comm, target_fd);
        return 1;
      }
      ag_drm_remote_ioctl(pid, &svc_pc, target_fd, DRM_IOCTL_SET_MASTER, 0, &rret, NULL, we_paused ? 0 : SIGSTOP);
    }
  }

  if (we_paused) {
    kill(pid, SIGCONT);
  }
  return 0;
}

static unsigned char ag_drm_acquire_master(int our_fd, const char * card_path) {
  if (ag_android_is_booted_env()) {
    return 0;
  }
  const char * no_steal = getenv("AROMA_DRM_NO_STEAL");
  if (no_steal && strcmp(no_steal, "1") == 0) {
    return 0;
  }

  pid_t self_pid = getpid();
  pid_t anc[8];
  int n_anc = 0;
  pid_t cur = getppid();
  while (cur > 1 && n_anc < 8) {
    anc[n_anc++] = cur;
    if (ag_drm_try_steal_from_pid(our_fd, cur, card_path)) {
      return 1;
    }
    char st_path[64], buf[512];
    snprintf(st_path, sizeof(st_path), "/proc/%d/stat", (int) cur);
    FILE * fp = fopen(st_path, "r");
    pid_t next_ppid = 0;
    if (fp) {
      if (fgets(buf, sizeof(buf), fp)) {
        char * rp = strrchr(buf, ')');
        if (rp && rp[1] == ' ' && rp[2] != '\0') {
          int p = 0;
          if (sscanf(rp + 2, "%*c %d", &p) == 1) {
            next_ppid = (pid_t) p;
          }
        }
      }
      fclose(fp);
    }
    if (next_ppid <= 1 || next_ppid == cur) {
      break;
    }
    cur = next_ppid;
  }

  DIR * pd = opendir("/proc");
  if (!pd) {
    return 0;
  }
  struct dirent * de;
  while ((de = readdir(pd)) != NULL) {
    if (de->d_name[0] < '0' || de->d_name[0] > '9') {
      continue;
    }
    pid_t pid = (pid_t) atoi(de->d_name);
    if (pid <= 1 || pid == self_pid) {
      continue;
    }
    int k;
    unsigned char seen = 0;
    for (k = 0; k < n_anc; k++) {
      if (anc[k] == pid) {
        seen = 1;
        break;
      }
    }
    if (seen) {
      continue;
    }
    if (ag_drm_try_steal_from_pid(our_fd, pid, card_path)) {
      closedir(pd);
      return 1;
    }
  }
  closedir(pd);
  return 0;
}

static void ag_drm_drop_and_close_fd(void) {
  if (ag_drm.fd < 0) {
    return;
  }
  if (!ag_drm.inherited_fd) {
    if (ag_drm.is_master) {
      ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_DROP_MASTER, NULL);
    }
    close(ag_drm.fd);
  }
  ag_drm.is_master = 0;
  ag_drm.fd        = -1;
}

static void ag_drm_restore_owner_master(unsigned char signal_safe) {
  if (!ag_drm.stole_master || ag_drm.master_owner_pid <= 0 || ag_drm.master_owner_fd < 0) {
    return;
  }
  if (ag_drm.master_owner_dup_fd >= 0) {
    ag_drm_ioctl(ag_drm.master_owner_dup_fd, DRM_IOCTL_SET_MASTER, NULL);
    close(ag_drm.master_owner_dup_fd);
    ag_drm.master_owner_dup_fd = -1;
  }
  else if (ag_drm.master_owner_tid > 0 && ag_drm.master_owner_svc_pc != 0) {
    int64_t rret = -1;
    ag_drm_remote_ioctl_tid(ag_drm.master_owner_pid, ag_drm.master_owner_tid,
                            &ag_drm.master_owner_svc_pc, ag_drm.master_owner_fd,
                            DRM_IOCTL_SET_MASTER, 0, &rret, 0);
  }
  else if (!signal_safe) {
    int64_t rret = -1;
    ag_drm_remote_ioctl(ag_drm.master_owner_pid, &ag_drm.master_owner_svc_pc,
                        ag_drm.master_owner_fd, DRM_IOCTL_SET_MASTER, 0, &rret, NULL, 0);
  }
  if (ag_drm.self_paused_owner) {
    kill(ag_drm.master_owner_pid, SIGCONT);
    ag_drm.self_paused_owner = 0;
  }
  ag_drm.stole_master        = 0;
  ag_drm.master_owner_pid    = 0;
  ag_drm.master_owner_tid    = 0;
  ag_drm.master_owner_svc_pc = 0;
  ag_drm.master_owner_fd     = -1;
}

static void ag_drm_restore_scanout(unsigned char log_errors) {
  unsigned char restored = 0;

  if (ag_drm.use_atomic && ag_drm.prim_plane.saved_fb_id != 0) {
    uint32_t saved_fb = (uint32_t) ag_drm.prim_plane.saved_fb_id;
    unsigned char s_geom  = (ag_drm.atomic_mode <= 2) ? 1 : 0;
    unsigned char s_crtc  = (ag_drm.atomic_mode == 0) ? 1 : 0;
    unsigned char s_extra = (ag_drm.atomic_mode <= 1) ? 1 : 0;
    uint32_t      s_flags = (ag_drm.atomic_mode == 0) ? DRM_MODE_ATOMIC_ALLOW_MODESET : 0;
    if (ag_drm_atomic_commit_internal(saved_fb, s_geom, s_crtc, s_extra, 1, s_flags) == 0) {
      restored = 1;
    }
    else {
      if (log_errors) {
        fprintf(stdout, "aroma/w: DRM restore atomic commit (amode=%u) failed (errno=%d: %s)\n",
                ag_drm.atomic_mode, errno, strerror(errno));
      }
      if (ag_drm_atomic_commit_internal(saved_fb, 1, 0, 1, 1, 0) == 0 ||
          ag_drm_atomic_commit_internal(saved_fb, 1, 1, 1, 1, DRM_MODE_ATOMIC_ALLOW_MODESET) == 0 ||
          ag_drm_atomic_commit_internal(saved_fb, 1, 0, 0, 1, 0) == 0 ||
          ag_drm_atomic_commit_internal(saved_fb, 1, 1, 0, 1, DRM_MODE_ATOMIC_ALLOW_MODESET) == 0 ||
          ag_drm_atomic_commit_internal(saved_fb, 0, 0, 0, 1, 0) == 0 ||
          ag_drm_atomic_commit_internal(saved_fb, 0, 0, 0, 1, DRM_MODE_ATOMIC_ALLOW_MODESET) == 0) {
        restored = 1;
      }
      else if (log_errors) {
        fprintf(stdout, "aroma/w: DRM restore atomic commit failed (errno=%d: %s)\n",
                errno, strerror(errno));
      }
    }
  }

  if (!restored && ag_drm.has_saved_crtc && ag_drm.is_master && ag_drm.saved_crtc.fb_id != 0) {
    if (!ag_drm.saved_crtc.mode_valid && ag_drm.mode.hdisplay > 0 && ag_drm.mode.vdisplay > 0) {
      ag_drm.saved_crtc.mode       = ag_drm.mode;
      ag_drm.saved_crtc.mode_valid = 1;
    }
    ag_drm.saved_crtc.set_connectors_ptr = (uint64_t)(uintptr_t) &ag_drm.conn_id;
    ag_drm.saved_crtc.count_connectors   = 1;
    ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_MODE_SETCRTC, &ag_drm.saved_crtc);
  }
}

static void ag_drm_release_handles(void) {
  int i;
  if (ag_drm.mode_blob_id != 0) {
    struct drm_mode_destroy_blob db;
    memset(&db, 0, sizeof(db));
    db.blob_id = ag_drm.mode_blob_id;
    ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_MODE_DESTROYPROPBLOB, &db);
    ag_drm.mode_blob_id = 0;
  }
  for (i = 0; i < 2; i++) {
    if (ag_drm.fb_ids[i] != 0) {
      uint32_t fb_id = ag_drm.fb_ids[i];
      ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_MODE_RMFB, &fb_id);
      ag_drm.fb_ids[i] = 0;
    }
    if (ag_drm.handles[i] != 0) {
      struct drm_mode_destroy_dumb dreq;
      memset(&dreq, 0, sizeof(dreq));
      dreq.handle = ag_drm.handles[i];
      ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dreq);
      ag_drm.handles[i] = 0;
    }
  }
}

static void ag_drm_free_ctx(void) {
  int i;
  for (i = 0; i < 2; i++) {
    if (ag_drm.maps[i] != NULL && ag_drm.maps[i] != MAP_FAILED && ag_drm.size > 0) {
      munmap(ag_drm.maps[i], (size_t) ag_drm.size);
    }
    ag_drm.maps[i] = NULL;
  }

  if (ag_drm.fd >= 0) {
    /* Restore parent recovery's scanout FB & planes BEFORE RMFB, otherwise
     * RMFB unbinds the active plane + CRTC and breaks recovery's Atomic commits.
     */
    ag_drm_restore_scanout(1);
    ag_drm_release_handles();
    ag_drm_drop_and_close_fd();
    ag_drm_restore_owner_master(0);
  }
  ag_drm_reset_ctx();
}

static unsigned char ag_drm_setup_card(int fd, unsigned char inherited) {
  if (!inherited) {
    if (ag_drm_ioctl(fd, DRM_IOCTL_SET_MASTER, NULL) != 0) {
      int set_err = errno;
      if (!ag_drm_acquire_master(fd, ag_drm_card_path)) {
        fprintf(stdout, "aroma/w: DRM_IOCTL_SET_MASTER failed (errno=%d: %s)\n",
                set_err, strerror(set_err));
        return 0;
      }
    }
  }
  ag_drm.is_master = 1;

  char drv_name[64];
  memset(drv_name, 0, sizeof(drv_name));
  struct drm_version ver;
  memset(&ver, 0, sizeof(ver));
  ver.name_len = sizeof(drv_name) - 1;
  ver.name     = drv_name;
  if (ag_drm_ioctl(fd, DRM_IOCTL_VERSION, &ver) == 0) {
    drv_name[sizeof(drv_name) - 1] = '\0';
    fprintf(stdout, "aroma/s: DRM: driver='%s'\n", drv_name);
    if (strstr(drv_name, "exynos") != NULL || strstr(drv_name, "dpu") != NULL) {
      ag_drm.is_exynos = 1;
    }
  }

  struct drm_mode_card_res res;
  memset(&res, 0, sizeof(res));
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0) {
    fprintf(stdout, "aroma/w: DRM_IOCTL_MODE_GETRESOURCES failed (errno=%d: %s)\n",
            errno, strerror(errno));
    return 0;
  }
  if (res.count_connectors == 0 || res.count_crtcs == 0) {
    fprintf(stdout, "aroma/w: DRM card has no connectors/crtcs\n");
    return 0;
  }

  uint32_t * conns = calloc(res.count_connectors, sizeof(uint32_t));
  uint32_t * crtcs = calloc(res.count_crtcs, sizeof(uint32_t));
  uint32_t * encs  = res.count_encoders ? calloc(res.count_encoders, sizeof(uint32_t)) : NULL;
  uint32_t * fbs   = res.count_fbs ? calloc(res.count_fbs, sizeof(uint32_t)) : NULL;
  if (!conns || !crtcs) {
    free(conns);
    free(crtcs);
    free(encs);
    free(fbs);
    return 0;
  }

  res.connector_id_ptr = (uint64_t)(uintptr_t) conns;
  res.crtc_id_ptr      = (uint64_t)(uintptr_t) crtcs;
  res.encoder_id_ptr   = (uint64_t)(uintptr_t) encs;
  res.fb_id_ptr        = (uint64_t)(uintptr_t) fbs;

  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res) != 0) {
    free(conns);
    free(crtcs);
    free(encs);
    free(fbs);
    return 0;
  }

  unsigned char found = 0;
  uint32_t i;
  for (i = 0; i < res.count_connectors && !found; i++) {
    struct drm_mode_get_connector conn;
    memset(&conn, 0, sizeof(conn));
    conn.connector_id = conns[i];
    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &conn) != 0) {
      continue;
    }
    if (conn.connection != DRM_MODE_CONNECTED || conn.count_modes == 0) {
      continue;
    }

    struct drm_mode_modeinfo * modes = calloc(conn.count_modes, sizeof(struct drm_mode_modeinfo));
    uint32_t * c_encs = conn.count_encoders ? calloc(conn.count_encoders, sizeof(uint32_t)) : NULL;
    uint32_t * props  = conn.count_props ? calloc(conn.count_props, sizeof(uint32_t)) : NULL;
    uint64_t * pvals  = conn.count_props ? calloc(conn.count_props, sizeof(uint64_t)) : NULL;
    if (!modes) {
      free(c_encs);
      free(props);
      free(pvals);
      continue;
    }

    conn.modes_ptr       = (uint64_t)(uintptr_t) modes;
    conn.encoders_ptr    = (uint64_t)(uintptr_t) c_encs;
    conn.props_ptr       = (uint64_t)(uintptr_t) props;
    conn.prop_values_ptr = (uint64_t)(uintptr_t) pvals;

    if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &conn) == 0 && conn.count_modes > 0) {
      uint32_t selected_mode = 0;
      uint32_t m;
      for (m = 0; m < conn.count_modes; m++) {
        if (modes[m].type & DRM_MODE_TYPE_PREFERRED) {
          selected_mode = m;
          break;
        }
      }

      uint32_t chosen_crtc = 0;
      uint32_t chosen_crtc_idx = 0;
      if (conn.encoder_id != 0) {
        struct drm_mode_get_encoder enc;
        memset(&enc, 0, sizeof(enc));
        enc.encoder_id = conn.encoder_id;
        if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0 && enc.crtc_id != 0) {
          uint32_t c;
          chosen_crtc = enc.crtc_id;
          for (c = 0; c < res.count_crtcs; c++) {
            if (crtcs[c] == chosen_crtc) {
              chosen_crtc_idx = c;
              break;
            }
          }
        }
      }
      if (chosen_crtc == 0 && c_encs != NULL) {
        uint32_t e;
        for (e = 0; e < conn.count_encoders && chosen_crtc == 0; e++) {
          struct drm_mode_get_encoder enc;
          memset(&enc, 0, sizeof(enc));
          enc.encoder_id = c_encs[e];
          if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &enc) == 0) {
            uint32_t c;
            for (c = 0; c < res.count_crtcs; c++) {
              if (enc.possible_crtcs & (1u << c)) {
                chosen_crtc = crtcs[c];
                chosen_crtc_idx = c;
                break;
              }
            }
          }
        }
      }

      if (chosen_crtc != 0 && modes[selected_mode].hdisplay > 0 && modes[selected_mode].vdisplay > 0) {
        ag_drm.conn_id  = conn.connector_id;
        ag_drm.crtc_id  = chosen_crtc;
        ag_drm.crtc_idx = chosen_crtc_idx;
        ag_drm.mode     = modes[selected_mode];
        ag_drm.width    = ag_drm.mode.hdisplay;
        ag_drm.height   = ag_drm.mode.vdisplay;
        found = 1;
      }
    }

    free(modes);
    free(c_encs);
    free(props);
    free(pvals);
  }

  free(conns);
  free(crtcs);
  free(encs);
  free(fbs);

  if (!found) {
    fprintf(stdout, "aroma/w: DRM no connected display mode found\n");
    return 0;
  }

  memset(&ag_drm.saved_crtc, 0, sizeof(ag_drm.saved_crtc));
  ag_drm.saved_crtc.crtc_id = ag_drm.crtc_id;
  if (ag_drm_ioctl(fd, DRM_IOCTL_MODE_GETCRTC, &ag_drm.saved_crtc) == 0) {
    ag_drm.has_saved_crtc = 1;
    if (ag_drm.saved_crtc.mode_valid &&
        ag_drm.saved_crtc.mode.hdisplay > 0 &&
        ag_drm.saved_crtc.mode.vdisplay > 0) {
      ag_drm.mode   = ag_drm.saved_crtc.mode;
      ag_drm.width  = ag_drm.saved_crtc.mode.hdisplay;
      ag_drm.height = ag_drm.saved_crtc.mode.vdisplay;
    }
  }

  if (!ag_drm_alloc_buf(fd, 0, 0)) {
    return 0;
  }
  ag_drm.has_buf1 = ag_drm_alloc_buf(fd, 1, ag_drm.pixel_format);
  ag_drm.front_idx = 0;

  if (ag_drm_setup_atomic(&ag_drm.fb_ids[0])) {
    return 1;
  }

  struct drm_mode_crtc setcrtc;
  memset(&setcrtc, 0, sizeof(setcrtc));
  setcrtc.crtc_id            = ag_drm.crtc_id;
  setcrtc.fb_id              = ag_drm.fb_ids[0];
  setcrtc.set_connectors_ptr = (uint64_t)(uintptr_t) &ag_drm.conn_id;
  setcrtc.count_connectors   = 1;
  setcrtc.mode               = ag_drm.mode;
  setcrtc.mode_valid         = 1;
  AROMA_DRM_WATCHDOG wd;
  ag_drm_watchdog_begin(&wd, "first-setcrtc", 0xFF);
  int setcrtc_rc = ag_drm_ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &setcrtc);
  int setcrtc_err = errno;
  ag_drm_watchdog_end(&wd);
  if (setcrtc_rc != 0) {
    errno = setcrtc_err;
    fprintf(stdout, "aroma/w: DRM_IOCTL_MODE_SETCRTC failed (errno=%d: %s)\n", errno, strerror(errno));
    return 0;
  }

  return 1;
}

static int ag_drm_find_inherited_fd(char * out_path, size_t out_sz) {
  DIR * d = opendir("/proc/self/fd");
  if (!d) {
    return -1;
  }
  struct dirent * de;
  char lp[64], target[128];
  while ((de = readdir(d)) != NULL) {
    if (de->d_name[0] < '0' || de->d_name[0] > '9') {
      continue;
    }
    int fd = atoi(de->d_name);
    if (fd <= 2) {
      continue;
    }
    snprintf(lp, sizeof(lp), "/proc/self/fd/%d", fd);
    ssize_t len = readlink(lp, target, sizeof(target) - 1);
    if (len > 0) {
      target[len] = '\0';
      if (strncmp(target, "/dev/dri/card", 13) == 0) {
        snprintf(out_path, out_sz, "%s", target);
        closedir(d);
        return fd;
      }
    }
  }
  closedir(d);
  return -1;
}

unsigned char ag_drm_init(int * out_w, int * out_h, int * out_pitch, unsigned char ** out_map, unsigned char * out_shifts) {
  char path[128];
  int inh_fd = ag_drm_find_inherited_fd(path, sizeof(path));
  if (inh_fd >= 0) {
    fprintf(stdout, "aroma/s: DRM: Found inherited fd=%d (%s)\n", inh_fd, path);
    snprintf(ag_drm_card_path, sizeof(ag_drm_card_path), "%s", path);
    ag_drm_reset_ctx();
    ag_drm.fd           = inh_fd;
    ag_drm.inherited_fd = 1;
    if (ag_drm_setup_card(inh_fd, 1)) {
      *out_w        = (int) ag_drm.width;
      *out_h        = (int) ag_drm.height;
      *out_pitch    = (int) ag_drm.pitch;
      *out_map      = ag_drm.maps[0];
      out_shifts[0] = ag_drm.r_shift;
      out_shifts[1] = ag_drm.g_shift;
      out_shifts[2] = ag_drm.b_shift;
      out_shifts[3] = ag_drm.a_shift;
      fprintf(stdout, "aroma/s: DRM: Initialized via inherited fd=%d (fmt=0x%08x, %ux%u@%uHz, pitch=%u, shifts=%u/%u/%u/%u)\n",
              inh_fd, ag_drm.pixel_format, ag_drm.width, ag_drm.height, ag_drm.mode.vrefresh, ag_drm.pitch,
              ag_drm.r_shift, ag_drm.g_shift, ag_drm.b_shift, ag_drm.a_shift);
      return 1;
    }
    ag_drm_free_ctx();
  }

  int card;
  for (card = 0; card < 4; card++) {
    snprintf(path, sizeof(path), "/dev/dri/card%d", card);
    int fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
      continue;
    }
    snprintf(ag_drm_card_path, sizeof(ag_drm_card_path), "%s", path);
    ag_drm_reset_ctx();
    ag_drm.fd           = fd;
    ag_drm.inherited_fd = 0;
    if (ag_drm_setup_card(fd, 0)) {
      *out_w        = (int) ag_drm.width;
      *out_h        = (int) ag_drm.height;
      *out_pitch    = (int) ag_drm.pitch;
      *out_map      = ag_drm.maps[0];
      out_shifts[0] = ag_drm.r_shift;
      out_shifts[1] = ag_drm.g_shift;
      out_shifts[2] = ag_drm.b_shift;
      out_shifts[3] = ag_drm.a_shift;
      fprintf(stdout, "aroma/s: DRM: Initialized %s (fmt=0x%08x, %ux%u@%uHz, pitch=%u, shifts=%u/%u/%u/%u)\n",
              path, ag_drm.pixel_format, ag_drm.width, ag_drm.height, ag_drm.mode.vrefresh, ag_drm.pitch,
              ag_drm.r_shift, ag_drm.g_shift, ag_drm.b_shift, ag_drm.a_shift);
      return 1;
    }
    ag_drm_free_ctx();
  }
  return 0;
}

unsigned char * ag_drm_backbuf(void) {
  int next_idx = ag_drm.has_buf1 ? (ag_drm.front_idx ^ 1) : 0;
  if (ag_drm.maps[next_idx] != NULL) {
    return ag_drm.maps[next_idx];
  }
  return ag_drm.maps[0];
}

int ag_drm_vrefresh(void) {
  if (ag_drm.mode.vrefresh > 0) {
    return (int) ag_drm.mode.vrefresh;
  }
  if (ag_drm.mode.htotal > 0 && ag_drm.mode.vtotal > 0 && ag_drm.mode.clock > 0) {
    int hz = (int)(((uint64_t) ag_drm.mode.clock * 1000ULL) /
                   ((uint64_t) ag_drm.mode.htotal * (uint64_t) ag_drm.mode.vtotal));
    if (hz > 0) {
      return hz;
    }
  }
  return 60;
}


/* ---- optional frame mirror export ----------------------------------------
 * Opt-in and vendor neutral. With AROMA_MIRROR unset this costs one getenv()
 * per frame and changes nothing else, so every other recovery behaves exactly
 * as before.
 *
 * Host -> installer environment:
 *   AROMA_MIRROR=/path/frame.raw   seqlock frame file (RGBA8888)
 *   AROMA_MIRROR_EVENT=/path.fifo  optional 8-byte wakeup after each frame
 *   AROMA_MIRROR_SIZE=WxH          optional downscale target
 *   AROMA_MIRROR_KEEP_PARENT=1     do not SIGSTOP the host (it is recording us)
 *   AROMA_MIRROR_LOG=/path/log     optional diagnostics file
 *
 * Frame file layout (version 1):
 *   struct aroma_mirror_header { magic, version, width, height, stride, seq }
 *   followed by stride*height RGBA8888 pixels. seq is odd while a write is in
 *   flight, so a reader retries instead of consuming a torn frame.
 * ------------------------------------------------------------------------ */

#define AROMA_MIRROR_MAGIC   0x52494D41U  /* "AMIR" */
#define AROMA_MIRROR_VERSION 1U

struct aroma_mirror_header {
  uint32_t magic;
  uint32_t version;
  uint32_t width;
  uint32_t height;
  uint32_t stride;
  uint32_t seq;
};

struct aroma_mirror_token {
  uint32_t magic;
  uint32_t seq;
};

#define AROMA_MIRROR_TOKEN_MAGIC 0x52494D54U  /* "TMIR" */

static int ag_drm_mirror_fd = -1;        /* optional event fifo  */
static int ag_drm_mirror_frame_fd = -1;  /* frame file           */
static uint32_t ag_drm_mirror_seq = 0;
static unsigned char *ag_drm_mirror_buf = NULL;
static size_t ag_drm_mirror_bytes = 0;

static const char *ag_mirror_env(const char *name, const char *alias) {
  const char *value = getenv(name);
  if ((value == NULL || value[0] == '\0') && alias != NULL) value = getenv(alias);
  return (value != NULL && value[0] != '\0') ? value : NULL;
}

static void ag_mirror_log(const char *message) {
  fprintf(stderr, "aroma/mirror: %s\n", message);
  const char *path = ag_mirror_env("AROMA_MIRROR_LOG", NULL);
  if (path != NULL) {
    FILE *log = fopen(path, "a");
    if (log != NULL) { fprintf(log, "%s\n", message); fclose(log); }
  }
}

/* Kept for the pause logic in main/aroma.c. */
int ag_mirror_keep_parent(void) {
  const char *value = ag_mirror_env("AROMA_MIRROR_KEEP_PARENT", NULL);
  if (value != NULL) return (value[0] != '0');
  /* Compatibility: a host that hands us a recording sink is recording us. */
  return ag_mirror_env("AROMA_MIRROR_EVENT", "AERA_RECORDER_MIRROR_FIFO") != NULL;
}

static void ag_drm_mirror_close(void) {
  if (ag_drm_mirror_fd >= 0) { close(ag_drm_mirror_fd); ag_drm_mirror_fd = -1; }
  if (ag_drm_mirror_frame_fd >= 0) {
    /* Mark the file closed before releasing it. The last frames we published
       are the exit fade, which ends on black; without this a reader keeps
       treating that black frame as live and never returns to its own screen.
       A zeroed header is invalid by definition, so readers fall back. */
    struct aroma_mirror_header closed;
    memset(&closed, 0, sizeof(closed));
    (void) pwrite(ag_drm_mirror_frame_fd, &closed, sizeof(closed), 0);
    close(ag_drm_mirror_frame_fd);
    ag_drm_mirror_frame_fd = -1;
  }
  if (ag_drm_mirror_buf != NULL) { free(ag_drm_mirror_buf); ag_drm_mirror_buf = NULL; }
  ag_drm_mirror_bytes = 0;
  ag_drm_mirror_seq = 0;
}

static void ag_drm_mirror_frame(const unsigned char *fb_map, uint32_t pitch) {
  const char *path = ag_mirror_env("AROMA_MIRROR", "AERA_MIRROR_FRAME");
  if (path == NULL || fb_map == NULL || ag_drm.width == 0 || ag_drm.height == 0) return;

  if (ag_drm_mirror_frame_fd < 0) {
    ag_drm_mirror_frame_fd = open(path, O_RDWR | O_CREAT, 0600);
    if (ag_drm_mirror_frame_fd < 0) return;
    char note[256];
    snprintf(note, sizeof(note), "exporting to %s", path);
    ag_mirror_log(note);
  }

  int out_w = (int) ag_drm.width;
  int out_h = (int) ag_drm.height;
  const char *size = ag_mirror_env("AROMA_MIRROR_SIZE", NULL);
  if (size != NULL) {
    int w = 0, h = 0;
    if (sscanf(size, "%dx%d", &w, &h) == 2 && w > 0 && w <= 4096 && h > 0 && h <= 4096) { out_w = w; out_h = h; }
  } else {
    const char *ew = ag_mirror_env("AERA_RECORDER_WIDTH", NULL);
    const char *eh = ag_mirror_env("AERA_RECORDER_HEIGHT", NULL);
    if (ew != NULL && eh != NULL) {
      int w = atoi(ew), h = atoi(eh);
      if (w > 0 && w <= 4096 && h > 0 && h <= 4096) { out_w = w; out_h = h; }
    }
  }

  const size_t needed = (size_t) out_w * (size_t) out_h * 4U;
  if (needed == 0) return;
  if (ag_drm_mirror_buf == NULL || ag_drm_mirror_bytes != needed) {
    free(ag_drm_mirror_buf);
    ag_drm_mirror_buf = (unsigned char *) malloc(needed);
    if (ag_drm_mirror_buf == NULL) { ag_drm_mirror_bytes = 0; return; }
    ag_drm_mirror_bytes = needed;
    if (ftruncate(ag_drm_mirror_frame_fd,
                  (off_t) sizeof(struct aroma_mirror_header) + (off_t) needed) != 0) {
      free(ag_drm_mirror_buf);
      ag_drm_mirror_buf = NULL;
      ag_drm_mirror_bytes = 0;
      ag_mirror_log("cannot size the frame file");
      return;
    }
  }

  for (int y = 0; y < out_h; y++) {
    const int sy = (int)(((uint64_t) y * ag_drm.height) / (uint64_t) out_h);
    const unsigned char *srow = fb_map + (size_t) sy * pitch;
    unsigned char *drow = ag_drm_mirror_buf + (size_t) y * (size_t) out_w * 4U;
    for (int x = 0; x < out_w; x++) {
      const int sx = (int)(((uint64_t) x * ag_drm.width) / (uint64_t) out_w);
      const uint32_t *px = (const uint32_t *)(srow + (size_t) sx * 4U);
      const uint32_t v = *px;
      drow[x * 4 + 0] = (uint8_t)((v >> ag_drm.r_shift) & 0xFFU);
      drow[x * 4 + 1] = (uint8_t)((v >> ag_drm.g_shift) & 0xFFU);
      drow[x * 4 + 2] = (uint8_t)((v >> ag_drm.b_shift) & 0xFFU);
      drow[x * 4 + 3] = 255U;
    }
  }

  struct aroma_mirror_header header;
  header.magic = AROMA_MIRROR_MAGIC;
  header.version = AROMA_MIRROR_VERSION;
  header.width = (uint32_t) out_w;
  header.height = (uint32_t) out_h;
  header.stride = (uint32_t) out_w * 4U;
  header.seq = (ag_drm_mirror_seq * 2U) | 1U;   /* odd: write in flight */
  (void) pwrite(ag_drm_mirror_frame_fd, &header, sizeof(header), 0);

  size_t done = 0;
  const off_t data = (off_t) sizeof(struct aroma_mirror_header);
  while (done < needed) {
    const ssize_t n = pwrite(ag_drm_mirror_frame_fd, ag_drm_mirror_buf + done,
                             needed - done, data + (off_t) done);
    if (n > 0) { done += (size_t) n; continue; }
    if (n < 0 && errno == EINTR) continue;
    ag_drm_mirror_close();
    ag_mirror_log("frame write failed");
    return;
  }

  header.seq = (ag_drm_mirror_seq * 2U) + 2U;   /* even: stable */
  (void) pwrite(ag_drm_mirror_frame_fd, &header, sizeof(header), 0);
  ag_drm_mirror_seq++;

  /* Optional wakeup so the host does not have to poll. */
  if (ag_drm_mirror_fd < 0) {
    const char *event = ag_mirror_env("AROMA_MIRROR_EVENT", "AERA_RECORDER_MIRROR_FIFO");
    if (event != NULL) ag_drm_mirror_fd = open(event, O_WRONLY | O_NONBLOCK);
  }
  if (ag_drm_mirror_fd >= 0) {
    struct aroma_mirror_token token;
    token.magic = AROMA_MIRROR_TOKEN_MAGIC;
    token.seq = ag_drm_mirror_seq;
    if (write(ag_drm_mirror_fd, &token, sizeof(token)) < 0) {
      close(ag_drm_mirror_fd);
      ag_drm_mirror_fd = -1;
    }
  }
}

void ag_drm_flush(void) {
  pthread_mutex_lock(&ag_drm_lock);
  if (ag_drm.fd < 0 || ag_drm.fb_ids[0] == 0) {
    pthread_mutex_unlock(&ag_drm_lock);
    return;
  }

  int next_idx = ag_drm.has_buf1 ? (ag_drm.front_idx ^ 1) : 0;
  ag_drm.front_idx = next_idx;
  uint32_t fb_id = ag_drm.fb_ids[next_idx];

  if (ag_drm.use_atomic) {
    if (ag_drm_atomic_commit_internal(fb_id, 0, 0, 0, 0, 0) != 0 && errno == EINVAL) {
      unsigned char f_geom  = (ag_drm.atomic_mode <= 2) ? 1 : 0;
      unsigned char f_crtc  = (ag_drm.atomic_mode == 0) ? 1 : 0;
      unsigned char f_extra = (ag_drm.atomic_mode <= 1) ? 1 : 0;
      uint32_t      f_flags = (ag_drm.atomic_mode == 0) ? DRM_MODE_ATOMIC_ALLOW_MODESET : 0;
      ag_drm_atomic_commit_internal(fb_id, f_geom, f_crtc, f_extra, 0, f_flags);
    }
  }
  else {
    struct drm_mode_fb_dirty_cmd dirty;
    struct drm_clip_rect clip;
    memset(&dirty, 0, sizeof(dirty));
    clip.x1 = 0;
    clip.y1 = 0;
    clip.x2 = (unsigned short) ag_drm.width;
    clip.y2 = (unsigned short) ag_drm.height;
    dirty.fb_id     = fb_id;
    dirty.num_clips = 1;
    dirty.clips_ptr = (uint64_t)(uintptr_t) &clip;
    ag_drm_ioctl(ag_drm.fd, DRM_IOCTL_MODE_DIRTYFB, &dirty);
  }
  {
    const unsigned char *mirror_src = (ag_drm.maps[next_idx] != NULL) ? ag_drm.maps[next_idx] : ag_drm.maps[0];
    if (mirror_src != NULL) {
      ag_drm_mirror_frame(mirror_src, ag_drm.pitch);
    }
  }
  pthread_mutex_unlock(&ag_drm_lock);
}

void ag_drm_emergency_close(void) {
  if (ag_drm.fd >= 0) {
    ag_drm_restore_scanout(0);
    ag_drm_release_handles();
    ag_drm_drop_and_close_fd();
  }
  ag_drm_restore_owner_master(1);
}

void ag_drm_close(void) {
  pthread_mutex_lock(&ag_drm_lock);
  ag_drm_mirror_close();
  ag_drm_free_ctx();
  pthread_mutex_unlock(&ag_drm_lock);
}

#endif /* __AROMA_GRAPH_DRM_C__ */
