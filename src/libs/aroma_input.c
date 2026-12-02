/*
 * Copyright (C) 2011 Ahmad Amarullah ( http://amarullz.com/ )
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
 * Input Event Hook and Manager
 *
 */

#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/poll.h>
#include <linux/input.h>
#include <pthread.h>
#include "../aroma.h"

//-- Input Device
#include "input/input_device.c"

//-- GLOBAL EVENT VARIABLE (must hold KEY_MAX=767 plus virtual codes evtouch_code=888 / atouch_message_code=889)
#define AROMA_KEY_SLOTS ((KEY_MAX + 1) > 1024 ? (KEY_MAX + 1) : 1024)
static  char      key_pressed[AROMA_KEY_SLOTS];

//-- AROMA CUSTOM MESSAGE
static  dword     atouch_winmsg[64];
static  byte      atouch_winmsg_n = 0;
static  int       atouch_message_code = 889;

//-- KEY QUEUE
static  int       key_queue[256];
static  int       key_queue_len = 0;
static pthread_mutex_t key_queue_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t key_queue_cond = PTHREAD_COND_INITIALIZER;

//-- TOUCH SCREEN VAR (Mutex-protected FIFO prevents DOWN/MOVE/UP races!)
typedef struct {
  int  x;
  int  y;
  byte state;
} ATOUCH_QITEM;

#define ATOUCH_QMAX 256
static  ATOUCH_QITEM evtouch_q[ATOUCH_QMAX];
static  int          evtouch_q_len = 0;

static  byte      evthread_active = 1;
static  int       evtouch_state   = 0;  //-- Latest Touch State
static  int       evtouch_x       = 0;  //-- Latest Translated X
static  int       evtouch_y       = 0;  //-- Latest Translated Y
static  int       evtouch_code    = 888;//-- Touch Virtual Code

//-- PASS TOUCH STATE FUNCTIONS
int touchX()  {
  return evtouch_x;
}
int touchY()  {
  return evtouch_y;
}
int ontouch() {
  return ((evtouch_state == 0) ? 0 : 1);
}

dword atouch_winmsg_get(byte cleanup) {
  dword out = 0;
  
  if (atouch_winmsg_n > 0) {
    out = atouch_winmsg[0];
    
    if (cleanup) {
      int i = 0;
      
      for (i = 0; i < atouch_winmsg_n; i++) {
        atouch_winmsg[i] = atouch_winmsg[i + 1];
      }
      
      atouch_winmsg_n--;
    }
  }
  
  return out;
}
byte atouch_winmsg_push(dword msg) {
  if (atouch_winmsg_n < 64) {
    atouch_winmsg[atouch_winmsg_n++] = msg;
    return 1;
  }
  
  return 0;
}

float vibrate_rate = 0.5;
void set_vibrate_rate(byte rate) {
  vibrate_rate = ((float) rate) / 10;
}

/* ---- 3-Tier Haptic Driver Probing -----------------------------------------
 * Tier 1: Linux evdev Force-Feedback (EV_FF / FF_RUMBLE) on /dev/input/event*
 * Tier 2: LED vibrator sysfs (/sys/class/leds/vibrator/{duration,activate|state})
 * Tier 3: Legacy timed_output (/sys/class/timed_output/vibrator/enable)
 * If no vibrator driver is exposed by the recovery kernel, ani_haptics_available()
 * returns 0 so the UI hides the Haptics toggle cleanly.
 * ------------------------------------------------------------------------- */
#define ANI_HAPTIC_BIT(bit, arr) (((arr)[(bit) / 8] >> ((bit) % 8)) & 1)
static pthread_mutex_t ani_haptic_lock = PTHREAD_MUTEX_INITIALIZER;
static int ani_haptic_tier = -1; /* -1=unprobed, 0=none, 1=evdev_ff_rumble, 4=evdev_ff_periodic, 2=leds, 3=timed_output */
static int ani_haptic_ff_fd = -1;
static int ani_haptic_ff_id = -1;
static int ani_haptic_led_mode = 0; /* 1=activate, 2=state */

