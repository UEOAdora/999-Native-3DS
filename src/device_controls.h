// PC artwork is read from the local import; interaction remains in the DS VM.
static void drawSpatialDevice(void) {
  if (device==MINI_A21_LUCYJOHN) {
    controlAt(ART_BODYBG,0,0,0);
    for (int j=0;j<2;j++) {
      for (int i=7;i>=0;i--)
        controlAt(bodySprite(j,i),bodyX[j][i],bodyY[j][i],0);
      ControlImage a=controls[bodySprite(j,cur)];
      outline(bot,bodyX[j][cur]-1,bodyY[j][cur]-1,a.w+2,a.h+2,GOLD);
      // The original scale uses tenths of a kilogram.
      int w=weight(j), x=j?211:109;
      box(bot,x-34,159,66,22,INK);
      boardNumber(x-18,160,w/10,WHITE);
      box(bot,x-4,176,2,2,WHITE);
      boardNumber(x+6,160,w%10,WHITE);
      centerText(bot,letters[10],x+16,160,AQUA);
      centerText(bot,letters[6],x+28,160,AQUA);
    }
    centerText(bot,switchLabels[8],160,184,AQUA);
  } else if (device==MINI_A41_PASSWORD) {
    controlAt(ART_KEYBG,0,12,0);
    for (int i=0;i<26;++i) {
      int x,y;
      keyPos(i,&x,&y);
      controlCenter(ART_KEY+i,x,y);
      if (i==cur) outline(bot,x-14,y-14,28,28,GOLD);
    }
    for (int j=0;j<used;++j)
      centerText(bot,signalLabel(board[j]),160+(2*j-used+1)*13,29,INK);
  } else {
    if (helmDevice()) {
      controlCenter(device==MINI_A31_HELM ? ART_COMPASS : ART_COMPASS2,160,125);
      int dx=compassX[cur]-160,dy=compassY[cur]-125;
      for (int i=0;i<=54;i++) {
        int x=160+dx*i/60, y=125+dy*i/60;
        box(bot,x-2,y-2,5,5,INK);
      }
      for (int i=0;i<=54;++i)
        box(bot,159+dx*i/60,124+dy*i/60,3,3,GOLD);
      centerText(bot,directions[cur],48,104,WHITE);
      centerText(bot,angles[cur],48,132,AQUA);
    } else {
      controlAt(ART_SPEED,0,28,0);
      for (int i=0;i<60;++i) {
        int x=179+(speedX[cur]-179)*i/60;
        int y=39+(speedY[cur]-39)*i/60;
        box(bot,x-2,y-2,5,5,INK);
      }
      for (int i=0;i<60;++i)
        box(bot,178+(speedX[cur]-179)*i/60,38+(speedY[cur]-39)*i/60,3,3,GOLD);
    }
    for (int j=0;j<used;++j) {
      int x=160+21*(2*j-used+1);
      if (helmDevice()) centerText(bot,signalLabel(board[j]),x,4,GOLD);
      else controlCenter(ART_SPEED_NAMES+board[j],x,14);
    }
    if (!used) centerText(bot,switchLabels[37],160,4,AQUA);
  }
  if (wrong) {
    box(bot,0,0,320,27,INK);
    centerText(bot,W_UI_24,160,3,GOLD);
  }
  drawDeviceKeys();
}
static int controlTile(int i,int v,int x,int y) {
  int id=-1;
  switch(device) {
  case MINI_B21_LIGHTSOUT: id=ART_LIGHT+!!v; break;
  case MINI_A42_CROSS: id=ART_CROSS+(v?i:9); break;
  case MINI_A42_NONARYGAME:
    if (v<0) return 1;
    controlCenter(ART_PERSON+i,x,y);
    if (v) outline(bot,x-20,y-20,41,41,v==1 ? GOLD : AQUA);
    return 1;
  case MINI_A41_CYLINDERLOCK: id=ART_CYL+v; break;
  case MINI_B32_LOCKINGDEVICE1:
    for (int k=0;k<used;k++) if (board[k]==i+1) return 1;
    id=ART_PIN+i;
    break;
  case MINI_B32_LOCKINGDEVICE2:
    if (!v) return 1;
    id=ART_PIN2+v-1;
    break;
  case MINI_B32_OSHIGURUMA: {
    int goal=cartGoal(i);
    int type=b32_oshiguruma_map[(i%5)*5+i/5];
    controlCenter(ART_CART,x,y);
    if (goal) controlCenter(ART_CART+1,x,y);
    id=ART_CART+(v<0 ? (type==3?6:2) : i==cur ? 5 : v ? (goal?4:3) : 0);
    if (id==ART_CART) return 1;
    break;
  }
  case MINI_C31_PANEL: id=ART_PANEL+(v==101?9:i); break;
  case MINI_C32_BRAINWAVES1: id=ART_WAVE+v-1; break;
  case MINI_C32_BRAINWAVES2: id=ART_WAVE2+v-1; break;
  case MINI_A32_MORSE:
  case MINI_A42_MORSE:
    id=(device==MINI_A32_MORSE?ART_MORSE0:ART_MORSE1)+i;
    break;
  default: return 0;
  }
  controlCenter(id,x,y);
  return 1;
}

static void drawPad(void) {
  int type=padType();
  const int bg[]={ART_PADBG0,ART_PADBG1,ART_PADBG2,ART_PADBG3};
  box(bot,0,0,320,210,INK);
  controlAt(bg[type],type==1?63:0,type==1?45:14,0);
  for(int i=0;i<12;i++){
    PadPoint p=pads[type][i];
    if(type==0 || type==2)
      controlCenter((type==0?ART_PAD0:ART_PAD2)+i,p.x,p.y);
    if(i==cur) {
      int r=type==3?10:type==2?12:14;
      outline(bot,p.x-r,p.y-r,r*2+1,r*2+1,GOLD);
    }
  }
  const int screenX[]={160,160,143,143}, screenY[]={60,13,60,58};
  if(wrong)
    centerText(bot,W_UI_24,screenX[type],screenY[type],GOLD);
  else for(int i=0;i<used;i++)
    centerText(bot,digitLabels[typed[i]],screenX[type]+(2*i+1-used)*8,
               screenY[type],AQUA);
}
