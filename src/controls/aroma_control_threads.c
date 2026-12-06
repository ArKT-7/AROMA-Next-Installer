/*
 * Copyright (C) 2011 Ahmad Amarullah ( http://amarullz.com/ )
 * Copyright (C) 2026 Miustone (AROMA-Next-Installer)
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
 * Descriptions:
 * -------------
 * AROMA UI: Thread Manager for Window Controls
 *
 * Race-free lifecycle: win->threadnum is incremented atomically on the caller
 * thread BEFORE pthread_create() so aw_destroy() is guaranteed to wait until
 * every spawned control thread exits before freeing controls or the window.
 */
#include "../aroma.h"

static inline byte ac_win_active(AWINDOWP win) {
  return (win != NULL && __atomic_load_n(&win->isActived, __ATOMIC_ACQUIRE) != 0) ? 1 : 0;
}

static inline byte ac_is_touched_ctl(ACONTROLP ctl) {
  if (!ontouch() || !ctl || !ctl->win) return 0;
  int ti = ctl->win->touchIndex;
  if (ti < 0 || ti >= ctl->win->controln) return 0;
  return ((ACONTROLP) ctl->win->controls[ti] == ctl) ? 1 : 0;
}

static inline void ac_thread_release(AWINDOWP win) {
  if (win != NULL) {
    __atomic_fetch_sub(&win->threadnum, 1, __ATOMIC_SEQ_CST);
  }
}

/*************************[ SCROLL TO ]**************************/
typedef struct {
  ACONTROLP     ctl;
  AWINDOWP      win;
  int     *     scrollY;
  int           requestY;
  int     *     requestHandler;
  int           requestValue;
} ASCROLLTODATA, * ASCROLLTODATAP;

static void * ac_scrolltothread(void * cookie) {
  ASCROLLTODATAP dt = (ASCROLLTODATAP) cookie;
  AWINDOWP win = dt->win;

  if (!ac_win_active(win)) {
    free(dt);
    ac_thread_release(win);
    return NULL;
  }

  dt->ctl->forceNS = 1;

  while (ac_win_active(win) && dt->scrollY[0] != dt->requestY) {
    int diff = floor(((float) (dt->scrollY[0] - dt->requestY)) * 0.5);

    if (abs(diff) < 1) {
      dt->scrollY[0] = dt->requestY;
    }
    else {
      dt->scrollY[0] -= diff;
    }

    if (!ac_win_active(win)) {
      break;
    }

    //-- REDRAW
    dt->ctl->ondraw(dt->ctl);
    aw_draw(win);

    if (dt->requestHandler[0] != dt->requestValue) {
      break;
    }

    if (!ac_win_active(win) || ac_is_touched_ctl(dt->ctl)) {
      break;
    }
  }

  dt->ctl->forceNS = 0;
  free(dt);
  ac_thread_release(win);
  return NULL;
}

void ac_regscrollto(
  ACONTROLP       ctl,
  int      *      scrollY,
  int             maxScrollY,
  int             requestY,
  int      *      requestHandler,
  int             requestValue
) {
  if (!ctl || !ac_win_active(ctl->win)) return;

  if (requestY < 0) requestY = 0;
  if (requestY > maxScrollY) requestY = maxScrollY;
  if (requestY == scrollY[0]) return;

  ASCROLLTODATAP fdt = (ASCROLLTODATAP) malloc(sizeof(ASCROLLTODATA));
  fdt->ctl            = ctl;
  fdt->win            = ctl->win;
  fdt->scrollY        = scrollY;
  fdt->requestY       = requestY;
  fdt->requestHandler = requestHandler;
  fdt->requestValue   = requestValue;

  __atomic_fetch_add(&ctl->win->threadnum, 1, __ATOMIC_SEQ_CST);
  pthread_t threadscrollto;
  if (pthread_create(&threadscrollto, NULL, ac_scrolltothread, (void *) fdt) == 0) {
    pthread_detach(threadscrollto);
  }
  else {
    ac_thread_release(ctl->win);
    free(fdt);
  }
}

/*************************[ TAP WAIT ]**************************/
typedef struct {
  ACONTROLP     ctl;
  AWINDOWP      win;
  int     *     moveY;
  int     *     flagpointer;
  int           flagvalue;
} APUSHWAITDATA, * APUSHWAITDATAP;

static void * ac_pushwaitthread(void * cookie) {
  APUSHWAITDATAP dt = (APUSHWAITDATAP) cookie;
  AWINDOWP win = dt->win;

  int  waitsz  = 0;
  byte isvalid = 1;

  while (++waitsz < 180) {
    if (!ac_win_active(win)) {
      isvalid = 0;
      break;
    }

    if (dt->moveY[0] == -50) {
      isvalid = 0;
      break;
    }

    usleep(500);
  }

  if (isvalid && ac_win_active(win) && (dt->moveY[0] != -50)) {
    dt->flagpointer[0] = dt->flagvalue;
    dt->ctl->ondraw(dt->ctl);
    aw_draw(win);
  }

  free(dt);
  ac_thread_release(win);
  return NULL;
}

void ac_regpushwait(
  ACONTROLP     ctl,
  int     *     moveY,
  int     *     flagpointer,
  int           flagvalue
) {
  if (!ctl || !ac_win_active(ctl->win)) return;

  APUSHWAITDATAP fdt = (APUSHWAITDATAP) malloc(sizeof(APUSHWAITDATA));
  fdt->ctl         = ctl;
  fdt->win         = ctl->win;
  fdt->moveY       = moveY;
  fdt->flagpointer = flagpointer;
  fdt->flagvalue   = flagvalue;

  __atomic_fetch_add(&ctl->win->threadnum, 1, __ATOMIC_SEQ_CST);
  pthread_t threadpushwait;
  if (pthread_create(&threadpushwait, NULL, ac_pushwaitthread, (void *) fdt) == 0) {
    pthread_detach(threadpushwait);
  }
  else {
    ac_thread_release(ctl->win);
    free(fdt);
  }
}