static void ani_haptics_probe_locked(void) {
  if (ani_haptic_tier >= 0) {
    return;
  }
  ani_haptic_tier = 0;

  /* Tier 1: evdev EV_FF (modern Qualcomm QTI FF_RUMBLE + Pixel cs40l26 FF_PERIODIC) */
  int i;
  for (i = 0; i < 32; i++) {
    char path[64];
    snprintf(path, sizeof(path), "/dev/input/event%d", i);
    int fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) continue;

    unsigned char evbits[(EV_MAX / 8) + 1];
    unsigned char ffbits[(FF_MAX / 8) + 1];
    memset(evbits, 0, sizeof(evbits));
    memset(ffbits, 0, sizeof(ffbits));
    int num_effects = 0;
    if (ioctl(fd, EVIOCGBIT(0, sizeof(evbits)), evbits) >= 0 &&
        ANI_HAPTIC_BIT(EV_FF, evbits) &&
        ioctl(fd, EVIOCGBIT(EV_FF, sizeof(ffbits)), ffbits) >= 0 &&
        ioctl(fd, EVIOCGEFFECTS, &num_effects) >= 0 &&
        num_effects > 0) {
      if (ANI_HAPTIC_BIT(FF_RUMBLE, ffbits)) {
        ani_haptic_ff_fd = fd;
        ani_haptic_ff_id = -1;
        ani_haptic_tier = 1;
        return;
      }
      if (ANI_HAPTIC_BIT(FF_PERIODIC, ffbits) && ANI_HAPTIC_BIT(FF_SINE, ffbits)) {
        ani_haptic_ff_fd = fd;
        ani_haptic_ff_id = -1;
        ani_haptic_tier = 4;
        return;
      }
    }
    close(fd);
  }

  /* Tier 2: /sys/class/leds/vibrator */
  if (access("/sys/class/leds/vibrator/duration", W_OK) == 0) {
    if (access("/sys/class/leds/vibrator/activate", W_OK) == 0) {
      ani_haptic_led_mode = 1;
      ani_haptic_tier = 2;
      return;
    }
    if (access("/sys/class/leds/vibrator/state", W_OK) == 0) {
      ani_haptic_led_mode = 2;
      ani_haptic_tier = 2;
      return;
    }
  }

  /* Tier 3: /sys/class/timed_output/vibrator/enable */
  if (access("/sys/class/timed_output/vibrator/enable", W_OK) == 0) {
    ani_haptic_tier = 3;
    return;
  }
}

byte ani_haptics_available(void) {
  pthread_mutex_lock(&ani_haptic_lock);
  ani_haptics_probe_locked();
  byte avail = (ani_haptic_tier > 0) ? 1 : 0;
  pthread_mutex_unlock(&ani_haptic_lock);
  return avail;
}

