#pragma once
// The Seasons theme: a clean clock face on the left and, on the right, a
// landscape that follows the season, the time of day and the real moon.
// Included from main.cpp after the helpers it uses.
#include "season_digits.h"

static constexpr uint16_t rgb(uint32_t c){
  return (uint16_t)(((c>>8)&0xF800)|((c>>5)&0x07E0)|((c>>3)&0x001F));
}
// Order: spring, summer, autumn, winter.
struct SeasonLook {
  const char *name;
  uint32_t daySky,dayHorizon,nightSky,nightHorizon,farHill,nearHill,ground,ink,soft;
  uint16_t accent;
};
static const SeasonLook LOOKS[4]={
  {"SPRING",0x6FB8EC,0xE4F4FF,0x0F1C48,0x55679F,0x8FBF9A,0x74B866,0xD6ECB4,0x1E4A2A,0x41633F,rgb(0xF29BC0)},
  {"SUMMER",0x2F98EC,0xC4EAFF,0x0B1842,0x3D5C9C,0x6FA89A,0x4F9E52,0xF3DF92,0x14406A,0x5A5A30,rgb(0x55D6A8)},
  {"AUTUMN",0x6FA3D0,0xFADFB8,0x171540,0x84587A,0xA87A6C,0xC27A3C,0xF0CD98,0x5A2410,0x6E4424,rgb(0xF4913E)},
  {"WINTER",0x3F84C8,0xBFE0F4,0x08183E,0x2F77BC,0x9DB4D2,0xB9C9DF,0xEEF2F8,0x10386A,0x4C6488,rgb(0x64C8F0)},
};
static int themeSeason=-1;      // -1 while the classic look is in use
static bool themeNight=true;
static uint32_t themeMillis=0;  // drives the movement; 0 keeps the scene still

