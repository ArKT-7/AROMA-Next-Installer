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

#ifndef __AUI_WIZARD_H__
#define __AUI_WIZARD_H__

#include "aui_internal.h"

#define AROMA_WIZARD_JSON     "META-INF/com/google/android/ani-wizard.json"
#define AROMA_WIZARD_JSON_ALT "META-INF/com/google/android/aroma/ani-wizard.json"

/* Run a declarative ani-wizard.json loaded from the active ZIP archive.
 * Returns 1 on normal completion/exit, 0 on fatal parse/load error. */
byte aui_wizard_run_zip(const char * zpath);

/* Edify built-in: wizard("path/in/zip.json") */
Value * AROMA_WIZARD(const char * name, State * state, int argc, Expr * argv[]);

#endif /* __AUI_WIZARD_H__ */
