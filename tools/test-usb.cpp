// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <stdio.h>
#include "../firmware/ios_usb_hid_unicode/protocol.h"

struct Event { uint8_t id, data[8], n; unsigned hold; };
static Event events[8];
static int used;
static bool accept=true;
static bool capture(uint8_t id, const uint8_t *data, uint8_t n, unsigned hold) {
  assert(used<8 && n<=8);
  auto &e=events[used++];
  e.id=id; e.n=n; e.hold=hold; memcpy(e.data,data,n);
  return accept;
}
static void check(const char *text,int count) {
  used=0;
  char line[256]; strcpy(line,text);
  const char *result=command(line,capture);
  assert((!strcmp(result,"OK"))==(count>0) && used==count);
}
int main() {
  check("w:A中中",3);
  assert(events[0].id==11 && events[0].n==2 && events[0].data[0]==65);
  for(int i=1;i<=2;i++) {
    assert(events[i].data[0]==0x2d && events[i].data[1]==0x4e && events[i].hold==15);
  }
  check("w:\xf0\x9f\xa5\xb9",2);
  assert(events[0].data[0]==0x3e && events[0].data[1]==0xd8);
  assert(events[1].data[0]==0x79 && events[1].data[1]==0xdd);
  check("pair:\xf0\x9f\xa5\xb9",1);
  assert(events[0].id==12 && events[0].n==4 && !memcmp(events[0].data,"\x3e\xd8\x79\xdd",4));
  check("w: a ",3);
  check("enter",1);
  assert(events[0].id==10 && events[0].n==8 && events[0].data[2]==0x28);
  check("w:bad\xc0\xaf",0); check("w:abc\xf0\x90",0);
  check("w:\xed\xa0\x80",0); check("w:\xf4\x90\x80\x80",0);
  check("w:",0); check("w:\x01",0); check("w:\xe0\x80\x80",0);
  char failure[]="w:abcd";
  used=0; accept=false;
  assert(!strcmp(command(failure,capture),"ERR USB") && used==1);
  puts("unicode USB command tests OK");
}