/*************************[ BOUNCE ]**************************/
typedef struct {
  ACONTROLP     ctl;
  AWINDOWP      win;
  int     *     scrollY;
  int           maxScrollY;
} ABOUNCEDATA, * ABOUNCEDATAP;

static void * ac_bouncethread(void * cookie) {
  ABOUNCEDATAP dt = (ABOUNCEDATAP) cookie;
  AWINDOWP win = dt->win;

  if (!ac_win_active(win)) {
    free(dt);
    ac_thread_release(win);
    return NULL;
  }

  int bouncesz    = 0;
  byte bouncetype = 0;

  if (dt->scrollY[0] < 0) {
    bouncesz = abs(dt->scrollY[0]);
  }
  else if (dt->scrollY[0] > dt->maxScrollY) {
    bouncetype = 1;
    bouncesz   = dt->scrollY[0] - dt->maxScrollY;
  }

  while (bouncesz > 0 && ac_win_active(win)) {
    if (dt->ctl->forceNS) {
      break;
    }

    bouncesz = floor(bouncesz * 0.3);

    if (bouncetype) {
      dt->scrollY[0] = dt->maxScrollY + bouncesz;
    }
    else {
      dt->scrollY[0] = 0 - bouncesz;
    }

    if (!ac_win_active(win)) {
      break;
    }

    //-- REDRAW
    dt->ctl->ondraw(dt->ctl);
    aw_draw(win);

    if (!ac_win_active(win) || ac_is_touched_ctl(dt->ctl)) {
      break;
    }

    if (dt->scrollY[0] == 0 || dt->scrollY[0] == dt->maxScrollY) {
      break;
    }
  }

  free(dt);
  ac_thread_release(win);
  return NULL;
}

void ac_regbounce(
  ACONTROLP       ctl,
  int      *      scrollY,
  int             maxScrollY
) {
  if (!ctl || !ac_win_active(ctl->win)) return;

  ABOUNCEDATAP fdt = (ABOUNCEDATAP) malloc(sizeof(ABOUNCEDATA));
  fdt->ctl        = ctl;
  fdt->win        = ctl->win;
  fdt->scrollY    = scrollY;
  fdt->maxScrollY = maxScrollY;

  __atomic_fetch_add(&ctl->win->threadnum, 1, __ATOMIC_SEQ_CST);
  pthread_t threadbounce;
  if (pthread_create(&threadbounce, NULL, ac_bouncethread, (void *) fdt) == 0) {
    pthread_detach(threadbounce);
  }
  else {
    ac_thread_release(ctl->win);
    free(fdt);
  }
}

/*************************[ FLING ]**************************/
typedef struct {
  ACONTROLP     ctl;
  AWINDOWP      win;
  AKINETIC   *  akin;
  int     *     scrollY;
  int           maxScrollY;
} AFLINGDATA, * AFLINGDATAP;

static void * ac_flingthread(void * cookie) {
  AFLINGDATAP dt = (AFLINGDATAP) cookie;
  AWINDOWP win = dt->win;

  if (!ac_win_active(win)) {
    free(dt);
    ac_thread_release(win);
    return NULL;
  }

  int mz = akinetic_fling(dt->akin);

  while ((mz != 0) && ac_win_active(win)) {
    if (dt->ctl->forceNS) {
      break;
    }

    int zz = ceil(dt->akin->velocity);
    dt->scrollY[0] += zz;
    if (!ac_win_active(win)) {
      break;
    }

    dt->ctl->ondraw(dt->ctl);
    aw_draw(win);

    if (!ac_win_active(win)) {
      break;
    }

    if ((dt->scrollY[0] < 0 - (dt->ctl->h / 4)) || (dt->scrollY[0] > dt->maxScrollY + (dt->ctl->h / 4))) {
      break;
    }

    if (ac_is_touched_ctl(dt->ctl)) {
      break;
    }

    if ((dt->scrollY[0] < 0) || (dt->scrollY[0] > dt->maxScrollY)) {
      mz = akinetic_fling_dampered(dt->akin, 0.4);
    }
    else {
      mz = akinetic_fling(dt->akin);
    }
  }

  if (ac_win_active(win)) {
    if ((dt->scrollY[0] < 0) || (dt->scrollY[0] > dt->maxScrollY)) {
      ac_regbounce(dt->ctl, dt->scrollY, dt->maxScrollY);
    }
  }

  free(dt);
  ac_thread_release(win);
  return NULL;
}

void ac_regfling(
  ACONTROLP       ctl,
  AKINETIC    *   akin,
  int      *      scrollY,
  int             maxScrollY
) {
  if (!ctl || !ac_win_active(ctl->win)) return;

  AFLINGDATAP fdt = (AFLINGDATAP) malloc(sizeof(AFLINGDATA));
  fdt->ctl        = ctl;
  fdt->win        = ctl->win;
  fdt->akin       = akin;
  fdt->scrollY    = scrollY;
  fdt->maxScrollY = maxScrollY;

  __atomic_fetch_add(&ctl->win->threadnum, 1, __ATOMIC_SEQ_CST);
  pthread_t threadfling;
  if (pthread_create(&threadfling, NULL, ac_flingthread, (void *) fdt) == 0) {
    pthread_detach(threadfling);
  }
  else {
    ac_thread_release(ctl->win);
    free(fdt);
  }
}