//-- VIBRATE FUNCTION
int vibrate(int timeout_ms) {
  if (vibrate_rate == 0 || !ani_settings_get_haptics() || timeout_ms <= 0) {
    return 0;
  }

  int scaled = (int) round((float) timeout_ms * vibrate_rate);
  if (scaled < 8) {
    scaled = (timeout_ms < 8) ? timeout_ms : 8;
  }
  if (scaled > 500) {
    scaled = 500;
  }

  pthread_mutex_lock(&ani_haptic_lock);
  ani_haptics_probe_locked();

  if ((ani_haptic_tier == 1 || ani_haptic_tier == 4) && ani_haptic_ff_fd >= 0) {
    struct ff_effect eff;
    memset(&eff, 0, sizeof(eff));
    eff.id = (short) ani_haptic_ff_id;
    eff.replay.length = (unsigned short) scaled;
    eff.replay.delay  = 0;
    if (ani_haptic_tier == 1) {
      eff.type = FF_RUMBLE;
      eff.u.rumble.strong_magnitude = 0x3C00;
      eff.u.rumble.weak_magnitude   = 0x2800;
    }
    else {
      eff.type = FF_PERIODIC;
      eff.u.periodic.waveform  = FF_SINE;
      eff.u.periodic.period    = 6;      /* ~166 Hz crisp LRA resonance */
      eff.u.periodic.magnitude = 0x2C00; /* Subtle crisp LRA tap */
      eff.u.periodic.offset    = 0;
      eff.u.periodic.phase     = 0;
    }
    if (ioctl(ani_haptic_ff_fd, EVIOCSFF, &eff) == 0) {
      ani_haptic_ff_id = eff.id;
      struct input_event play;
      memset(&play, 0, sizeof(play));
      play.type  = EV_FF;
      play.code  = (unsigned short) eff.id;
      play.value = 1;
      ssize_t w = write(ani_haptic_ff_fd, &play, sizeof(play));
      pthread_mutex_unlock(&ani_haptic_lock);
      return (w < 0) ? -1 : 0;
    }
    pthread_mutex_unlock(&ani_haptic_lock);
    return -1;
  }

  char str[20];
  int len = snprintf(str, sizeof(str), "%d", scaled);
  ssize_t ret = -1;

  if (ani_haptic_tier == 2) {
    int fd = open("/sys/class/leds/vibrator/duration", O_WRONLY);
    if (fd >= 0) {
      ret = write(fd, str, (size_t) len);
      close(fd);
      if (ret >= 0) {
        const char * act_path = (ani_haptic_led_mode == 2)
                                  ? "/sys/class/leds/vibrator/state"
                                  : "/sys/class/leds/vibrator/activate";
        int afd = open(act_path, O_WRONLY);
        if (afd >= 0) {
          ret = write(afd, "1", 1);
          close(afd);
        }
      }
    }
    pthread_mutex_unlock(&ani_haptic_lock);
    return (ret < 0) ? -1 : 0;
  }

  if (ani_haptic_tier == 3) {
    int fd = open("/sys/class/timed_output/vibrator/enable", O_WRONLY);
    if (fd >= 0) {
      ret = write(fd, str, (size_t) len);
      close(fd);
    }
    pthread_mutex_unlock(&ani_haptic_lock);
    return (ret < 0) ? -1 : 0;
  }

  pthread_mutex_unlock(&ani_haptic_lock);
  return -1;
}

//-- KEYPRESS MANAGER
int ui_key_pressed(int key) {
  if (key < 0 || key >= AROMA_KEY_SLOTS) {
    return 0;
  }
  return key_pressed[key];
}
void set_key_pressed(int key, char val) {
  if (key < 0 || key >= AROMA_KEY_SLOTS) {
    return;
  }
  key_pressed[key] = val;
}

//-- INPUT EVENT POST MESSAGE
void ev_post_message(int key, int value) {
  set_key_pressed(key, value);
  pthread_mutex_lock(&key_queue_mutex);
  const int queue_max = sizeof(key_queue) / sizeof(key_queue[0]);
  
  if (key_queue_len < queue_max) {
    key_queue[key_queue_len++] = key;
    pthread_cond_signal(&key_queue_cond);
  }
  
  pthread_mutex_unlock(&key_queue_mutex);
}

//-- INPUT CALLBACK
/* touch, key, state, x, y */
void ev_input_callback(byte touch, int key, byte state, int x, int y) {
  if (state == 3) {
    state = 0;
  }
  
  if (touch == 0) {
    ev_post_message(key, state);
  }
  else {
    printf("Touch %i - %i (%i)\n", x, y, state);
    evtouch_x = x;
    evtouch_y = y;
    ev_post_message(evtouch_code, state);
  }
}
void ev_input_callback_(struct input_event * ev) {
  if (ev->type == EV_KEY) {
    ev_post_message(ev->code, ev->value);
  }
  else if (ev->type == EV_ABS) {
    evtouch_x = ev->value >> 16;
    evtouch_y = ev->value & 0xFFFF;
    
    if ((evtouch_x != 0) && (evtouch_y != 0)) {
      if (ev->code == 0) {
        evtouch_state = 0;
      }
      else if (evtouch_state == 0) {
        evtouch_state = 1;
      }
      else {
        evtouch_state = 2;
      }
      
      ev_post_message(evtouch_code, evtouch_state);
    }
    else {
      //-- False Event
      evtouch_state = 0;
      evtouch_x = 0;
      evtouch_y = 0;
    }
  }
}

