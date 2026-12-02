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
 * USB-C LAN / Ethernet & Network Reachability Support for Online ANI Modules.
 *
 * - In Recovery (BOOTMODE=0): scans /sys/class/net for wired USB-C Ethernet
 *   adapters (eth*, usb*, enx*, enp*, rndis*). If detected without an IP,
 *   brings the link up and runs DHCP (udhcpc / busybox udhcpc / dhcpcd) plus
 *   fallback DNS (/etc/resolv.conf -> 1.1.1.1 / 8.8.8.8).
 * - Verifies actual internet connectivity via non-blocking TCP connect() to
 *   1.1.1.1:443 (fallback 8.8.8.8:53).
 * - In Android App Mode (BOOTMODE=1): reuses active Wi-Fi / Mobile Data.
 */

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../aroma.h"

static char ani_net_iface_buf[96]   = "none";
static char ani_net_detail_buf[256] = "Not checked yet";

static byte ani_net_safe_ifname(const char * name) {
  if (!name || !name[0] || strlen(name) > 31) return 0;
  const char * p;
  for (p = name; *p; p++) {
    unsigned char c = (unsigned char) *p;
    if (!isalnum(c) && c != '_' && c != '-' && c != '.') return 0;
  }
  return 1;
}

static byte ani_net_is_wired_name(const char * name) {
  return (strncmp(name, "eth", 3) == 0 ||
          strncmp(name, "usb", 3) == 0 ||
          strncmp(name, "enx", 3) == 0 ||
          strncmp(name, "enp", 3) == 0 ||
          strncmp(name, "rndis", 5) == 0);
}

static byte ani_net_is_wifi_name(const char * name) {
  return (strncmp(name, "wlan", 4) == 0 || strncmp(name, "swlan", 5) == 0);
}

static byte ani_net_is_mobile_name(const char * name) {
  return (strncmp(name, "rmnet", 5) == 0 ||
          strncmp(name, "ccmni", 5) == 0 ||
          strncmp(name, "wwan", 4) == 0);
}

static byte ani_net_read_sysfs_small(const char * path, char * out, size_t out_sz) {
  FILE * f = fopen(path, "r");
  if (!f) return 0;
  out[0] = '\0';
  if (fgets(out, (int) out_sz, f) == NULL) {
    fclose(f);
    return 0;
  }
  fclose(f);
  size_t len = strlen(out);
  while (len > 0 && (out[len - 1] == '\n' || out[len - 1] == '\r' || out[len - 1] == ' ')) {
    out[--len] = '\0';
  }
  return 1;
}

static byte ani_net_tcp_reachable(const char * ip, int port, int timeout_ms) {
  int sock = socket(AF_INET, SOCK_STREAM, 0);
  if (sock < 0) return 0;

  int flags = fcntl(sock, F_GETFL, 0);
  if (flags >= 0) {
    fcntl(sock, F_SETFL, flags | O_NONBLOCK);
  }

  struct sockaddr_in sa;
  memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET;
  sa.sin_port   = htons((uint16_t) port);
  if (inet_pton(AF_INET, ip, &sa.sin_addr) != 1) {
    close(sock);
    return 0;
  }

  int rc = connect(sock, (struct sockaddr *) &sa, sizeof(sa));
  if (rc == 0) {
    close(sock);
    return 1;
  }
  if (errno != EINPROGRESS) {
    close(sock);
    return 0;
  }

  struct pollfd pfd;
  pfd.fd      = sock;
  pfd.events  = POLLOUT;
  pfd.revents = 0;
  rc = poll(&pfd, 1, timeout_ms);
  if (rc > 0 && (pfd.revents & POLLOUT)) {
    int err = 0;
    socklen_t errlen = sizeof(err);
    if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &err, &errlen) == 0 && err == 0) {
      close(sock);
      return 1;
    }
  }

  close(sock);
  return 0;
}

static byte ani_net_internet_ok(int timeout_ms) {
  if (ani_net_tcp_reachable("1.1.1.1", 443, timeout_ms)) return 1;
  if (ani_net_tcp_reachable("8.8.8.8", 53, timeout_ms))  return 1;
  return 0;
}

static void ani_net_ensure_resolv_conf(void) {
  struct stat st;
  if (stat("/etc/resolv.conf", &st) == 0 && st.st_size > 10) {
    return;
  }
  FILE * f = fopen("/etc/resolv.conf", "w");
  if (f) {
    fprintf(f, "nameserver 1.1.1.1\nnameserver 8.8.8.8\n");
    fclose(f);
  }
}

