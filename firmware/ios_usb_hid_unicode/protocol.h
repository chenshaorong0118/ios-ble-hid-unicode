// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

using Emit = bool (*)(uint8_t, const uint8_t *, uint8_t, unsigned);

// Decode one scalar, rejecting overlong, truncated, surrogate and out-of-range UTF-8.
static bool decode(const uint8_t *&p, uint32_t &v) {
  uint8_t b = *p++;
  if (b < 0x80) { v=b; return v>=32 && v!=127; }
  if (b<0xc2 || b>0xf4) return false;
  int n = b<0xe0 ? 1 : b<0xf0 ? 2 : 3;
  v = b & (0x3f >> n);
  for (int i=0; i<n; ++i) {
    if ((*p & 0xc0)!=0x80) return false;
    v = (v<<6) | (*p++ & 63);
  }
  return (n!=2 || v>=0x800) && (n!=3 || v>=0x10000) &&
         !(v>=0xd800 && v<=0xdfff) && v<=0x10ffff;
}

static const char *command(char *s, Emit emit) {
  if (!strcmp(s,"enter")) {
    uint8_t key[8] = {0,0,0x28};
    return emit(10,key,8,40) ? "OK" : "ERR USB";
  }
  bool pair = !strncmp(s,"pair:",5);
  if (!pair && strncmp(s,"w:",2)) return "ERR command";
  const uint8_t *text = (const uint8_t*)s + (pair ? 5 : 2);
  if (!*text) return "ERR empty";
  uint32_t cp;
  // Validate the entire line before typing any prefix.
  for (auto p=text; *p;) if (!decode(p,cp)) return "ERR UTF-8";
  for (auto p=text; *p;) {
    if (!decode(p,cp)) return "ERR UTF-8";
    bool two = cp>0xffff;
    uint16_t a=two ? 0xd800+((cp-0x10000)>>10) : cp;
    uint16_t b=0xdc00+(cp & 1023);
    uint8_t bytes[] = {uint8_t(a),uint8_t(a>>8),uint8_t(b),uint8_t(b>>8)};
    if (two && pair) {
      if (!emit(12,bytes,4,25)) return "ERR USB";
    } else {
      if (!emit(11,bytes,2,15)) return "ERR USB";
      if (two && !emit(11,bytes+2,2,15)) return "ERR USB";
    }
  }
  return "OK";
}