static void ev_post_touch(int x, int y, byte state) {
  pthread_mutex_lock(&key_queue_mutex);
  /* Coalesce consecutive MOVE events at queue tail for 120Hz zero-lag scrolling */
  if (state == 2 && evtouch_q_len > 0 && evtouch_q[evtouch_q_len - 1].state == 2) {
    evtouch_q[evtouch_q_len - 1].x = x;
    evtouch_q[evtouch_q_len - 1].y = y;
    pthread_cond_signal(&key_queue_cond);
    pthread_mutex_unlock(&key_queue_mutex);
    return;
  }
  const int queue_max = (int)(sizeof(key_queue) / sizeof(key_queue[0]));
  if (evtouch_q_len < ATOUCH_QMAX && key_queue_len < queue_max) {
    evtouch_q[evtouch_q_len].x     = x;
    evtouch_q[evtouch_q_len].y     = y;
    evtouch_q[evtouch_q_len].state = state;
    evtouch_q_len++;
    key_queue[key_queue_len++] = evtouch_code;
    set_key_pressed(evtouch_code, state);
    pthread_cond_signal(&key_queue_cond);
  }
  pthread_mutex_unlock(&key_queue_mutex);
}

byte touch_move_sent = 0;
//-- INPUT THREAD
static void * ev_input_thread(void * cookie) {
  //-- Loop for Input
  while (evthread_active) {
    AINPUT_EVENT e;
    byte ret = aipGetInput(&e);
    
    if (e.state == 3) {
      e.state = 0;
    }
    
    if (ret == AINPUT_EV_RET_TOUCH) {
      if ((e.x >= 0) && (e.y >= 0)) {
        ev_post_touch(e.x, e.y, e.state);
      }
      else {
        evtouch_state = 0;
        evtouch_x = 0;
        evtouch_y = 0;
      }
    }
    else if (e.type == AINPUT_EV_TYPE_KEY) {
      ev_post_message(e.key, e.state);
    }
  }
  
  return NULL;
}
//-- INIT INPUT DEVICE
void ui_init() {
  ev_init();
}
int ev_init() {
  aipInit();
  //-- Create Watcher Thread
  evthread_active = 1;
  pthread_t input_thread_t;
  pthread_create(&input_thread_t, NULL, ev_input_thread, NULL);
  pthread_detach(input_thread_t);
  return 0;
}

//-- RELEASE INPUT DEVICE
void ev_exit(void) {
  evthread_active = 0;
  aipRelease();
  pthread_mutex_lock(&ani_haptic_lock);
  if (ani_haptic_ff_fd >= 0) {
    if (ani_haptic_ff_id >= 0) {
      ioctl(ani_haptic_ff_fd, EVIOCRMFF, ani_haptic_ff_id);
      ani_haptic_ff_id = -1;
    }
    close(ani_haptic_ff_fd);
    ani_haptic_ff_fd = -1;
  }
  pthread_mutex_unlock(&ani_haptic_lock);
}

//-- SEND ATOUCH CUSTOM MESSAGE
byte atouch_send_message(dword msg) {
  if (atouch_winmsg_push(msg)) {
    ev_post_message(atouch_message_code, 0);
    return 1;
  }
  
  return 0;
}

//-- Clear Queue
void ui_clear_key_queue_ex() {
  pthread_mutex_lock(&key_queue_mutex);
  key_queue_len = 0;
  evtouch_q_len = 0;
  pthread_mutex_unlock(&key_queue_mutex);
  atouch_winmsg_n = 0;
}
void ui_clear_key_queue() {
  pthread_mutex_lock(&key_queue_mutex);
  key_queue_len = 0;
  evtouch_q_len = 0;
  pthread_mutex_unlock(&key_queue_mutex);
  
  if (atouch_winmsg_n > 0) {
    ev_post_message(atouch_message_code, 0);
  }
}

