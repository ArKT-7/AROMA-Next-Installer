/*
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
 * Declarative Wizard State Store, Condition Evaluator, Template Interpolator,
 * and .prop / shell-safe install.env Serializers.
 *
 * Pure C11 with zero Android/UI dependencies so it can be unit-tested on host
 * and linked directly into aroma_installer across all architectures.
 */

#ifndef __ANI_WIZARD_EVAL_H__
#define __ANI_WIZARD_EVAL_H__

#include <stddef.h>

typedef struct {
  char * key;
  char * val;
  int    is_internal; /* 1 = built-in/probe var (excluded from user summary unless listed) */
} ani_wiz_entry_t;

typedef struct {
  ani_wiz_entry_t * entries;
  size_t count;
  size_t cap;
} ani_wiz_state_t;

void         ani_wiz_state_init(ani_wiz_state_t * st);
void         ani_wiz_state_free(ani_wiz_state_t * st);
int          ani_wiz_state_set(ani_wiz_state_t * st, const char * key, const char * val, int is_internal);
const char * ani_wiz_state_get(const ani_wiz_state_t * st, const char * key);
int          ani_wiz_state_has(const ani_wiz_state_t * st, const char * key);

/*
 * Evaluate a boolean condition expression (visible_if / enabled_if):
 *   Operators (lowest to highest precedence):
 *     ||  (logical OR)
 *     &&  (logical AND)
 *     !   (logical NOT)
 *     == != >= <= > < ~= (substring match)
 *     ( ... ) grouping
 *   An empty or NULL expression evaluates to 1 (true).
 */
int ani_wiz_eval_cond(const ani_wiz_state_t * st, const char * expr);

/*
 * Interpolate {{key}} and {{key|fallback}} tokens in src into out.
 */
void ani_wiz_interpolate(const ani_wiz_state_t * st, const char * src, char * out, size_t out_sz);

/*
 * Write state entries to a classic AROMA .prop file (key=val) and/or a
 * POSIX shell-sourceable install.env file (export KEY='val').
 * Returns 1 on success, 0 on error.
 */
int ani_wiz_write_prop(const ani_wiz_state_t * st, const char * filepath, int include_internal);
int ani_wiz_write_env(const ani_wiz_state_t * st, const char * filepath, int include_internal);

#endif /* __ANI_WIZARD_EVAL_H__ */
