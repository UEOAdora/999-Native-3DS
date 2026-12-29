// Host regression. Run from the project root with the imported local assets.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdio.h>
#include "../src/vm.h"
static void cue(int a,int b,int c) {}
static void adjust(int a,int b,int c) {}
static void movie(int a) {}
static void adjustMusic(int a,int b) {}
typedef unsigned short u16;
typedef unsigned char u8;
static u8 *assets;
static const u8 *artAt(unsigned pos) { return assets + pos; }
enum { WHITE=65535, GOLD=0xfe08 };
static u16 bot[400*240];
static int width, height, minx, maxx, miny, maxy;
static void pixel(u16 *fb, int x, int y, int c) {
  assert(x >= 0 && x < width && y >= 0 && y < height);
  if (c) {
    if (x < minx) minx = x;
    if (x > maxx) maxx = x;
    if (y < miny) miny = y;
    if (y > maxy) maxy = y;
  }
  fb[y*400+x] = c;
}
#include "../src/lettering.h"
#include "../src/typeset.h"
static void checkStrokes(void) {
  // An isolated vertical stroke must stay one opaque pixel wide at every
  // sampling phase. Check both tints against a non-black background.
  u16 bar[GLYPH_H];
  width = 320;
  height = 240;
  for (int i = 0; i < textCell-1; i++) {
    for (int j = 0; j < GLYPH_H; j++) bar[j] = 1u << i;
    for (int pass = 0; pass < 2; pass++) {
      int tint = pass ? GOLD : WHITE;
      memset(bot, 0x55, sizeof bot);
      minx = 400; maxx = -1; miny = 240; maxy = -1;
      dsLetter(bot, bar, 10, 10, tint);
      assert(minx == maxx && minx >= 10 && maxx < 10 + textCell - 1);
      for (int j = 0; j < GLYPH_H; j++) {
        u16 *p = bot + (10+j)*400 + minx;
        assert(!p[-1] && p[0] == tint && !p[1]);
      }
      assert(!bot[9*400+minx] && !bot[(10+GLYPH_H)*400+minx]);
    }
  }
  for (int i = 0; i < LEN(glyphs); i++)
    for (int j = 0; j < GLYPH_H; j++)
      assert(!(storyFont[i][j] & 0x8000));
}
static void checkLayout(int dot) {
  selectTextFont(dot);
  assert(textCell == (dot ? 15 : 16));
  assert(roomFont == (dot ? roomFontDot : roomFontSong));
  checkStrokes();
  int maxRows[3]={0}, choices=0, wrapped=0;
  for (int k=0;k<3;k++) {
    int w = (int[]){374,300,284}[k];
    width = k ? 320 : 400;
    height = 240;
    for (int i=0;i<LEN(styled);i++) {
      Layout l=typeset(i,bot,10,8,w,k==1?11:9,0,160,WHITE);
      assert(l.x<=10+w && styled[i].length<=160);
      if (k == 0 && lines[i].novel != 1) assert(!l.next);
      int start=0;
      while (l.next) {
        assert(l.next > start && l.next < styled[i].length);
        start=l.next;
        l=typeset(i,bot,10,8,w,k==1?11:9,start,160,WHITE);
      }
      if (l.rows>maxRows[k]) maxRows[k]=l.rows;
    }
  }
  width=320;
  height=36;
  for (int i=0;i<LEN(questions);i++) {
    question=i;
    for (int j=0;j<questions[i].count;j++) {
      cur=j;
      assert(questionTop()>=5 && questionTop()+questionRows()*36<=235);
      assert(j>=questionFirst() && j<questionFirst()+questionRows());
      int id=questions[i].first+j;
      Layout l=typeset(id,NULL,0,0,264,2,0,0,0);
      assert(!l.next);
      minx=400; maxx=-1; miny=240; maxy=-1;
      int left=choiceLabel(id,0);
      assert(left>=28 && minx>=left-1 && maxx<=320-left);
      choices++;
      wrapped+=l.rows>1;
    }
  }
  height=240;
  for (int i=0;i<LEN(nodes);i++) {
    minx=400; maxx=-1; miny=240; maxy=-1;
    centeredMask(bot,artAt(nodes[i].shortName),32,160,120,WHITE);
    assert(abs(minx+maxx-320)<=1 && abs(miny+maxy-240)<=1);
    assert(maxx-minx<58 && maxy-miny<23);
  }
  printf("%d texts (max rows %d/%d/%d), %d choices (%d wrapped), %d nodes OK\n",
         LEN(styled),maxRows[0],maxRows[1],maxRows[2],choices,wrapped,LEN(nodes));
}
int main(void) {
  FILE *f = fopen("local/assets.bin", "rb");
  assert(f);
  fseek(f, 0, SEEK_END);
  long size = ftell(f);
  rewind(f);
  assets = malloc(size);
  assert(assets && fread(assets,1,size,f) == size);
  fclose(f);
  checkLayout(0);
  checkLayout(1);
  free(assets);
}