/* ---- Full-Screen Touch Coordinate Mapping (Physical Panel -> Logical Rotated Canvas) ---- */
static void ev_apply_touch_rot(int * x, int * y) {
  int rot = ani_settings_get_touch_rot();
  if (rot == 0) return;
  int pw = ag_phys_w();
  int ph = ag_phys_h();
  if (pw <= 1 || ph <= 1) return;
  int rx = *x;
  int ry = *y;
  if (rx < 0) rx = 0;
  if (rx >= pw) rx = pw - 1;
  if (ry < 0) ry = 0;
  if (ry >= ph) ry = ph - 1;
  int nx = rx, ny = ry;
  if (rot == 90) {
    /* Display 90 CW: px = pw - 1 - ly, py = lx  =>  lx = py, ly = pw - 1 - px */
    nx = ry;
    ny = pw - 1 - rx;
  } else if (rot == 180) {
    nx = pw - 1 - rx;
    ny = ph - 1 - ry;
  } else if (rot == 270) {
    /* Display 270 CW: px = ly, py = ph - 1 - lx  =>  lx = ph - 1 - py, ly = px */
    nx = ph - 1 - ry;
    ny = rx;
  }
  *x = nx;
  *y = ny;
}

//-- Wait For Key
int ui_wait_key() {
  pthread_mutex_lock(&key_queue_mutex);
  int key = 0;
  
  while (key_queue_len == 0) {
    pthread_cond_wait(&key_queue_cond, &key_queue_mutex);
  }
  
  key = key_queue[0];
  key_queue_len--;
  if (key_queue_len > 0) {
    memmove(&key_queue[0], &key_queue[1], sizeof(int) * (size_t) key_queue_len);
  }

  if (key == evtouch_code && evtouch_q_len > 0) {
    evtouch_x     = evtouch_q[0].x;
    evtouch_y     = evtouch_q[0].y;
    evtouch_state = evtouch_q[0].state;
    ev_apply_touch_rot(&evtouch_x, &evtouch_y);
    evtouch_q_len--;
    if (evtouch_q_len > 0) {
      memmove(&evtouch_q[0], &evtouch_q[1], sizeof(ATOUCH_QITEM) * (size_t) evtouch_q_len);
    }
  }
  
  pthread_mutex_unlock(&key_queue_mutex);
  if (ag_backend() == 3 && key != atouch_message_code) {
    ag_android_keep_awake();
  }
  return key;
}

//-- AROMA Input Handler
int atouch_wait(ATEV * atev) {
  return atouch_wait_ex(atev, 0);
}
static volatile int volume_down_pressed = 0;
static volatile int volume_up_pressed   = 0;
static volatile int power_key_pressed   = 0;
static volatile unsigned int rot_combo_gen = 0;

static void * aroma_rot_combo_thread(void * arg) {
  unsigned int my_gen = (unsigned int)(uintptr_t) arg;
  int elapsed_ms = 0;
  while (elapsed_ms < 3000) {
    usleep(100000);
    elapsed_ms += 100;
    if (rot_combo_gen != my_gen || !volume_up_pressed || !volume_down_pressed || power_key_pressed) {
      return NULL;
    }
  }
  if (rot_combo_gen == my_gen && volume_up_pressed == 1 && volume_down_pressed == 1 && !power_key_pressed) {
    volume_up_pressed   = 2;
    volume_down_pressed = 2;
    int deg = ani_settings_cycle_touch_rot();
    LOGS("Full-Screen Rotation cycled to %d deg (Vol+ + Vol- 3s combo)\n", deg);
    vibrate(35);
    ani_audio_play("ok");
    usleep(80000);
    vibrate(35);
    atouch_send_message(aw_msg(7, 0, 0, 0));
  }
  return NULL;
}

static void aroma_start_rot_combo_timer(void) {
  unsigned int g = ++rot_combo_gen;
  pthread_t t;
  if (pthread_create(&t, NULL, aroma_rot_combo_thread, (void *)(uintptr_t) g) == 0) {
    pthread_detach(t);
  }
}

static void aroma_do_screenshot() {
  rot_combo_gen++;
  vibrate(30);
  ani_audio_play("shutter");
  LOGS("PRINT SCREEN...\n");
  ag_takescreenshoot();
  usleep(80000);
  vibrate(30);
  volume_down_pressed = 2;
  power_key_pressed = 2;
}

