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
 * minzip wrapper for AROMA Installer
 *
 */

#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include "../../libs/minzip/Zip.h"
#include "../aroma.h"

/*****************************[ GLOBAL VARIABLES ]*****************************/
static ZipArchive zip;
static pthread_mutex_t az_lock = PTHREAD_MUTEX_INITIALIZER;

/*********************************[ FUNCTIONS ]********************************/
//-- AROMA ZIP Init
byte az_init(const char * filename) {
  pthread_mutex_lock(&az_lock);
  if (mzOpenZipArchive(filename, &zip) != 0) {
    pthread_mutex_unlock(&az_lock);
    return 0;
  }
  
  mkdir(AROMA_TMP, 0755);
  pthread_mutex_unlock(&az_lock);
  return 1;
}

//-- AROMA ZIP Close
void az_close() {
  pthread_mutex_lock(&az_lock);
  mzCloseZipArchive(&zip);
  pthread_mutex_unlock(&az_lock);
}

//-- Check ZIP Entry Exists
byte az_entry_exists(const char * zpath) {
  pthread_mutex_lock(&az_lock);
  byte ok = (mzFindZipEntry(&zip, zpath) != NULL) ? 1 : 0;
  pthread_mutex_unlock(&az_lock);
  return ok;
}

//-- Extract To Memory
byte az_readmem(AZMEM * out, const char * zpath, byte bytesafe) {
  char z_path[256];
  snprintf(z_path, sizeof(z_path) - 1, "%s", zpath);
  pthread_mutex_lock(&az_lock);
  const ZipEntry * se = mzFindZipEntry(&zip, z_path);
  
  if (se == NULL) {
    pthread_mutex_unlock(&az_lock);
    return 0;
  }
  
  out->sz   = se->uncompLen + (bytesafe ? 0 : 1);
  out->data = malloc(out->sz);
  if (!out->data) {
    pthread_mutex_unlock(&az_lock);
    return 0;
  }
  
  if (!mzReadZipEntry(&zip, se, out->data, se->uncompLen)) {
    free(out->data);
    pthread_mutex_unlock(&az_lock);
    return 0;
  }
  
  if (!bytesafe) {
    out->data[se->uncompLen] = '\0';
  }
  
  pthread_mutex_unlock(&az_lock);
  return 1;
}

//-- Extract To File
byte az_extract(const char * zpath, const char * dest) {
  pthread_mutex_lock(&az_lock);
  const ZipEntry * zdata = mzFindZipEntry(&zip, zpath);
  
  if (zdata == NULL) {
    pthread_mutex_unlock(&az_lock);
    return 0;
  }
  
  unlink(dest);
  int fd = creat(dest, 0755);
  
  if (fd < 0) {
    pthread_mutex_unlock(&az_lock);
    return 0;
  }
  
  byte ok = mzExtractZipEntryToFile(&zip, zdata, fd);
  close(fd);
  pthread_mutex_unlock(&az_lock);
  return ok;
}