static void ani_net_scan_ifaces(char * wired_out, size_t wired_sz,
                                char * wifi_out,  size_t wifi_sz,
                                char * mob_out,   size_t mob_sz) {
  wired_out[0] = '\0';
  wifi_out[0]  = '\0';
  mob_out[0]   = '\0';

  DIR * d = opendir("/sys/class/net");
  if (!d) return;

  struct dirent * de;
  while ((de = readdir(d)) != NULL) {
    const char * nm = de->d_name;
    if (nm[0] == '.' || strcmp(nm, "lo") == 0) continue;
    if (!ani_net_safe_ifname(nm)) continue;

    char p[160], state[32] = "";
    snprintf(p, sizeof(p), "/sys/class/net/%s/operstate", nm);
    ani_net_read_sysfs_small(p, state, sizeof(state));
    byte is_up = (strcmp(state, "up") == 0 || strcmp(state, "unknown") == 0);

    if (ani_net_is_wired_name(nm)) {
      if (wired_out[0] == '\0' || is_up) {
        snprintf(wired_out, wired_sz, "%s", nm);
      }
    }
    else if (ani_net_is_wifi_name(nm)) {
      if (wifi_out[0] == '\0' || is_up) {
        snprintf(wifi_out, wifi_sz, "%s", nm);
      }
    }
    else if (ani_net_is_mobile_name(nm)) {
      if (mob_out[0] == '\0' || is_up) {
        snprintf(mob_out, mob_sz, "%s", nm);
      }
    }
  }
  closedir(d);
}

static void ani_net_try_bringup_wired(const char * ifname) {
  if (!ani_net_safe_ifname(ifname)) return;
  char cmd[256];

  /* Bring link UP */
  snprintf(cmd, sizeof(cmd),
           "(ip link set %s up 2>/dev/null || ifconfig %s up 2>/dev/null) >/dev/null 2>&1",
           ifname, ifname);
  (void) system(cmd);

  /* Brief settle for USB-C Ethernet PHY negotiation */
  usleep(350000);

  /* Attempt DHCP lease via whichever client recovery ships */
  snprintf(cmd, sizeof(cmd),
           "(udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
           "busybox udhcpc -i %s -n -q -t 3 -T 1 2>/dev/null || "
           "dhcpcd -1 -t 5 %s 2>/dev/null) >/dev/null 2>&1",
           ifname, ifname, ifname);
  (void) system(cmd);

  ani_net_ensure_resolv_conf();
}

byte ani_net_probe(byte try_bringup, char * iface_out, size_t iface_sz) {
  char wired[48], wifi[48], mob[48];
  ani_net_scan_ifaces(wired, sizeof(wired), wifi, sizeof(wifi), mob, sizeof(mob));

  /* Fast path: check if internet is already reachable */
  if (ani_net_internet_ok(1200)) {
    if (wired[0] != '\0') {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (USB-C LAN)", wired);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via USB-C LAN / Ethernet (%s)", wired);
    }
    else if (wifi[0] != '\0') {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (Wi-Fi)", wifi);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via Wi-Fi (%s)", wifi);
    }
    else if (mob[0] != '\0') {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (Mobile)", mob);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via Mobile Data (%s)", mob);
    }
    else if (a_volkey_mode() || ag_backend() == 3) {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "BOOTMODE=1 (Android)");
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via Android Network Stack (BOOTMODE=1)");
    }
    else {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "active");
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf), "Online");
    }
    if (iface_out && iface_sz > 0) {
      snprintf(iface_out, iface_sz, "%s", ani_net_iface_buf);
    }
    return 1;
  }

  /* Recovery bring-up path for USB-C LAN / Ethernet adapters */
  if (try_bringup && !a_volkey_mode() && ag_backend() != 3 && wired[0] != '\0') {
    ani_net_try_bringup_wired(wired);
    if (ani_net_internet_ok(1600)) {
      snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (USB-C LAN)", wired);
      snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
               "Online via USB-C LAN / Ethernet (%s, DHCP ready)", wired);
      if (iface_out && iface_sz > 0) {
        snprintf(iface_out, iface_sz, "%s", ani_net_iface_buf);
      }
      return 1;
    }
    snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "%s (no IP)", wired);
    snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
             "USB-C LAN adapter (%s) detected, but DHCP/Internet failed. Check Ethernet cable or install in Android App Mode (BOOTMODE=1).",
             wired);
  }
  else if (a_volkey_mode() || ag_backend() == 3) {
    snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "none");
    snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
             "Offline in BOOTMODE=1. Please enable Wi-Fi or Mobile Data and retry.");
  }
  else {
    snprintf(ani_net_iface_buf, sizeof(ani_net_iface_buf), "none");
    snprintf(ani_net_detail_buf, sizeof(ani_net_detail_buf),
             "No USB-C LAN / Ethernet adapter or kernel driver available in this recovery. Install in Android App Mode (BOOTMODE=1) instead.");
  }

  if (iface_out && iface_sz > 0) {
    snprintf(iface_out, iface_sz, "%s", ani_net_iface_buf);
  }
  return 0;
}

const char * ani_net_last_iface(void) {
  return ani_net_iface_buf;
}

const char * ani_net_last_detail(void) {
  return ani_net_detail_buf;
}