int atouch_wait_ex(ATEV * atev, byte calibratingtouch) {
  atev->x = -1;
  atev->y = -1;
  
  while (1) {
    int key = ui_wait_key();
    
    //-- Custom Message
    if (key == atouch_message_code) {
      atev->msg = atouch_winmsg_get(1);
      atev->d   = 0;
      atev->x   = 0;
      atev->y   = 0;
      atev->k   = 0;
      return ATEV_MESSAGE;
    }
    
    atev->d = ui_key_pressed(key);
    atev->k = key;
    
    if (key == evtouch_code) {
      if ((evtouch_x > 0) && (evtouch_y > 0)) {
        atev->x = evtouch_x;
        atev->y = evtouch_y;
        
        switch (evtouch_state) {
          case 1:
            return ATEV_MOUSEDN;
            break;
            
          case 2:
            return ATEV_MOUSEMV;
            break;
            
          default:
            return ATEV_MOUSEUP;
            break;
        }
      }
    }
    else if (key == KEY_VOLUMEUP) {
      if (atev->d) {
        if (volume_up_pressed != 2) {
          volume_up_pressed = 1;
          if (volume_down_pressed == 1 && !power_key_pressed) {
            aroma_start_rot_combo_timer();
          }
        }
        continue;
      }
      else {
        int was = volume_up_pressed;
        volume_up_pressed = 0;
        rot_combo_gen++;
        if (was == 2) {
          continue;
        }
      }
    }
    else if (key == KEY_VOLUMEDOWN) {
      if (atev->d) {
        if (power_key_pressed) {
          if (power_key_pressed == 1) {
            aroma_do_screenshot();
          }
          volume_down_pressed = 2;
          power_key_pressed = 2;
        }
        else if (volume_down_pressed != 2) {
          volume_down_pressed = 1;
          if (volume_up_pressed == 1) {
            aroma_start_rot_combo_timer();
          }
        }
        continue;
      }
      else {
        int was = volume_down_pressed;
        volume_down_pressed = 0;
        rot_combo_gen++;
        if (was == 2) {
          continue;
        }
      }
    }
    else if (key == KEY_POWER) {
      if (atev->d) {
        rot_combo_gen++;
        if (volume_down_pressed) {
          if (volume_down_pressed == 1) {
            aroma_do_screenshot();
          }
          volume_down_pressed = 2;
          power_key_pressed = 2;
        }
        else if (power_key_pressed != 2) {
          power_key_pressed = 1;
        }
        continue;
      }
      else {
        int was = power_key_pressed;
        power_key_pressed = 0;
        if (was == 2) {
          continue;
        }
        vibrate(30);
      }
    }

    if (key == evtouch_code) {
      continue;
    }
    else if ((key != 0) && (key == acfg()->ckey_up)) {
      return ATEV_UP;
    }
    else if ((key != 0) && (key == acfg()->ckey_down)) {
      return ATEV_DOWN;
    }
    else if ((key != 0) && (key == acfg()->ckey_select)) {
      return ATEV_SELECT;
    }
    else if ((key != 0) && (key == acfg()->ckey_back)) {
      return ATEV_BACK;
    }
    else if ((key != 0) && (key == acfg()->ckey_menu)) {
      return ATEV_MENU;
    }
    else {
      /* DEFINED KEYS */
      switch (key) {
          /* RIGHT */
        case KEY_RIGHT:
          return ATEV_RIGHT;
          break;
          
          /* LEFT */
        case KEY_LEFT:
          return ATEV_LEFT;
          break;
          
          /* DOWN */
        case KEY_DOWN:
        case KEY_CAPSLOCK:
        case KEY_VOLUMEDOWN:
          return ATEV_DOWN;
          break;
          
          /* UP */
        case KEY_UP:
        case KEY_LEFTSHIFT:
        case KEY_VOLUMEUP:
          return ATEV_UP;
          break;
          
          /* SELECT */
        case KEY_LEFTBRACE:
        case KEY_POWER:
        case KEY_HOME:
        case BTN_MOUSE:
        case KEY_ENTER:
        case KEY_CENTER:
        case KEY_CAMERA:
        case KEY_F21:
        case KEY_SEND:
        case KEY_END:
          return ATEV_SELECT;
          break;
          
          /* SHOW MENU */
        case KEY_SEARCH:
        case 229:
        case KEY_MENU:
          return ATEV_MENU;
          break;
          
          /* BACK */
        case KEY_BACKSPACE:
        case KEY_BACK:
          return ATEV_BACK;
          break;
      }
    }
  }
  
  return 0;
}
//--