// A smooth vertical blend, lightly dithered so 16-bit color does not band.
static void skyBlend(Adafruit_GFX &t,int from,int to,uint32_t a,uint32_t b){
  for(int y=from;y<to;y++){
    const int k=(y-from)*256/max(1,to-from-1);
    const int d=(y&1)?3:0;
    auto ch=[&](int shift){
      const int va=(a>>shift)&255,vb=(b>>shift)&255;
      return (uint32_t)min(255,va+(vb-va)*k/256+d);
    };
    t.drawFastHLine(0,y,240,rgb(ch(16)<<16|ch(8)<<8|ch(0)));
  }
}
// Snow, petals, seeds or leaves. Positions come from the time alone.
static void seasonDrift(Adafruit_GFX &t,int season,int count,int floor){
  const uint32_t ms=themeMillis;
  for(int i=0;i<count;i++){
    const int speed=season==3?95:season==2?80:120;
    const int y=(int)((i*53u+ms/(uint32_t)(speed+(i%4)*18))%(uint32_t)floor);
    int x=(i*97+31)%232+4+(int)lroundf(4*sinf(ms/900.0f+i));
    if(season==3){t.fillCircle(x,y,(i%5==0)?2:1,WHITE);}
    else if(season==0){t.fillCircle(x,y,2,rgb(0xF7B6CF));t.drawPixel(x+2,y+1,rgb(0xF7B6CF));}
    else if(season==2){
      static const uint32_t LEAF[3]={0xE8702A,0xC8402A,0xE8A828};
      const int s=((ms/300+i)&1)?3:-3;
      t.fillTriangle(x-3,y,x+3,y-s,x+1,y+3,rgb(LEAF[i%3]));
    }
  }
}
static void seasonTree(Adafruit_GFX &t,int season,int x,int base,int h,int seed){
  const uint16_t trunk=rgb(0x7A4A28);
  if(season==3){
    t.fillRect(x-2,base-h/6,4,h/6,trunk);
    for(int tier=0;tier<3;tier++){
      const int top=base-h+tier*h/4,bottom=top+h*2/5,half=h/7+tier*h/14;
      t.fillTriangle(x,top,x-half,bottom,x+half,bottom,rgb(0x14804C));
      t.drawLine(x-half,bottom,x-half/3,bottom-3,WHITE);
    }
    t.fillTriangle(x,base-h,x-h/14,base-h+h/8,x+h/14,base-h+h/8,WHITE);
    return;
  }
  const int r=h/4;
  t.fillRect(x-2,base-h/2,4,h/2,trunk);
  static const uint32_t LEAVES[3][3]={
    {0xF4A6C0,0xF9C4D6,0xE98BAE},{0x2E8B3E,0x46A44A,0x1F6E34},{0xE8702A,0xF2A62C,0xC24628}};
  const uint32_t *c=LEAVES[season];
  t.fillCircle(x-r*2/3,base-h/2-r/3,r*3/4,rgb(c[2]));
  t.fillCircle(x+r*2/3,base-h/2-r/3,r*3/4,rgb(c[seed%2]));
  t.fillCircle(x,base-h+r,r,rgb(c[(seed+1)%2]));
}
// Sky, hills, ground and trees, filling the whole round screen.
static void seasonLandscape(Adafruit_GFX &t,const Settings &c,time_t now){
  const int s=themeSeason;const SeasonLook &k=LOOKS[s];
  skyBlend(t,0,155,themeNight?k.nightSky:k.daySky,themeNight?k.nightHorizon:k.dayHorizon);
  if(themeNight){
    static const uint8_t STARS[][2]={{52,48},{70,26},{96,40},{112,18},{124,58},{139,33},{152,72},
      {44,80},{86,70},{207,86},{197,34},{66,96},{168,24},{105,84},{146,50},{30,100},{214,64}};
    for(int i=0;i<17;i++){
      if((themeMillis/700+i)%7==0)fillStar(t,STARS[i][0],STARS[i][1],2,WHITE);
      else t.fillCircle(STARS[i][0],STARS[i][1],1,rgb(0xC8D8F0));
    }
    drawMoon(t,178,56,13,moonPhase(now),c.locationSet&&c.lat<0);
  }else{
    for(int i=0;i<8;i++){
      const float a=i*PI/4;
      t.drawLine(178+(int)(17*cosf(a)),54+(int)(17*sinf(a)),178+(int)(23*cosf(a)),54+(int)(23*sinf(a)),rgb(0xFFD34E));
    }
    t.fillCircle(178,54,13,rgb(0xFFD34E));
  }
  if(s==3){ // snowy peaks
    auto peak=[&](int x,int y,int half){
      t.fillTriangle(x,y,x-half,160,x+half,160,rgb(k.farHill));
      const int cap=(160-y)/4,w=half*cap/(160-y);
      t.fillTriangle(x,y,x-w,y+cap,x+w,y+cap,WHITE);
    };
    peak(44,92,62);peak(208,106,58);peak(126,80,76);
  }else{ // rolling hills
    t.fillCircle(56,216,104,rgb(k.farHill));
    t.fillCircle(196,222,100,rgb(k.farHill));
    t.fillCircle(130,252,126,rgb(k.nearHill));
  }
  for(int x=0;x<240;x++){
    const int top=142+(int)lroundf(5*sinf(x/34.0f+1.2f));
    t.drawFastVLine(x,top,240-top,rgb(k.ground));
  }
  seasonTree(t,s,45,157,60,0);
  seasonTree(t,s,82,147,32,1);
  seasonTree(t,s,163,149,32,0);
  seasonTree(t,s,195,159,60,1);
  if(s==0){ // flowers
    static const uint8_t F[][2]={{22,148},{66,142},{108,144},{137,140},{218,147}};
    for(int i=0;i<5;i++){t.fillCircle(F[i][0],F[i][1],3,i&1?WHITE:rgb(0xF27CA8));t.fillCircle(F[i][0],F[i][1],1,rgb(0xFFD34E));}
  }
  if(s==1){
    for(int i=0;i<5;i++){
      if(themeNight){ // fireflies
        const int x=40+i*38+(int)(7*sinf(themeMillis/800.0f+i*2)),y=118+(i*13)%26+(int)(5*cosf(themeMillis/650.0f+i));
        if((themeMillis/500+i)%3)t.fillCircle(x,y,2,rgb(0xE8F060));
      }else if(i<3){ // birds
        const int x=(int)((themeMillis/110+i*34)%270)-15,y=62+i*11,flap=((themeMillis/400+i)&1)?3:-1;
        t.drawLine(x-6,y-flap,x,y,rgb(0x24425C));t.drawLine(x,y,x+6,y-flap,rgb(0x24425C));
      }
    }
  }
}
// "NEW YEAR'S EVE" -> "New Year's Eve"
static String titleCase(String in){
  String out;bool first=true;
  for(int i=0;i<(int)in.length();i++){
    char ch=in[i];
    if(!first&&ch>='A'&&ch<='Z')ch=ch-'A'+'a';
    first=ch==' '||ch=='-';
    out+=ch;
  }
  return out;
}
// The season's picture with the next occasion written in the snow or grass.
void viewSeason(Adafruit_GFX &t,const Settings &c,const HolidayPick &pick,time_t now){
  const SeasonLook &k=LOOKS[themeSeason];
  seasonLandscape(t,c,now);
  if(themeSeason!=1)seasonDrift(t,themeSeason,themeSeason==3?26:12,140);
  center(t,k.name,152,2,rgb(k.ink));
  center(t,titleCase(displayName(pick.id,c)),176,1,rgb(k.soft));
  center(t,"in "+String(pick.days)+" days",196,1,rgb(k.soft));
}
// A quiet version of the scene behind the other right-screen views.
// The year wheel skips the hill: it sits right under the month letters.
void seasonBackdrop(Adafruit_GFX &t,bool hill){
  const int s=themeSeason;
  static const uint32_t TOP[4]={0x040A18,0x030A1C,0x0C0818,0x020818};
  static const uint32_t FOOT[4]={0x12301C,0x082C34,0x341808,0x102C50};
  static const uint32_t HILL[4]={0x1E4A28,0x17463A,0x4A240C,0x3A5478};
  skyBlend(t,0,240,TOP[s],FOOT[s]);
  if(hill)t.fillCircle(92,420,212,rgb(HILL[s]));
  if(s!=1)seasonDrift(t,s,7,206);
}
// One digit, blended onto the black clock face for smooth edges.
static int seasonDigit(Adafruit_GFX &t,int x,int y,int glyph){
  const int w=SEASON_DIGIT_W[glyph];
  const uint8_t *src=SEASON_DIGITS+SEASON_DIGIT_AT[glyph];
  for(int row=0;row<SEASON_DIGIT_H;row++)
    for(int col=0;col<w;col++){
      const int i=row*w+col;
      const uint8_t byte=pgm_read_byte(src+i/2);
      const int a=(i&1)?byte&15:byte>>4;
      if(a)t.drawPixel(x+col,y+row,(uint16_t)(((31*a/15)<<11)|((63*a/15)<<5)|(31*a/15)));
    }
  return w;
}
void drawSeasonClock(Adafruit_GFX &t,const Settings &c,const struct tm &tm,
                     bool showIp,const String &ip,const Weather &w){
  const SeasonLook &k=LOOKS[themeSeason];
  const uint16_t gold=rgb(0xF2C274);
  t.fillScreen(BLACK);
  for(int i=0;i<60;i++){
    const float a=i*PI/30.0f-PI/2,ca=cosf(a),sa=sinf(a);
    const bool major=i%5==0,passed=c.showSeconds&&i<=tm.tm_sec;
    const int inner=major?105:112;
    const uint16_t color=major?(c.showSeconds&&!passed?rgb(0x2E5868):k.accent):(passed?WHITE:rgb(0x3A3A42));
    const int x0=120+(int)lroundf(inner*ca),y0=120+(int)lroundf(inner*sa);
    const int x1=120+(int)lroundf(116*ca),y1=120+(int)lroundf(116*sa);
    t.drawLine(x0,y0,x1,y1,color);
    if(major){ // a second line makes the hour marks heavier
      const int dx=fabsf(sa)>fabsf(ca)?1:0,dy=1-dx;
      t.drawLine(x0+dx,y0+dy,x1+dx,y1+dy,color);
    }
  }
  static const char *const week[]={"SUNDAY","MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY"};
  center(t,week[tm.tm_wday],w.valid?56:48,1,gold);
  if(w.valid){
    weatherIcon(t,95,34,2,w.code,w.day,0);
    temperature(t,shownTemp(w.temp,c),140,27,1,WHITE);
  }
  int h=tm.tm_hour;const bool pm=h>=12;if(!c.clock24){h%=12;if(!h)h=12;}
  int glyphs[5],n=0;
  if(c.clock24||h>=10)glyphs[n++]=h/10;
  glyphs[n++]=h%10;glyphs[n++]=10;glyphs[n++]=tm.tm_min/10;glyphs[n++]=tm.tm_min%10;
  int width=(n-1)*2;
  for(int i=0;i<n;i++)width+=SEASON_DIGIT_W[glyphs[i]];
  int x=(240-width)/2;
  for(int i=0;i<n;i++)x+=seasonDigit(t,x,87,glyphs[i])+2;
  if(!c.clock24)center(t,pm?"PM":"AM",148,1,k.accent);
  char buf[40];
  if(c.dateFormat==0)snprintf(buf,sizeof(buf),"%02d/%02d/%04d",tm.tm_mon+1,tm.tm_mday,tm.tm_year+1900);
  else if(c.dateFormat==1)snprintf(buf,sizeof(buf),"%02d/%02d/%04d",tm.tm_mday,tm.tm_mon+1,tm.tm_year+1900);
  else snprintf(buf,sizeof(buf),"%04d-%02d-%02d",tm.tm_year+1900,tm.tm_mon+1,tm.tm_mday);
  if(showIp)center(t,ip,176,1,DIM,154);
  else center(t,buf,174,1,WHITE);
}
// Picks the season and day or night before anything is drawn.
void updateTheme(const Settings &c,CalendarDate today,time_t now){
  if(c.theme!=1||now<=1700000000){themeSeason=-1;return;}
  themeSeason=c.testSeason>=0?c.testSeason:seasonTheme(today,c.region)-9;
  if(c.locationSet)themeNight=sunAltitude(now,c.lat,c.lon)<-0.833;
  else{struct tm tm;dateTimeLocal(now,c,tm);themeNight=tm.tm_hour<7||tm.tm_hour>=19;}
  themeMillis=c.motionEnabled?millis():0;
}
