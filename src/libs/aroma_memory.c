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

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <signal.h>

#ifndef _AROMA_NODEBUG
#include <pthread.h>

/*
 * Lightweight, thread-safe in-memory allocation tracker (replaces the old
 * /tmp/aroma-memory/<addr> per-allocation file approach).
 */
#define AROMA_MEM_BUCKETS 16384 /* Power of two */

typedef struct {
  void       * ptr;
  size_t       size;
  long         line;
  const char * filename;
  uint8_t      state; /* 0 = empty, 1 = occupied, 2 = tombstone */
} aroma_mem_slot_t;

static aroma_mem_slot_t g_mem_table[AROMA_MEM_BUCKETS];
static pthread_mutex_t  g_mem_lock = PTHREAD_MUTEX_INITIALIZER;

static inline size_t aroma_mem_hash(const void * ptr) {
  uintptr_t v = (uintptr_t) ptr;
  v ^= v >> 16;
  v *= (uintptr_t) 0x45d9f3bU;
  v ^= v >> 16;
  return (size_t) (v & (AROMA_MEM_BUCKETS - 1));
}

static void aroma_track_add(void * ptr, size_t sz, long line, const char * filename) {
  if (!ptr) return;
  pthread_mutex_lock(&g_mem_lock);
  size_t idx = aroma_mem_hash(ptr);
  size_t first_tomb = AROMA_MEM_BUCKETS;
  for (size_t probe = 0; probe < AROMA_MEM_BUCKETS; probe++) {
    size_t i = (idx + probe) & (AROMA_MEM_BUCKETS - 1);
    if (g_mem_table[i].state == 1 && g_mem_table[i].ptr == ptr) {
      g_mem_table[i].size     = sz;
      g_mem_table[i].line     = line;
      g_mem_table[i].filename = filename;
      pthread_mutex_unlock(&g_mem_lock);
      return;
    }
    if (g_mem_table[i].state == 2 && first_tomb == AROMA_MEM_BUCKETS) {
      first_tomb = i;
    } else if (g_mem_table[i].state == 0) {
      size_t dst = (first_tomb < AROMA_MEM_BUCKETS) ? first_tomb : i;
      g_mem_table[dst].ptr      = ptr;
      g_mem_table[dst].size     = sz;
      g_mem_table[dst].line     = line;
      g_mem_table[dst].filename = filename;
      g_mem_table[dst].state    = 1;
      pthread_mutex_unlock(&g_mem_lock);
      return;
    }
  }
  pthread_mutex_unlock(&g_mem_lock);
}

static void aroma_track_del(void * ptr) {
  if (!ptr) return;
  pthread_mutex_lock(&g_mem_lock);
  size_t idx = aroma_mem_hash(ptr);
  for (size_t probe = 0; probe < AROMA_MEM_BUCKETS; probe++) {
    size_t i = (idx + probe) & (AROMA_MEM_BUCKETS - 1);
    if (g_mem_table[i].state == 0) break;
    if (g_mem_table[i].state == 1 && g_mem_table[i].ptr == ptr) {
      g_mem_table[i].ptr   = NULL;
      g_mem_table[i].state = 2;
      break;
    }
  }
  pthread_mutex_unlock(&g_mem_lock);
}

void aroma_memory_debug_init(void) {
  pthread_mutex_lock(&g_mem_lock);
  memset(g_mem_table, 0, sizeof(g_mem_table));
  pthread_mutex_unlock(&g_mem_lock);
}

void aroma_dump_malloc(void) {
  pthread_mutex_lock(&g_mem_lock);
  size_t leaks = 0;
  size_t bytes = 0;
  printf("\n===================================================\n");
  printf(  "|                   LEAK INFO:                    |\n");
  printf(  "===================================================\n");
  for (size_t i = 0; i < AROMA_MEM_BUCKETS; i++) {
    if (g_mem_table[i].state == 1) {
      printf("[0x%llx %zub] = \"%s\" LINE %ld\n",
             (unsigned long long)(uintptr_t) g_mem_table[i].ptr,
             g_mem_table[i].size,
             g_mem_table[i].filename ? g_mem_table[i].filename : "?",
             g_mem_table[i].line);
      leaks++;
      bytes += g_mem_table[i].size;
    }
  }
  printf("Total active allocations: %zu (%zu bytes)\n", leaks, bytes);
  printf("===================================================\n\n");
  pthread_mutex_unlock(&g_mem_lock);
}
#endif /* !_AROMA_NODEBUG */

static int aroma_parent_pid = 0;

void aroma_memory_parentpid(int parent_pid) {
  aroma_parent_pid = parent_pid;
}

void aroma_memory_terminate(const char * message) {
  fprintf(stderr, "\n\naroma/FATAL-ERROR: %s\n\n", message ? message : "Out Of Memory");
  fflush(stderr);
  fflush(stdout);

#ifdef SIGCONT
  if (aroma_parent_pid > 1) {
    kill(aroma_parent_pid, SIGCONT);
  }
#endif

  exit(EXIT_FAILURE);
}

void * aroma_malloc(size_t size
#ifndef _AROMA_NODEBUG
                    , long line, const char * filename
#endif
                   ) {
  void * ret = malloc(size ? size : 1);
  if (!ret) {
    aroma_memory_terminate("Out Of Memory (malloc)");
  }
#ifndef _AROMA_NODEBUG
  aroma_track_add(ret, size, line, filename);
#endif
  return ret;
}

void * aroma_calloc(size_t nmemb, size_t size
#ifndef _AROMA_NODEBUG
                    , long line, const char * filename
#endif
                   ) {
  if (nmemb > 0 && size > SIZE_MAX / nmemb) {
    aroma_memory_terminate("Allocation Overflow (calloc)");
  }
  void * ret = calloc(nmemb ? nmemb : 1, size ? size : 1);
  if (!ret) {
    aroma_memory_terminate("Out Of Memory (calloc)");
  }
#ifndef _AROMA_NODEBUG
  aroma_track_add(ret, nmemb * size, line, filename);
#endif
  return ret;
}

void * aroma_realloc(void * ptr, size_t size
#ifndef _AROMA_NODEBUG
                     , long line, const char * filename
#endif
                    ) {
  if (size == 0) {
#ifndef _AROMA_NODEBUG
    aroma_track_del(ptr);
#endif
    free(ptr);
    return NULL;
  }

#ifndef _AROMA_NODEBUG
  aroma_track_del(ptr);
#endif
  void * ret = realloc(ptr, size);
  if (!ret) {
    aroma_memory_terminate("Out Of Memory (realloc)");
  }
#ifndef _AROMA_NODEBUG
  aroma_track_add(ret, size, line, filename);
#endif
  return ret;
}

void aroma_free_raw(void * ptr) {
  if (!ptr) return;
#ifndef _AROMA_NODEBUG
  aroma_track_del(ptr);
#endif
  free(ptr);
}

void aroma_free(void ** ptr) {
  if (ptr && *ptr != NULL) {
    aroma_free_raw(*ptr);
    *ptr = NULL;
  }
}
