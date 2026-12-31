// Visual positions and touch targets share the same coordinates.
// Script indices stay stable even when controls aren't arranged in a grid.
static const char keyRows[] = "qwertyuiopasdfghjklzxcvbnm";
static const int compassX[] = {160,202,220,202,160,118,100,118};
static const int compassY[] = {65,83,125,167,185,167,125,83};
static const int speedX[] = {101,131,179,225,253};
static const int speedY[] = {93,122,135,122,93};
// PC sprite origins divided by three. Heart is nested inside the chest.
static const int bodyX[2][8] = {{106,88,79,89,106,87,93,118},
                                {222,205,193,205,221,205,210,234}};
static const int bodyY[2][8] = {{35,29,29,44,70,70,2,29},
                                {33,27,30,43,68,68,3,30}};
static int bodySprite(int side, int part) {
  int owner = part < 6 ? side ^ board[part] : side;
  return (owner ? ART_BODYl0 : ART_BODYj0)+part;
}
static void keyPos(int i, int *x, int *y) {
  int k=0;
  while (k < 26 && keyRows[k] != 'a'+i)
    ++k;
  *x = k < 10 ? 29+k*29 : k < 19 ? 40+(k-10)*29 : 52+(k-19)*29;
  *y = k < 10 ? 84 : k < 19 ? 112 : 141;
}
static int helmDevice(void) {
  return device == MINI_A31_HELM || device == MINI_A42_HELM;
}
static int boardWidth(void) {
  int n=extendedSize();
  return (n == 9 && boardColumns()==3) || n==25 ? 150 : 300;
}
static int pointTarget(int x, int y) {
  if (device == MINI_A41_PASSWORD) {
    for (int i=0;i<26;i++) {
      int a,b;
      keyPos(i,&a,&b);
      if (abs(x-a)<=14 && abs(y-b)<=13) return i;
    }
  } else if (device == MINI_A21_LUCYJOHN) {
    for (int j=0;j<2;j++)
      for (int i=0;i<6;i++) {
        ControlImage a=controls[bodySprite(j,i)];
        int dx=x-bodyX[j][i],dy=y-bodyY[j][i];
        if (dx>=0 && dx<a.w && dy>=0 && dy<a.h) return i;
      }
  } else if (helmDevice() || device == MINI_A31_TELEGRAPH) {
    int best=-1, dist=helmDevice()?26*26:37*37;
    for (int i=0;i<extendedSize();i++) {
      int dx=x-(helmDevice()?compassX[i]:speedX[i]);
      int dy=y-(helmDevice()?compassY[i]:speedY[i]);
      if (dx*dx+dy*dy<dist) {
        best=i;
        dist=dx*dx+dy*dy;
      }
    }
    return best;
  }
  return -1;
}
static int spatialDevice(void) {
  return device==MINI_A41_PASSWORD || device==MINI_A21_LUCYJOHN ||
         helmDevice() || device==MINI_A31_TELEGRAPH;
}
static int keyboardMove(int index,int dx,int dy) {
  int x,y;
  keyPos(index,&x,&y);
  int best=index,score=100000;
  for (int i=0;i<26;i++) {
    int a,b;
    keyPos(i,&a,&b);
    if (dy ? (b-y)*dy<=0 : (b!=y || (a-x)*dx<=0)) continue;
    int d=abs(a-x)+abs(b-y)*4;
    if (d<score) {score=d;best=i;}
  }
  return best;
}

// Digit, clear and enter centers on each imported keypad. A21 and C21
// already contain the keys in the background image.
typedef struct { int x,y; } PadPoint;
static const PadPoint pads[4][12]={
 {{201,151},{73,116},{105,116},{137,116},{169,116},{201,116},
  {73,151},{105,151},{137,151},{169,151},{244,138},{244,163}},
 {{119,174},{119,142},{153,142},{187,142},{119,110},{153,110},
  {187,110},{119,79},{153,79},{187,79},{153,174},{187,174}},
 {{190,143},{97,94},{128,94},{159,94},{97,119},{128,119},
  {159,119},{97,143},{128,143},{159,143},{190,94},{190,119}},
 {{120,170},{120,100},{143,100},{166,100},{120,124},{143,124},
  {166,124},{120,147},{143,147},{166,147},{143,170},{166,170}}
};
static int padType(void) {
  return device==MINI_A12_INPUTDEVICE ? 0 : device==MINI_A21_INPUTDEVICE ? 1 :
         device==MINI_A32_INPUTDEVICE ? 2 : 3;
}
static int padTarget(int type, int x,int y) {
  for (int i=0;i<12;i++) {
    PadPoint p=pads[type][i];
    int w=type==3?11:type==0&&i>=10?21:15;
    int h=type==3?11:type==2?12:type==0&&i>=10?10:15;
    if (abs(x-p.x)<=w && abs(y-p.y)<=h) return i;
  }
  return -1;
}
static int padMove(int i,int dx,int dy) {
  const PadPoint *p=pads[padType()];
  int best=i, score=10000;
  for(int j=0;j<10;j++){
    int x=p[j].x-p[i].x,y=p[j].y-p[i].y;
    if (dy ? y*dy<=0 : x*dx<=0) continue;
    int d=dy ? abs(y)+abs(x)*4 : abs(x)+abs(y)*4;
    if(d<score) {best=j;score=d;}
  }
  return best;
}
