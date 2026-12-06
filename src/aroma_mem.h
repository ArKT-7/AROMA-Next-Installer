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
 * Safe OOM-checked allocation wrappers & strict-aliasing-clean free() macro.
 */

#ifndef __AROMA_MEM_H__
#define __AROMA_MEM_H__

#include <stddef.h>

#define __CURR_FILE() __FILE__
#define __CURR_LINE() __LINE__

#ifndef _AROMA_NODEBUG
void * aroma_malloc(size_t size, long line, const char * filename);
void * aroma_calloc(size_t nmemb, size_t size, long line, const char * filename);
void * aroma_realloc(void * ptr, size_t size, long line, const char * filename);
void   aroma_memory_debug_init(void);
void   aroma_dump_malloc(void);
#else
void * aroma_malloc(size_t size);
void * aroma_calloc(size_t nmemb, size_t size);
void * aroma_realloc(void * ptr, size_t size);
#endif

void aroma_free_raw(void * ptr);
void aroma_free(void ** ptr);
void aroma_memory_parentpid(int parent_pid);
void aroma_memory_terminate(const char * message);

#ifndef malloc

#ifndef _AROMA_NODEBUG
#define malloc(x)      aroma_malloc((x), __CURR_LINE(), __CURR_FILE())
#define calloc(n, s)   aroma_calloc((n), (s), __CURR_LINE(), __CURR_FILE())
#define realloc(x, s)  aroma_realloc((x), (s), __CURR_LINE(), __CURR_FILE())
#else
#define malloc(x)      aroma_malloc((x))
#define calloc(n, s)   aroma_calloc((n), (s))
#define realloc(x, s)  aroma_realloc((x), (s))
#endif

/* Strict-aliasing-safe free(): fast-paths NULL and clears pointer after release */
#define free(x) do { \
  void * _aroma_fp_ = (void *)(x); \
  if (_aroma_fp_ != NULL) { \
    aroma_free_raw(_aroma_fp_); \
    (x) = NULL; \
  } \
} while (0)

#endif /* malloc */

#endif /* __AROMA_MEM_H__ */
