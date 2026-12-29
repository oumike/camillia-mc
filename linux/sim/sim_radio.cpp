// SPDX-License-Identifier: GPL-3.0-or-later
#include "sim/sim_radio.h"

#include <dirent.h>
#include <errno.h>
#include <esp_random.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

// One datagram socket per running copy, named after its process, in here.
static constexpr char kDir[] = "/tmp/camillia-mc-sim";

static sockaddr_un pathAddr(const char* name) {
  sockaddr_un a = {};
  a.sun_family = AF_UNIX;
  snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", kDir, name);
  return a;
}

uint32_t SimRadio::getRngSeed() { return esp_random(); }

bool SimRadio::open() {
  if (fd_ >= 0) return true;
  const int fd = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) return false;
  mkdir(kDir, 0700);
  snprintf(name_, sizeof name_, "%ld", (long)getpid());
  const sockaddr_un a = pathAddr(name_);
  unlink(a.sun_path);
  if (bind(fd, (const sockaddr*)&a, sizeof a) != 0) {
    perror("[sim] bind");
    close(fd);
    return false;
  }
  fd_ = fd;
  printf("[sim] simulated radio at %s\n", a.sun_path);
  return true;
}

int SimRadio::recvRaw(uint8_t* bytes, int sz) {
  if (!open()) return 0;
  uint8_t buf[256];
  const ssize_t n = recv(fd_, buf, sizeof buf, 0);
  if (n <= 0 || n > sz) return 0;
  memcpy(bytes, buf, (size_t)n);
  n_recv++;
  return (int)n;
}

bool SimRadio::startSendRaw(const uint8_t* bytes, int len) {
  if (!open() || len <= 0) return false;
  DIR* d = opendir(kDir);
  if (!d) return false;
  while (const dirent* e = readdir(d)) {
    if (e->d_name[0] == '.' || strcmp(e->d_name, name_) == 0) continue;
    const sockaddr_un a = pathAddr(e->d_name);
    // A copy that has gone leaves its socket's name behind.
    if (sendto(fd_, bytes, (size_t)len, 0, (const sockaddr*)&a, sizeof a) < 0 && errno == ECONNREFUSED) {
      unlink(a.sun_path);
    }
  }
  closedir(d);
  sending_ = true;
  sent_at_ = millis();
  air_ms_ = getEstAirtimeFor(len);
  n_sent++;
  return true;
}

bool SimRadio::isSendComplete() { return sending_ && millis() - sent_at_ >= air_ms_; }
