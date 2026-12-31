// Compile with -Ilocal after importing the compatible PC and ACG banks.
#define main worldRunner
#include "test_world.c"
#undef main
typedef struct { int offset, bytes, w, h; } ControlImage;
#include "device_art.h"
#include "../src/device_layout.h"

static void checkReach(int n) {
  for (int start=0; start<n; ++start) {
    unsigned reached=1u<<start;
    for (int pass=0;pass<n;pass++)
      for (int i=0;i<n;i++) if (reached&(1u<<i))
        for (int k=0;k<4;k++) {
          int x=(k==0)-(k==1), y=(k==2)-(k==3);
          int next=n==26?keyboardMove(i,x,y):padMove(i,x,y);
          assert(next>=0 && next<n);
          reached|=1u<<next;
        }
    assert(reached==(1u<<n)-1);
  }
}

int main(void) {
  const int ids[]={MINI_A12_INPUTDEVICE,MINI_A21_INPUTDEVICE,
                   MINI_A32_INPUTDEVICE,MINI_C21_INPUTDEVICE};
  for(int t=0;t<4;t++){
    setupMachine(ids[t],0);
    assert(padType()==t);
    for(int i=0;i<12;i++){
      PadPoint p=pads[t][i];
      assert(padTarget(t,p.x,p.y)==i);
    }
    checkReach(10);
  }
  setupMachine(MINI_A41_PASSWORD,0);
  for(int i=0;i<26;i++) {
    int x,y;
    keyPos(i,&x,&y);
    assert(pointTarget(x,y)==i);
  }
  checkReach(26);
  setupMachine(MINI_A31_TELEGRAPH,0);
  for(int i=0;i<5;i++) assert(pointTarget(speedX[i],speedY[i])==i);
  setupMachine(MINI_A31_HELM,0);
  for(int i=0;i<8;i++) assert(pointTarget(compassX[i],compassY[i])==i);
  for(int mask=0;mask<64;mask++) {
    setupMachine(MINI_A21_LUCYJOHN,0);
    for(int j=0;j<6;j++) board[j]=(mask>>j)&1;
    int slots[2]={0};
    for(int y=0;y<182;y++) for(int x=0;x<320;x++) {
      int i=pointTarget(x,y);
      if (i>=0) slots[x>=160]|=1<<i;
    }
    assert(slots[0]==63 && slots[1]==63);
  }
  puts("4 keypads, alphabet and D-pad reachability, helm, telegraph, 64 body layouts OK");
  return 0;
}
