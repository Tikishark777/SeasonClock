/*
 * Season Clock - Every Season. Every Celebration. Every Moment.
 * v1.2.0 - independent holiday clock by John Christensen (@Tikishark777).
 * Display wiring follows the layout used by GulfCoastMaker's SkyOrb.
 * Holiday dates are calendar dates, not authoritative public-holiday schedules.
 * SPDX-License-Identifier: MIT
 */
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Preferences.h>
#include <SPI.h>
#include <time.h>
#include <stdlib.h>
#include <math.h>
#include <ArduinoJson.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include "web_ui.h"
#include "band_canvas.h"

static constexpr int CLK_CS=16, CLK_DC=17, CLK_RST=21;
static constexpr int HOL_CS=5, HOL_DC=2, HOL_RST=4;
static constexpr uint16_t BLACK=0x0000, WHITE=0xffff, DIM=0x7390, GOLD=0xfe29;
static constexpr uint32_t WEATHER_PERIOD=15UL*60000UL, WEATHER_STALE=2UL*3600000UL, AP_GRACE=15UL*60000UL;
static constexpr int REG_US=0,REG_UK=1,REG_IE=2,REG_CA=3,REG_AU=4,REG_FR=5;
// UK, AU and FR stay in the code (saved settings and IDs depend on the order),
// but are no longer offered on the settings page.
static constexpr int REG_DE=6,REG_SE=7,REG_NO=8,REG_DK=9,REGION_MAX=9;
static constexpr uint16_t ALL_REGIONS=1023;
static constexpr uint16_t IN_DE=1<<REG_DE,IN_SE=1<<REG_SE,IN_NO=1<<REG_NO,IN_DK=1<<REG_DK;
static constexpr uint16_t IN_NORDIC=IN_SE|IN_NO|IN_DK;

struct CustomDay {String title="";uint8_t month=0,day=0;};
struct Settings {
  String ssid="",password="",site="",timezone="UTC",tzAbbr="UTC";
  float lat=0,lon=0;
  int tempUnit=0; // 0 = by country, 1 = F, 2 = C
  int utcOffset=0,region=0,holiday=0,view=0,rotateSeconds=20,dateFormat=0,tzMode=0;
  bool autoHoliday=true,clock24=false,showSeconds=false,locationSet=false;
  bool showWorldwide=false,seasonalScenes=true,motionEnabled=true,includeObservances=true;
  int testStage=-1; // -1 = real calendar; 0..4 = visual preview (temporary setting).
  int theme=0; // 0 = classic, 1 = seasons
  int testSeason=-1; // -1 = real season; 0..3 = preview (temporary setting).
  uint8_t rotation=31; // views in the rotation, one bit each, in ROTATION_VIEWS order
  uint8_t extras=0; // one bit per optional holiday (Lunar New Year ... Eid al-Adha)
  bool nightOn=false;
  int nightStart=22*60,nightEnd=7*60,nightLevel=0; // minutes after midnight; 0 dim, 1 very dim, 2 off
  CustomDay custom[3];
};
// Latest reading, in Celsius. at = millis() when it arrived.
struct Weather {
  bool valid=false,day=true;
  float temp=0,feels=0,high=0,low=0;
  int code=0,rain=0;
  char sunrise[6]="",sunset[6]="";
  uint32_t at=0;
};
struct CalendarDate {
  int year,month,day;
  CalendarDate(int y=0,int m=0,int d=0):year(y),month(m),day(d){}
};
struct HolidayDef {const char *name;uint8_t theme;uint16_t regions;const char *fact;};
// The list is deliberately calendar-based. Bank-holiday substitute dates vary by jurisdiction.
enum HolidayId {
  H_CHRISTMAS,H_BOXING,H_STSTEPHEN,H_NEWYEAR,H_VALENTINE,H_EASTER,
  H_GOODFRIDAY,H_EASTERMONDAY,H_WHITMONDAY,H_HALLOWEEN,H_THANKSGIVING,
  H_INDEPENDENCE,H_STPATRICK,H_MOTHERS,H_FATHERS,H_REMEMBRANCE,
  H_CANADADAY,H_AUSTRALIADAY,H_BONFIRE,H_NEWYEARSEVE,H_EARTHDAY,
  H_STBRIGID,H_MAYBANK,H_JUNEBANK,H_AUGBANK,H_OCTBANK,
  // Appended to preserve existing numeric IDs / saved manual selections.
  H_CHRISTMASEVE,H_MEMORIALUS,H_LABORUS,H_STGEORGE,H_STDAVID,
  H_STANDREW,H_REMEMBRANCESUNDAY,H_SPRINGBANKUK,H_ANZAC,
  H_BASTILLE,H_ARMISTICEFR,H_LABORFR,H_VETERANSUS,H_PENTECOST,H_IMBOLC,
  H_SPRINGEQ,H_SUMMERSOL,H_AUTUMNEQ,H_WINTERSOL,
  H_ASCENSION,H_UNITYDE,H_STNICHOLAS,H_WALPURGIS,H_NATIONALSE,H_CONSTNO,
  H_CONSTDK,H_MIDSUMMER,H_LUCIA,H_VICTORIACA,
  // Optional, switched on one by one. Keep these five together and in this order.
  H_LUNARNY,H_DIWALI,H_HANUKKAH,H_EIDFITR,H_EIDADHA,
  H_COUNT
};
static const HolidayDef HOLIDAYS[H_COUNT]={
  {"Christmas Day",0,ALL_REGIONS,"A decorated evergreen is a Christmas tradition in many places."},
  {"Boxing Day",0,(1<<REG_UK)|(1<<REG_CA)|(1<<REG_AU),"Boxing Day is observed on December 26 in several Commonwealth countries."},
  {"St. Stephen's Day",7,(1<<REG_IE)|IN_DE|IN_NORDIC,"St. Stephen's Day is observed on December 26 in Ireland and parts of Europe."},
  {"New Year's Day",4,ALL_REGIONS,"The first day of the Gregorian calendar year is January 1."},
  {"Valentine's Day",3,ALL_REGIONS,"Valentine's Day is celebrated on February 14 in many countries."},
  {"Easter Sunday",2,ALL_REGIONS,"Western Easter changes dates each year."},
  {"Good Friday",7,ALL_REGIONS,"Good Friday is two days before Western Easter Sunday."},
  {"Easter Monday",2,ALL_REGIONS,"Easter Monday follows Easter Sunday."},
  {"Whit Monday",7,(1<<REG_IE)|(1<<REG_UK)|(1<<REG_FR)|IN_DE|IN_NO|IN_DK,"Whit Monday follows Pentecost; it is not Ireland's modern June bank holiday."},
  {"Halloween",1,ALL_REGIONS,"Jack-o'-lantern carving evolved from older lantern traditions."},
  {"Thanksgiving",6,(1<<REG_US)|(1<<REG_CA),"U.S. and Canadian Thanksgiving occur in different months."},
  {"Independence Day — USA",4,(1<<REG_US),"The United States celebrates Independence Day on July 4."},
  {"St. Patrick's Day",5,(1<<REG_IE),"March 17 honors St. Patrick and is Ireland's national day."},
  {"Mother's Day",3,ALL_REGIONS,"Mother's Day falls on different dates in different countries."},
  {"Father's Day",4,ALL_REGIONS,"Father's Day varies between countries and regions."},
  {"Remembrance Day",7,(1<<REG_CA)|(1<<REG_UK),"Remembrance Day is observed on November 11."},
  {"Canada Day",4,(1<<REG_CA),"Canada Day falls on July 1."},
  {"Australia Day",4,(1<<REG_AU),"Australia Day falls on January 26."},
  {"Bonfire Night",1,(1<<REG_UK),"Guy Fawkes Night is marked on November 5 in Britain."},
  {"New Year's Eve",4,ALL_REGIONS,"New Year's Eve is December 31."},
  {"Earth Day",5,ALL_REGIONS,"Earth Day is observed internationally on April 22."},
  {"St. Brigid's Day",5,(1<<REG_IE),"Ireland's St. Brigid's bank holiday is on the first Monday of February, or February 1 if it is a Friday."},
  {"May Bank Holiday — Ireland",5,(1<<REG_IE),"Ireland's May bank holiday is the first Monday of May."},
  {"June Bank Holiday — Ireland",5,(1<<REG_IE),"Ireland's June bank holiday is the first Monday of June."},
  {"August Bank Holiday — Ireland",6,(1<<REG_IE),"Ireland's August bank holiday is the first Monday of August."},
  {"October Bank Holiday — Ireland",6,(1<<REG_IE),"Ireland's October bank holiday is the last Monday of October."},
  {"Christmas Eve",0,ALL_REGIONS,"Christmas Eve is December 24."},
  {"Memorial Day — USA",7,(1<<REG_US),"In the U.S., Memorial Day is the last Monday of May."},
  {"Labor Day",4,(1<<REG_US)|(1<<REG_CA),"In the U.S. and Canada it is the first Monday of September."},
  {"St. George's Day — England",4,(1<<REG_UK),"St. George's Day is April 23 in England."},
  {"St. David's Day — Wales",5,(1<<REG_UK),"Wales marks St. David's Day on March 1."},
  {"St. Andrew's Day — Scotland",5,(1<<REG_UK),"Scotland marks St. Andrew's Day on November 30."},
  {"Remembrance Sunday — UK",7,(1<<REG_UK),"In the UK, Remembrance Sunday is the second Sunday in November."},
  {"Spring Bank Holiday — UK",5,(1<<REG_UK),"The late May bank holiday normally falls on the last Monday of May in England and Wales."},
  {"ANZAC Day — Australia",7,(1<<REG_AU),"ANZAC Day is observed on April 25."},
  {"Bastille Day — France",4,(1<<REG_FR),"France celebrates its national day on July 14."},
  {"Armistice Day — France",7,(1<<REG_FR),"France marks the 1918 armistice on November 11."},
  {"May Day",5,(1<<REG_FR)|IN_DE|IN_SE|IN_NO,"May 1 is a holiday for workers in much of Europe."},
  {"Veterans Day — USA",7,(1<<REG_US),"Veterans Day in the United States is observed on November 11."},
  {"Pentecost Sunday",7,(1<<REG_IE)|(1<<REG_UK)|(1<<REG_FR)|IN_DE|IN_NORDIC,"Pentecost Sunday falls 49 days after Easter Sunday."},
  {"Imbolc — Seasonal Observance",5,(1<<REG_IE),"Imbolc is a traditional early-February seasonal observance."},
  {"Spring Equinox",9,ALL_REGIONS,"The spring equinox marks a seasonal turning point; the hemisphere changes its date."},
  {"Summer Solstice",10,ALL_REGIONS,"The summer solstice brings the longest daylight period of the year."},
  {"Autumn Equinox",11,ALL_REGIONS,"The autumn equinox signals the arrival of astronomical autumn."},
  {"Winter Solstice",12,ALL_REGIONS,"The winter solstice brings the shortest daylight period of the year."},
  {"Ascension Day",7,IN_DE|IN_NORDIC,"Ascension Day is 39 days after Easter Sunday."},
  {"German Unity Day",4,IN_DE,"October 3 marks German reunification in 1990."},
  {"St. Nicholas Day",0,IN_DE,"On December 6 children in Germany find treats in their boots."},
  {"Walpurgis Night",1,IN_SE,"Sweden welcomes spring with bonfires on April 30."},
  {"National Day of Sweden",4,IN_SE,"Sweden's National Day is June 6."},
  {"Constitution Day - Norway",4,IN_NO,"Norway celebrates its constitution on May 17."},
  {"Constitution Day - Denmark",4,IN_DK,"Denmark marks Constitution Day on June 5."},
  {"Midsummer",10,IN_NORDIC,"Sweden celebrates on a Friday; Norway and Denmark on June 23."},
  {"St. Lucia",7,IN_SE|IN_NO,"Lucia processions with candles are held on December 13."},
  {"Victoria Day",4,(1<<REG_CA),"Victoria Day is the last Monday before May 25."},
  {"Lunar New Year",4,ALL_REGIONS,"The lunar year begins on a new moon between late January and late February."},
  {"Diwali",4,ALL_REGIONS,"Diwali is the festival of lights. Local calendars can differ by a day."},
  {"Hanukkah",8,ALL_REGIONS,"Hanukkah lasts eight nights, beginning at sundown."},
  {"Eid al-Fitr",5,ALL_REGIONS,"Eid al-Fitr ends Ramadan. The date depends on the sighting of the moon."},
  {"Eid al-Adha",5,ALL_REGIONS,"Eid al-Adha is the feast of sacrifice. The date depends on the moon."}
};

static constexpr int CUSTOM_START=H_COUNT, TOTAL_HOLIDAYS=H_COUNT+3;
bool optionalEvent(int id){return id>=H_LUNARNY&&id<=H_EIDADHA;}
// These follow lunar calendars, so they are listed rather than calculated (2026-2035),
// as year*10000+month*100+day. Hanukkah is the evening of the first candle.
// Eid dates are estimates and can differ by a day or two where you live.
static const int32_t LUNAR_DATES[5][11]={
  {20260217,20270206,20280126,20290213,20300203,20310123,20320211,20330131,20340219,20350208},
  {20261108,20271029,20281017,20291105,20301026,20311114,20321102,20331022,20341110,20351030},
  {20261204,20271224,20281212,20291201,20301220,20311209,20321127,20331216,20341206,20351225},
  {20260320,20270309,20280226,20290214,20300204,20310124,20320114,20330102,20331223,20341212,20351201},
  {20260527,20270516,20280505,20290424,20300413,20310402,20320322,20330311,20340301,20350218}
};

Adafruit_GC9A01A clockTft(CLK_CS,CLK_DC,CLK_RST);
Adafruit_GC9A01A holidayTft(HOL_CS,HOL_DC,HOL_RST);
WebServer server(80);
static String apPassword;    // setup network, unique to each clock
static String pagePassword;  // optional, for the settings page
static BandCanvas band; // Shared by both screens; only loop() draws.
static int brightness=100; // percent, lowered by night mode
static int tiltLeft=0,tiltRight=0; // degrees, clockwise, to suit the housing
static constexpr int TILT_MAX=10,TILT_STRIP=24,TILT_WINDOW=3*TILT_STRIP;
static uint16_t *tiltBuffer=nullptr; // only claimed if a screen is tilted
bool tiltReady(){
  if(!tiltBuffer)tiltBuffer=(uint16_t*)malloc(TILT_WINDOW*BandCanvas::SIZE*2);
  return tiltBuffer!=nullptr;
}
static inline void dimPixels(uint16_t *px,int count){
  if(brightness>=100)return;
  for(int i=0;i<count;i++){
    const uint16_t c=px[i];
    px[i]=(((c>>11)*brightness/100)<<11)|((((c>>5)&63)*brightness/100)<<5)|((c&31)*brightness/100);
  }
}
// Mix two RGB565 colours, f = 0..31 parts of the second.
static inline uint32_t spread(uint16_t c){return (c|((uint32_t)c<<16))&0x07E0F81F;}
static inline uint32_t mix(uint32_t a,uint32_t b,uint32_t f){return ((a*(32-f)+b*f)>>5)&0x07E0F81F;}
// The same strip-by-strip drawing, turned about the centre of the screen. The
// last three strips are kept so each finished row can be sampled from them.
template <typename Draw>
void presentTilted(Adafruit_GC9A01A &tft,Draw draw,int degrees){
  const int SIZE=BandCanvas::SIZE,ROWS=BandCanvas::ROWS;
  const float angle=degrees*PI/180.0f,co=cosf(angle),si=sinf(angle);
  const int32_t stepX=lroundf(co*65536),stepY=lroundf(-si*65536);
  uint16_t *out=band.pixels();
  int row=0;
  for(int top=0;top<SIZE;top+=TILT_STRIP){
    band.startBand(top,tiltBuffer+(top%TILT_WINDOW)*SIZE,TILT_STRIP);
    draw(band);
    const int ready=top+TILT_STRIP-1;
    for(;row<SIZE;row++){
      const float dy=row-119.5f;
      if(min((int)floorf(co*dy+fabsf(si)*119.5f+119.5f)+1,SIZE-1)>ready)break;
      int32_t x=lroundf((-co*119.5f+si*dy+119.5f)*65536);
      int32_t y=lroundf((si*119.5f+co*dy+119.5f)*65536);
      uint16_t *line=out+(row%ROWS)*SIZE;
      for(int col=0;col<SIZE;col++,x+=stepX,y+=stepY){
        const int ix=x>>16,iy=y>>16;
        auto at=[&](int px,int py)->uint32_t{
          if(px<0||px>=SIZE||py<0||py>=SIZE)return 0;
          return spread(tiltBuffer[(py%TILT_WINDOW)*SIZE+px]);
        };
        const uint32_t fx=(x>>11)&31,fy=(y>>11)&31;
        const uint32_t v=mix(mix(at(ix,iy),at(ix+1,iy),fx),mix(at(ix,iy+1),at(ix+1,iy+1),fx),fy);
        line[col]=(uint16_t)(v|(v>>16));
      }
      if(row%ROWS==ROWS-1){
        dimPixels(out,SIZE*ROWS);
        tft.drawRGBBitmap(0,row-ROWS+1,out,SIZE,ROWS);
      }
    }
  }
}
// draw() runs once per strip, so it must produce the same picture every time:
// read the clock, millis() and Wi-Fi state BEFORE calling present().
template <typename Draw>
void present(Adafruit_GC9A01A &tft,Draw draw){
  const int tilt=&tft==&clockTft?tiltLeft:tiltRight;
  if(tilt&&tiltReady()){presentTilted(tft,draw,tilt);return;}
  for(int16_t top=0;top<BandCanvas::SIZE;top+=BandCanvas::ROWS){
    band.startBand(top);
    draw(band);
    dimPixels(band.pixels(),BandCanvas::SIZE*BandCanvas::ROWS);
    tft.drawRGBBitmap(0,top,band.pixels(),BandCanvas::SIZE,BandCanvas::ROWS);
  }
}
Preferences prefs;
SemaphoreHandle_t guard;
Settings cfg;
volatile bool needTimezone=true,refreshClock=true,refreshHoliday=true;
bool apActive=false,everConnected=false;
uint32_t apStart=0;
Weather weather; // guarded by the same mutex as cfg
Settings snapshot(){xSemaphoreTake(guard,portMAX_DELAY);Settings c=cfg;xSemaphoreGive(guard);return c;}
// Old readings are dropped rather than shown as if they were current.
Weather currentWeather(){
  xSemaphoreTake(guard,portMAX_DELAY);Weather w=weather;xSemaphoreGive(guard);
  if(millis()-w.at>WEATHER_STALE)w.valid=false;
  return w;
}
int clampI(int v,int a,int b){return v<a?a:(v>b?b:v);}

// Proleptic Gregorian calendar, local calendar days since 1970-01-01.
// This avoids timegm() (unavailable on some ESP32 Arduino toolchains).
int32_t daysFromCivil(int y,unsigned m,unsigned d){
  y-=m<=2;
  int era=(y>=0?y:y-399)/400;
  unsigned yoe=(unsigned)(y-era*400);
  unsigned doy=(153*(unsigned)((int)m+(m>2?-3:9))+2)/5+d-1;
  unsigned yoc=yoe*365+yoe/4-yoe/100+doy;
  return era*146097+(int)yoc-719468;
}
CalendarDate civilFromDays(int32_t z){
  z+=719468;
  const int era=(z>=0?z:z-146096)/146097;
  const unsigned doe=(unsigned)(z-era*146097);
  const unsigned yoe=(doe-doe/1460+doe/36524-doe/146096)/365;
  int y=(int)yoe+era*400;
  const unsigned doy=doe-(365*yoe+yoe/4-yoe/100);
  const unsigned mp=(5*doy+2)/153;
  const unsigned d=doy-(153*mp+2)/5+1;
  const unsigned m=mp+(mp<10?3:-9);
  y+=(m<=2);
  return {y,(int)m,(int)d};
}
CalendarDate addDays(CalendarDate c,int delta){return civilFromDays(daysFromCivil(c.year,c.month,c.day)+delta);}
int weekDay(CalendarDate c){int r=(daysFromCivil(c.year,c.month,c.day)+4)%7;return r<0?r+7:r;} // Sun=0
CalendarDate nthWeekday(int y,int m,int weekday,int n){
  CalendarDate d={y,m,1};return {y,m,1+((weekday-weekDay(d)+7)%7)+7*(n-1)};
}
CalendarDate lastWeekday(int y,int month,int weekday){
  int nextMonth=month==12?1:month+1, nextYear=month==12?y+1:y;
  CalendarDate last=addDays({nextYear,nextMonth,1},-1);
  return addDays(last,-((weekDay(last)-weekday+7)%7));
}
CalendarDate westernEaster(int y){
  // Gregorian computus (Meeus/Jones/Butcher); not the Orthodox Easter calendar.
  int a=y%19,b=y/100,c=y%100,d=b/4,e=b%4,f=(b+8)/25,g=(b-f+1)/3;
  int h=(19*a+b-d-g+15)%30,i=c/4,k=c%4,l=(32+2*e+2*i-h-k+7)%7;
  int m=(a+11*h+22*l)/451,month=(h+l-7*m+114)/31;
  return {y,month,((h+l-7*m+114)%31)+1};
}
CalendarDate holidayDate(int id,int year,const Settings &c){
  if(id>=CUSTOM_START&&id<TOTAL_HOLIDAYS){const CustomDay &v=c.custom[id-CUSTOM_START];return {year,v.month,v.day};}
  CalendarDate easter=westernEaster(year);
  switch(id){
    case H_CHRISTMAS:return {year,12,25};case H_CHRISTMASEVE:return {year,12,24};
    case H_BOXING:case H_STSTEPHEN:return {year,12,26};
    case H_NEWYEAR:return {year,1,1};case H_NEWYEARSEVE:return {year,12,31};
    case H_VALENTINE:return {year,2,14};
    case H_EASTER:return easter;case H_GOODFRIDAY:return addDays(easter,-2);
    case H_EASTERMONDAY:return addDays(easter,1);
    case H_PENTECOST:return addDays(easter,49);case H_WHITMONDAY:return addDays(easter,50);
    case H_HALLOWEEN:return {year,10,31};
    case H_THANKSGIVING:return c.region==REG_CA?nthWeekday(year,10,1,2):nthWeekday(year,11,4,4);
    case H_INDEPENDENCE:return {year,7,4};case H_STPATRICK:return {year,3,17};
    case H_ASCENSION:return addDays(easter,39);
    case H_UNITYDE:return {year,10,3};case H_STNICHOLAS:return {year,12,6};
    case H_WALPURGIS:return {year,4,30};case H_NATIONALSE:return {year,6,6};
    case H_CONSTNO:return {year,5,17};case H_CONSTDK:return {year,6,5};
    case H_LUCIA:return {year,12,13};
    case H_MIDSUMMER:{
      if(c.region!=REG_SE)return {year,6,23};
      return addDays({year,6,19},(5-weekDay({year,6,19})+7)%7); // Friday, June 19-25
    }
    case H_VICTORIACA:return addDays({year,5,24},-((weekDay({year,5,24})+6)%7));
    case H_MOTHERS:{
      if(c.region==REG_NO)return nthWeekday(year,2,0,2);
      if(c.region==REG_SE)return lastWeekday(year,5,0);
      if(c.region==REG_UK||c.region==REG_IE)return addDays(easter,-21);
      if(c.region==REG_FR){CalendarDate may=lastWeekday(year,5,0);
        if(daysFromCivil(may.year,may.month,may.day)==daysFromCivil(addDays(easter,49).year,addDays(easter,49).month,addDays(easter,49).day))return nthWeekday(year,6,0,1);
        return may;}
      return nthWeekday(year,5,0,2);
    }
    case H_FATHERS:
      if(c.region==REG_DE)return addDays(easter,39);
      if(c.region==REG_SE||c.region==REG_NO)return nthWeekday(year,11,0,2);
      if(c.region==REG_DK)return {year,6,5};
      return c.region==REG_AU?nthWeekday(year,9,0,1):nthWeekday(year,6,0,3);
    case H_REMEMBRANCE:case H_ARMISTICEFR:case H_VETERANSUS:case H_MEMORIALUS /* handled below */:break;
    default:break;
  }
  switch(id){
    case H_REMEMBRANCE:case H_ARMISTICEFR:case H_VETERANSUS:return {year,11,11};
    case H_MEMORIALUS:return lastWeekday(year,5,1);
    case H_LABORUS:return nthWeekday(year,9,1,1);
    case H_CANADADAY:return {year,7,1};case H_AUSTRALIADAY:return {year,1,26};
    case H_BONFIRE:return {year,11,5};case H_EARTHDAY:return {year,4,22};
    case H_STBRIGID:return weekDay({year,2,1})==5?CalendarDate{year,2,1}:nthWeekday(year,2,1,1);
    case H_MAYBANK:return nthWeekday(year,5,1,1);case H_JUNEBANK:return nthWeekday(year,6,1,1);
    case H_AUGBANK:return nthWeekday(year,8,1,1);case H_OCTBANK:return lastWeekday(year,10,1);
    case H_STGEORGE:return {year,4,23};case H_STDAVID:return {year,3,1};
    case H_STANDREW:return {year,11,30};
    case H_REMEMBRANCESUNDAY:return nthWeekday(year,11,0,2);
    case H_SPRINGBANKUK:return lastWeekday(year,5,1);
    case H_ANZAC:return {year,4,25};case H_BASTILLE:return {year,7,14};
    case H_LABORFR:return {year,5,1};case H_IMBOLC:return {year,2,1};
    // Approximate equinox/solstice calendar dates for a decorative countdown.
    // Exact astronomical instants vary by year and location; the interface labels them approximate.
    case H_SPRINGEQ:return c.region==REG_AU?CalendarDate{year,9,22}:CalendarDate{year,3,20};
    case H_SUMMERSOL:return c.region==REG_AU?CalendarDate{year,12,21}:CalendarDate{year,6,21};
    case H_AUTUMNEQ:return c.region==REG_AU?CalendarDate{year,3,20}:CalendarDate{year,9,22};
    case H_WINTERSOL:return c.region==REG_AU?CalendarDate{year,6,21}:CalendarDate{year,12,21};
    default:return {year,0,0};
  }
}

String holidayName(int id,const Settings &c){
  if(id>=CUSTOM_START&&id<TOTAL_HOLIDAYS)return c.custom[id-CUSTOM_START].title;
  if(id==H_STSTEPHEN&&c.region>=REG_DE)return "Second Christmas Day";
  if(id==H_LABORUS&&c.region==REG_CA)return "Labour Day";
  if(id==H_THANKSGIVING)return c.region==REG_CA?"Thanksgiving — Canada":"Thanksgiving — USA";
  return (id>=0&&id<H_COUNT)?String(HOLIDAYS[id].name):String("Holiday");
}
uint8_t holidayTheme(int id){return id>=CUSTOM_START?8:((id>=0&&id<H_COUNT)?HOLIDAYS[id].theme:4);}
String holidayGreeting(int id,const Settings &c){
  switch(id){
    case H_CHRISTMAS:return "MERRY CHRISTMAS!";
    case H_CHRISTMASEVE:return "CHRISTMAS EVE";
    case H_NEWYEARSEVE:return "HAPPY NEW YEAR!";
    case H_BASTILLE:return "BONNE FETE!";
    case H_CANADADAY:return "HAPPY CANADA DAY!";
    case H_SPRINGEQ:case H_SUMMERSOL:case H_AUTUMNEQ:case H_WINTERSOL:return "A NEW SEASON!";
    case H_BOXING:return "HAPPY BOXING DAY!";
    case H_STSTEPHEN:return "HAPPY ST. STEPHEN'S DAY";
    case H_NEWYEAR:return "HAPPY NEW YEAR!";
    case H_VALENTINE:return "HAPPY VALENTINE'S DAY!";
    case H_EASTER:return "HAPPY EASTER!";
    case H_HALLOWEEN:return "HAPPY HALLOWEEN!";
    case H_STPATRICK:return "HAPPY ST. PATRICK'S DAY";
    case H_MOTHERS:return "HAPPY MOTHER'S DAY!";
    case H_FATHERS:return "HAPPY FATHER'S DAY!";
    case H_THANKSGIVING:return "GIVE THANKS!";
    case H_EARTHDAY:return "HAPPY EARTH DAY!";
    default:return id>=CUSTOM_START?"HAPPY CELEBRATION!":"ENJOY THE HOLIDAY!";
  }
}
String holidayFact(int id){
  if(id>=CUSTOM_START)return "A day worth remembering and celebrating.";
  return id>=0&&id<H_COUNT?String(HOLIDAYS[id].fact):String("Celebrate today.");
}
bool validCustom(const CustomDay &v){
  if(!v.title.length()||v.month<1||v.month>12||v.day<1||v.day>31)return false;
  return civilFromDays(daysFromCivil(2024,v.month,v.day)).month==v.month &&
    civilFromDays(daysFromCivil(2024,v.month,v.day)).day==v.day;
}
bool culturalEvent(int id){
  switch(id){
    case H_GOODFRIDAY:case H_WHITMONDAY:case H_PENTECOST:case H_IMBOLC:
    case H_STGEORGE:case H_STDAVID:case H_STANDREW:
    case H_ASCENSION:case H_STNICHOLAS:case H_LUCIA:return true;
    default:return false;
  }
}
bool eventAvailable(int id,const Settings &c,bool autoMode){
  if(id>=CUSTOM_START&&id<TOTAL_HOLIDAYS)return validCustom(c.custom[id-CUSTOM_START]);
  if(id<0||id>=H_COUNT)return false;
  if(optionalEvent(id))return (c.extras>>(id-H_LUNARNY))&1;
  if(!c.includeObservances && culturalEvent(id))return false;
  return ((HOLIDAYS[id].regions&(1<<c.region))!=0) || (!autoMode && c.showWorldwide);
}

CalendarDate nextEventDate(int id,CalendarDate today,const Settings &c){
  if(optionalEvent(id)){
    const int32_t from=today.year*10000+today.month*100+today.day;
    for(int i=0;i<11;i++){
      const int32_t v=LUNAR_DATES[id-H_LUNARNY][i];
      if(v>=from)return {(int)(v/10000),(int)(v/100%100),(int)(v%100)};
    }
    return {0,0,0}; // past the end of the table
  }
  CalendarDate event=holidayDate(id,today.year,c);
  if(event.month==0)return event;
  // Feb 29 custom celebrations are shown on Feb 29 in leap years and
  // otherwise skipped to the next leap year (never silently moved).
  for(int k=0;k<8;k++){
    event=holidayDate(id,today.year+k,c);
    CalendarDate valid=civilFromDays(daysFromCivil(event.year,event.month,event.day));
    if(valid.month!=event.month||valid.day!=event.day)continue;
    if(daysFromCivil(event.year,event.month,event.day)>=daysFromCivil(today.year,today.month,today.day))return event;
  }
  return {0,0,0};
}
struct HolidayPick {
  int id,days;CalendarDate date;
  HolidayPick(int i=-1,int d=999999,CalendarDate dt=CalendarDate()):id(i),days(d),date(dt){}
};
HolidayPick nextHoliday(CalendarDate today,const Settings &c,int mode){
  HolidayPick best;
  int first=mode==0?0:clampI(c.holiday,0,TOTAL_HOLIDAYS-1);
  int last=mode==0?TOTAL_HOLIDAYS:first+1;
  for(int id=first;id<last;id++){
    if(!eventAvailable(id,c,mode==0))continue;
    CalendarDate date=nextEventDate(id,today,c);
    if(date.year==0)continue;
    int distance=daysFromCivil(date.year,date.month,date.day)-daysFromCivil(today.year,today.month,today.day);
    if(distance<best.days){best={id,distance,date};}
  }
  return best;
}
// Unlike the online location lookup, manual presets work offline and use
// the C library's POSIX daylight-saving rules (not just a frozen UTC offset).
// 0 = automatic zone from geographic location, other values are independent.
static const char* const ZONE_RULES[]={
  "UTC0",
  "PST8PDT,M3.2.0/2,M11.1.0/2",  // Pacific US/Canada
  "MST7MDT,M3.2.0/2,M11.1.0/2",  // Mountain US/Canada
  "CST6CDT,M3.2.0/2,M11.1.0/2",  // Central US/Canada
  "EST5EDT,M3.2.0/2,M11.1.0/2",  // Eastern US/Canada
  "AKST9AKDT,M3.2.0/2,M11.1.0/2",// Alaska
  "MST7",                         // Arizona (no DST)
  "HST10",                        // Hawaii
  "GMT0BST,M3.5.0/1,M10.5.0/2",  // UK
  "GMT0IST,M3.5.0/1,M10.5.0/2",  // Ireland
  "CET-1CEST,M3.5.0/2,M10.5.0/3",// Central Europe
  "EET-2EEST,M3.5.0/3,M10.5.0/4",// Eastern Europe
  "AEST-10AEDT,M10.1.0/2,M4.1.0/3", // Sydney/Melbourne
  "AEST-10",                      // Brisbane/Queensland
  "NZST-12NZDT,M9.5.0/2,M4.1.0/3", // New Zealand
  "IST-5:30",                     // India
  "JST-9",                        // Japan
  "CST-8",                        // China
  "UTC0"                          // UTC
};
static constexpr int ZONE_COUNT=sizeof(ZONE_RULES)/sizeof(ZONE_RULES[0]);
void configureTimezone(int mode){
  setenv("TZ",ZONE_RULES[clampI(mode,0,ZONE_COUNT-1)],1);
  tzset();
}
void dateTimeLocal(time_t utc,const Settings &c,struct tm &out){
  if(c.tzMode>0){localtime_r(&utc,&out);}
  else {time_t adjusted=utc+c.utcOffset;gmtime_r(&adjusted,&out);}
}
String effectiveZoneLabel(time_t utc,const Settings &c){
  if(c.tzMode==0)return c.tzAbbr.length()?c.tzAbbr:"UTC";
  struct tm t;dateTimeLocal(utc,c,t);
  char name[16];
  if(strftime(name,sizeof(name),"%Z",&t))return String(name);
  return "LOCAL";
}
// The night window may run past midnight, e.g. 22:00 to 07:00.
int brightnessFor(time_t utc,const Settings &c){
  if(!c.nightOn||utc<1700000000||c.nightStart==c.nightEnd)return 100;
  struct tm t;dateTimeLocal(utc,c,t);
  const int m=t.tm_hour*60+t.tm_min;
  const bool night=c.nightStart<c.nightEnd?(m>=c.nightStart&&m<c.nightEnd):(m>=c.nightStart||m<c.nightEnd);
  if(!night)return 100;
  return c.nightLevel==2?0:c.nightLevel==1?25:50;
}
CalendarDate localDate(time_t utc,const Settings &c){
  struct tm t;dateTimeLocal(utc,c,t);
  return {t.tm_year+1900,t.tm_mon+1,t.tm_mday};
}

void savePrefs(){
  Settings c=snapshot();
  prefs.putString("ssid",c.ssid);prefs.putString("pass",c.password);
  prefs.putBool("loc",c.locationSet);prefs.putFloat("lat",c.lat);prefs.putFloat("lon",c.lon);
  prefs.putString("site",c.site);prefs.putString("tz",c.timezone);prefs.putString("abbr",c.tzAbbr);
  prefs.putInt("offset",c.utcOffset);prefs.putInt("region",c.region);prefs.putInt("holiday",c.holiday);prefs.putInt("hcount",H_COUNT);
  prefs.putBool("automatic",c.autoHoliday);prefs.putInt("view",c.view);prefs.putInt("period",c.rotateSeconds);
  prefs.putBool("24h",c.clock24);prefs.putBool("seconds",c.showSeconds);prefs.putInt("date",c.dateFormat);
  prefs.putInt("theme",c.theme);
  prefs.putInt("tzmode",c.tzMode);prefs.putInt("tempunit",c.tempUnit);
  prefs.putInt("rotation",c.rotation);prefs.putInt("extras",c.extras);prefs.putBool("night",c.nightOn);
  prefs.putInt("nstart",c.nightStart);prefs.putInt("nend",c.nightEnd);prefs.putInt("nlevel",c.nightLevel);
  prefs.putInt("tiltl",tiltLeft);prefs.putInt("tiltr",tiltRight);
  prefs.putBool("world",c.showWorldwide);prefs.putBool("season",c.seasonalScenes);
  prefs.putBool("motion",c.motionEnabled);prefs.putBool("cultural",c.includeObservances);
  for(int i=0;i<3;i++){
    prefs.putString((String("custom")+i).c_str(),c.custom[i].title);
    prefs.putInt((String("cm")+i).c_str(),c.custom[i].month);
    prefs.putInt((String("cd")+i).c_str(),c.custom[i].day);
  }
}
void loadPrefs(){
  prefs.begin("seasonclock",false);
  cfg.ssid=prefs.getString("ssid","");cfg.password=prefs.getString("pass","");
  cfg.locationSet=prefs.getBool("loc",false);cfg.lat=prefs.getFloat("lat",0);
  cfg.lon=prefs.getFloat("lon",0);cfg.site=prefs.getString("site","");
  cfg.timezone=prefs.getString("tz","UTC");cfg.tzAbbr=prefs.getString("abbr","UTC");
  cfg.utcOffset=prefs.getInt("offset",0);cfg.region=clampI(prefs.getInt("region",REG_US),0,REGION_MAX);
  // Custom-date IDs sit after the built-in list, so shift a saved one when the list grows.
  int saved=prefs.getInt("holiday",H_CHRISTMAS);
  const int oldCount=prefs.getInt("hcount",45);
  if(saved>=oldCount)saved+=H_COUNT-oldCount;
  cfg.holiday=clampI(saved,0,TOTAL_HOLIDAYS-1);
  cfg.autoHoliday=prefs.getBool("automatic",true);cfg.view=clampI(prefs.getInt("view",0),0,5);
  cfg.tempUnit=clampI(prefs.getInt("tempunit",0),0,2);
  cfg.theme=clampI(prefs.getInt("theme",0),0,1);
  apPassword=prefs.getString("appass","");pagePassword=prefs.getString("webpass","");
  cfg.rotation=prefs.getInt("rotation",31)&31;
  if(!cfg.rotation)cfg.rotation=31;
  cfg.extras=prefs.getInt("extras",0)&31;cfg.nightOn=prefs.getBool("night",false);
  cfg.nightStart=clampI(prefs.getInt("nstart",22*60),0,1439);
  cfg.nightEnd=clampI(prefs.getInt("nend",7*60),0,1439);
  cfg.nightLevel=clampI(prefs.getInt("nlevel",0),0,2);
  tiltLeft=clampI(prefs.getInt("tiltl",0),-TILT_MAX,TILT_MAX);
  tiltRight=clampI(prefs.getInt("tiltr",0),-TILT_MAX,TILT_MAX);
  cfg.rotateSeconds=clampI(prefs.getInt("period",20),10,60);
  cfg.clock24=prefs.getBool("24h",false);cfg.showSeconds=prefs.getBool("seconds",false);
  cfg.dateFormat=clampI(prefs.getInt("date",0),0,2);
  cfg.tzMode=clampI(prefs.getInt("tzmode",0),0,ZONE_COUNT-1);
  cfg.showWorldwide=prefs.getBool("world",false);
  cfg.seasonalScenes=prefs.getBool("season",true);
  cfg.motionEnabled=prefs.getBool("motion",true);
  cfg.includeObservances=prefs.getBool("cultural",true);
  for(int i=0;i<3;i++){
    cfg.custom[i].title=prefs.getString((String("custom")+i).c_str(),"");
    cfg.custom[i].month=(uint8_t)clampI(prefs.getInt((String("cm")+i).c_str(),0),0,12);
    cfg.custom[i].day=(uint8_t)clampI(prefs.getInt((String("cd")+i).c_str(),0),0,31);
  }
}
void startAP(){
  if(apActive)return;
  WiFi.mode(WIFI_AP_STA);
  // Made once, after the radio is on so the random numbers are truly random.
  if(apPassword.length()<8){
    static const char LETTERS[]="abcdefghjkmnpqrstuvwxyz23456789"; // no look-alikes
    apPassword="";
    for(int i=0;i<8;i++)apPassword+=LETTERS[esp_random()%(sizeof(LETTERS)-1)];
    prefs.putString("appass",apPassword);
  }
  if(WiFi.softAP("SeasonClock-Setup",apPassword.c_str())){
    apActive=true;apStart=millis();
    Serial.printf("[Setup] SeasonClock-Setup / password %s / http://192.168.4.1/\n",apPassword.c_str());
  }
}
void connectHome(){Settings c=snapshot();if(!c.ssid.length())return;
  WiFi.mode(WIFI_AP_STA);WiFi.begin(c.ssid.c_str(),c.password.c_str());}
bool fetchWeather(){
  Settings c=snapshot();if(WiFi.status()!=WL_CONNECTED||!c.locationSet)return false;
  String url="https://api.open-meteo.com/v1/forecast?latitude="+String(c.lat,5)+
    "&longitude="+String(c.lon,5)+"&current=temperature_2m,apparent_temperature,weather_code,is_day"
    "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max,sunrise,sunset"
    "&timezone=auto&forecast_days=1";
  WiFiClientSecure ssl;ssl.setInsecure();ssl.setTimeout(10);
  HTTPClient http;http.setTimeout(11000);
  if(!http.begin(ssl,url))return false;
  http.addHeader("User-Agent","SeasonClock/1.2.0 (https://github.com/Tikishark777/SeasonClock)");
  http.addHeader("Accept-Encoding","identity");
  int code=http.GET();bool ok=false,zoneChanged=false;
  if(code==HTTP_CODE_OK){JsonDocument d;
    // A compact reply; parsing the complete body avoids incomplete stream reads.
    String body=http.getString();
    DeserializationError err=deserializeJson(d,body);
    if(!err){
      String zone=d["timezone"]|"";String abbr=d["timezone_abbreviation"]|"UTC";
      Weather w;
      if(d["current"]["temperature_2m"].is<float>()){
        w.valid=true;w.temp=d["current"]["temperature_2m"];
        w.feels=d["current"]["apparent_temperature"]|w.temp;
        w.code=d["current"]["weather_code"]|0;w.day=(d["current"]["is_day"]|1)==1;
        w.high=d["daily"]["temperature_2m_max"][0]|w.temp;
        w.low=d["daily"]["temperature_2m_min"][0]|w.temp;
        w.rain=d["daily"]["precipitation_probability_max"][0]|0;
        // Times arrive as 2026-12-24T07:55
        const String up=d["daily"]["sunrise"][0]|"",down=d["daily"]["sunset"][0]|"";
        if(up.length()>=16)strlcpy(w.sunrise,up.substring(11,16).c_str(),sizeof(w.sunrise));
        if(down.length()>=16)strlcpy(w.sunset,down.substring(11,16).c_str(),sizeof(w.sunset));
        w.at=millis();
      }
      if(zone.length()){
        const int offset=d["utc_offset_seconds"]|0;
        xSemaphoreTake(guard,portMAX_DELAY);
        // Ignore a reply for a location that was changed while we were waiting.
        if(cfg.lat==c.lat&&cfg.lon==c.lon){
          zoneChanged=cfg.timezone!=zone||cfg.utcOffset!=offset;
          cfg.timezone=zone;cfg.tzAbbr=abbr;cfg.utcOffset=offset;
          if(w.valid)weather=w;
          ok=true;
        }
        xSemaphoreGive(guard);
        if(ok){refreshClock=true;refreshHoliday=true;}
      }
    }
  }
  http.end();if(zoneChanged)savePrefs(); // don't wear the flash every 15 minutes
  Serial.printf("[Weather] %s (%d)\n",ok?"updated":"unavailable",code);return ok;
}
void weatherWorker(void*){
  uint32_t lastAttempt=0,lastSuccess=0;
  for(;;){
    uint32_t now=millis();
    if(time(nullptr)>1700000000 && WiFi.status()==WL_CONNECTED && snapshot().locationSet &&
       (needTimezone||!lastSuccess||now-lastSuccess>=WEATHER_PERIOD) &&
       (needTimezone||!lastAttempt||now-lastAttempt>=60000UL)){
      lastAttempt=now;needTimezone=false;
      if(fetchWeather())lastSuccess=millis();
      else if(!lastSuccess)lastAttempt=millis(); // retry in a minute
      else lastSuccess=millis()-WEATHER_PERIOD;  // stale: retry in a minute
    }
    vTaskDelay(pdMS_TO_TICKS(1000));
  }
}

uint16_t primaryColor(uint8_t theme){
  const uint16_t colors[]={0xFCE0,0xFC40,0xFD8A,0xF894,0xFE48,0x47C9,0xC4C6,0xD64B,0xAEBF,0xF9D6,0xFE00,0xFB40,0xB69F};
  return colors[min((int)theme,12)];
}
uint16_t secondaryColor(uint8_t theme){
  const uint16_t colors[]={0x3FCB,0xA2BB,0xAF86,0xD9F8,0x4E1F,0x7EE5,0xB408,0x8E19,0x5D9F,0x5EA6,0x4FDE,0xC326,0x4DBF};
  return colors[min((int)theme,12)];
}
String shorten(String text,int maxChars){
  if((int)text.length()<=maxChars)return text;
  if(maxChars<=3)return text.substring(0,maxChars);
  text.remove(maxChars-3);return text+"...";
}
// Four text sizes (1 small ... 4 large). y is the top of the capital letters.
static const GFXfont *const FONTS[4]={&FreeSansBold9pt7b,&FreeSansBold12pt7b,&FreeSansBold18pt7b,&FreeSansBold24pt7b};
static const uint8_t CAPS[4]={13,17,25,33};
// The dial is round: usable width depends on how far the line is from the middle.
int safeTextWidth(int y,int height){
  const int radius=108;
  const int distance=max(abs(y-120),abs(y+height-120));
  if(distance>=radius)return 0;
  return max(0,(int)(2.0f*sqrtf((float)(radius*radius-distance*distance)))-8);
}
int textWidth(Adafruit_GFX &t,const String &text,int sz){
  int16_t x,y;uint16_t w,h;
  t.setFont(FONTS[sz-1]);t.setTextSize(1);t.setTextWrap(false);
  t.getTextBounds(text.c_str(),0,0,&x,&y,&w,&h);
  return (int)w+x;
}
// Uses the requested size, steps down if it does not fit, and only then shortens.
void center(Adafruit_GFX &t,String text,int y,int sz,uint16_t color,int maxWidth=200){
  sz=clampI(sz,1,4);
  while(sz>1&&textWidth(t,text,sz)>min(maxWidth,safeTextWidth(y,CAPS[sz-1])))sz--;
  const int room=min(maxWidth,safeTextWidth(y,CAPS[sz-1]));
  if(textWidth(t,text,sz)>room){
    while(text.length()>1&&textWidth(t,text+"...",sz)>room)text.remove(text.length()-1);
    text+="...";
  }
  const int w=textWidth(t,text,sz);
  t.setTextColor(color);t.setCursor((240-w)/2,y+CAPS[sz-1]);t.print(text);
  t.setFont(nullptr);
}
// Up to two centered lines, splitting at the space that balances them best.
void wrapped(Adafruit_GFX &t,const String &message,int y,int sz,int lineHeight,uint16_t color){
  if(textWidth(t,message,sz)<=safeTextWidth(y,CAPS[sz-1])){center(t,message,y+lineHeight/2,sz,color);return;}
  int best=-1,bestWidth=9999;
  for(int i=1;i<(int)message.length()-1;i++){
    if(message[i]!=' ')continue;
    const int w=max(textWidth(t,message.substring(0,i),sz),textWidth(t,message.substring(i+1,message.length()),sz));
    if(w<bestWidth){best=i;bestWidth=w;}
  }
  if(best<0){center(t,message,y+lineHeight/2,sz,color);return;}
  center(t,message.substring(0,best),y,sz,color);
  center(t,message.substring(best+1,message.length()),y+lineHeight,sz,color);
}
// Scale the existing original vector artwork up into the wide center of the
// round dial, leaving the lower arc free for larger countdown/greeting text.
struct ArtCanvas {
  Adafruit_GFX &t;
  explicit ArtCanvas(Adafruit_GFX &canvas):t(canvas){}
  int x(int v){return 120+(v-120)*94/100;}
  int y(int v){return 69+(v-55)*76/100;}
  int sx(int v){return max(1,v*94/100);}
  int sy(int v){return max(1,v*76/100);}
  void drawFastHLine(int a,int b,int w,uint16_t c){t.drawFastHLine(x(a),y(b),sx(w),c);}
  void drawFastVLine(int a,int b,int h,uint16_t c){t.drawFastVLine(x(a),y(b),sy(h),c);}
  void drawLine(int a,int b,int c,int d,uint16_t col){t.drawLine(x(a),y(b),x(c),y(d),col);}
  void fillRect(int a,int b,int w,int h,uint16_t col){t.fillRect(x(a),y(b),sx(w),sy(h),col);}
  void fillRoundRect(int a,int b,int w,int h,int r,uint16_t col){t.fillRoundRect(x(a),y(b),sx(w),sy(h),max(1,sx(r)),col);}
  void fillTriangle(int a,int b,int c,int d,int e,int f,uint16_t col){t.fillTriangle(x(a),y(b),x(c),y(d),x(e),y(f),col);}
  void fillCircle(int a,int b,int r,uint16_t col){t.fillCircle(x(a),y(b),sx(r),col);}
  void drawCircle(int a,int b,int r,uint16_t col){t.drawCircle(x(a),y(b),sx(r),col);}
};
template <typename Canvas>
void fillStar(Canvas &t,int cx,int cy,int s,uint16_t c){
  t.drawFastHLine(cx-s,cy,s*2+1,c);t.drawFastVLine(cx,cy-s,s*2+1,c);
  if(s>3){t.drawLine(cx-s/2,cy-s/2,cx+s/2,cy+s/2,c);t.drawLine(cx-s/2,cy+s/2,cx+s/2,cy-s/2,c);}
}
template <typename Canvas>
void heart(Canvas &t,int cx,int cy,int scale,uint16_t c){
  t.fillCircle(cx-scale/2,cy-scale/3,scale/2,c);t.fillCircle(cx+scale/2,cy-scale/3,scale/2,c);
  t.fillTriangle(cx-scale,cy-scale/5,cx+scale,cy-scale/5,cx,cy+scale,c);
}
// Five scene stages: distant (0), approaching (1), week (2), eve (3), day (4).
// Deliberately vector based: no external bitmap downloads or large frame buffers.
uint8_t sceneStage(int days){
  if(days<=0)return 4;
  if(days==1)return 3;
  if(days<=7)return 2;
  if(days<=30)return 1;
  return 0;
}
// A seasonal landscape can quietly occupy the display while the next event
// is still over a month away. Australia uses southern-hemisphere seasons.
uint8_t seasonTheme(CalendarDate today,int region){
  int m=today.month;
  int season=(m>=3&&m<=5)?0:(m>=6&&m<=8)?1:(m>=9&&m<=11)?2:3;
  if(region==REG_AU)season=(season+2)%4;
  return (uint8_t)(9+season);
}
void sparkles(ArtCanvas &t,uint32_t beat,int n,uint16_t a,uint16_t b){
  for(int i=0;i<n;i++){
    int xx=64+(i*47+17)%110;
    int yy=53+(i*29+11)%78;
    if((beat+i*3)%4==0)fillStar(t,xx,yy,2,(i&1)?a:b);
    else t.fillCircle(xx,yy,1,(i&1)?a:b);
  }
}
void festiveArt(Adafruit_GFX &screen,uint8_t theme,uint32_t beat,uint8_t stage){
  ArtCanvas t(screen);
  uint16_t main=primaryColor(theme),accent=secondaryColor(theme);
  const int cx=120;
  // Night-sky dots and ground are strictly inside the circular text-safe zone.
  if(theme==0 || theme==1 || theme==4 || theme==7 || theme==12){
    sparkles(t,beat,theme==0?5:7,main,0xD69A);
  }
  if(theme==0){ // Christmas: tree grows in radiance; lights, presents, gold star.
    t.drawFastHLine(64,160,113,0x39A7);
    t.drawLine(64,160,83,153,0x39A7);t.drawLine(157,153,176,160,0x39A7);
    // Three shaded branches, with layered pine texture.
    t.fillRect(116,139,9,17,0x7A84);
    t.fillTriangle(120,62,75,139,165,139,0x0B63);
    t.fillTriangle(120,74,83,130,157,130,0x1505);
    t.fillTriangle(120,60,97,104,143,104,0x2587);
    t.fillTriangle(120,83,90,126,150,126,0x1DE6);
    for(int i=0;i<6;i++)t.drawLine(92+i%2*7,105+i*5,147-i%2*9,107+i*5,0x2564);
    if(stage>=1){
      for(int i=0;i<5+(int)stage*2;i++){
        int x=92+(i*19+4)%55,y=99+(i*31)%40;
        uint16_t c=((beat/2+i)%3==0)?WHITE:((i%3)==0?GOLD:0xF9A3);
        t.fillCircle(x,y,stage>=3?3:2,c);
      }
      t.drawLine(91,112,148,115,GOLD);t.drawLine(87,128,153,129,GOLD);
    }
    fillStar(t,120,59,stage>=2?7:4,(stage==4 && beat%2==0)?WHITE:GOLD);
    if(stage>=3){
      t.fillRoundRect(76,148,28,16,2,0xD1E2);
      t.drawFastVLine(89,148,15,WHITE);
      t.fillRoundRect(136,150,27,14,2,0xA352);
      t.drawFastVLine(149,150,13,GOLD);
    }
    if(stage==4){fillStar(t,74,82,5,GOLD);fillStar(t,164,88,5,WHITE);}
    // Drifting snow uses deterministic positions, never writes outside artwork.
    for(int i=0;i<3+stage;i++){
      int x=62+(i*37+beat*3)%116, y=66+(i*23+beat*5)%88;
      t.fillCircle(x,y,1,WHITE);
    }
  }else if(theme==1){ // Halloween: moon, pumpkin, emerging bats and ghostly sparks.
    t.fillCircle(165,70,18,0xFECC);t.fillCircle(172,65,18,BLACK);
    for(int y=-39;y<=39;y+=2){
      int span=(int)(49*sqrtf(max(0.0f,1.0f-(float)(y*y)/(39.0f*39.0f))));
      t.drawFastHLine(120-span,117+y,span*2+1,0xFB20);
    }
    t.fillRect(115,69,10,13,0x3B84);t.drawLine(115,73,127,65,0x3B84);
    t.fillTriangle(99,105,105,117,90,117,BLACK);
    t.fillTriangle(140,105,151,117,136,117,BLACK);
    t.fillTriangle(120,120,126,131,114,131,BLACK);
    // Visible, toothy carved smile through every stage, including the finale.
    t.drawLine(95,138,108,147,BLACK);t.drawFastHLine(108,147,25,BLACK);
    t.drawLine(133,147,145,138,BLACK);
    t.fillTriangle(108,145,115,145,112,151,GOLD);
    t.fillTriangle(125,145,132,145,128,151,GOLD);
    if(stage>=2){
      for(int i=0;i<stage+1;i++){
        int x=68+i*31+(beat%3)*3, y=67+(i%2)*12;
        t.drawLine(x-9,y,x,y+3,accent);t.drawLine(x,y+3,x+9,y,accent);
      }
    }
    if(stage>=3)fillStar(t,76,133,5,0xB4FD);
    if(stage==4){t.fillCircle(111,114,2,GOLD);t.fillCircle(141,114,2,GOLD);}
  }else if(theme==2){ // Easter: the garden fills with eggs, flowers and butterflies.
    t.drawFastHLine(66,151,109,0x64C7);
    for(int x=68;x<175;x+=9)t.drawLine(x,151,x-4,144,0x3CA7);
    int eggs=stage==0?1:stage==1?2:3;
    for(int i=0;i<eggs;i++){
      int x=90+i*31,y=113+(i%2)*6;
      for(int dy=-30;dy<=30;dy+=2){
        int span=(int)(19*sqrtf(max(0.0f,1.0f-(float)(dy*dy)/(30.0f*30.0f))));
        t.drawFastHLine(x-span,y+dy,span*2+1,i==0?0xD9DF:i==1?0x9DDF:0xFF93);
      }
      t.drawFastHLine(x-16,y-3,32,main);
      t.drawFastHLine(x-16,y+8,32,accent);
    }
    if(stage>=2){
      for(int i=0;i<3+stage;i++){
        int x=70+(i*28)%100,y=65+(i*13)%29;
        t.fillCircle(x,y,3,(i%2)?GOLD:0xF9D6);
      }
    }
    if(stage>=3){
      int x=165-(beat%3)*2;
      t.drawLine(x-9,70,x,78,main);t.drawLine(x,78,x+9,70,accent);
    }
  }else if(theme==3){ // Valentine's: hearts appear with rising sparkle count.
    heart(t,120,106,37,0xF957);
    if(stage>=1){heart(t,78,72,14,main);heart(t,164,76,14,accent);}
    if(stage>=2){heart(t,85,138,9,main);heart(t,155,136,11,main);}
    for(int i=0;i<stage+1;i++){
      int x=67+(i*27+beat*2)%106,y=55+(i*29)%70;
      fillStar(t,x,y,stage==4?5:3,(i%2)?WHITE:GOLD);
    }
  }else if(theme==4){ // Fireworks: grows from tiny lights to full display.
    for(int burst=0;burst<1+(int)stage/2;burst++){
      int x=burst==0?120:(burst==1?77:160),y=burst==0?108:(burst==1?78:73);
      for(int i=0;i<8+stage;i++){
        float a=(2*PI*i)/(8+stage)+(beat%6)*.09f;
        int inner=stage==0?8:17;
        int outer=25+stage*5;
        t.drawLine(x+(int)(inner*cosf(a)),y+(int)(inner*sinf(a)),
           x+(int)(outer*cosf(a)),y+(int)(outer*sinf(a)),i%2?main:accent);
      }
      t.fillCircle(x,y,3,GOLD);
    }
  }else if(theme==5){ // Shamrock / spring.
    t.fillCircle(105,87,21,0x3E8B);t.fillCircle(135,87,21,0x3E8B);
    t.fillCircle(105,113,21,0x3E8B);t.fillCircle(135,113,21,0x3E8B);
    t.drawLine(121,115,130,157,main);
    if(stage>=1)for(int i=0;i<stage+2;i++){
      int x=66+(i*29+beat*3)%110,y=61+(i*19)%78;
      fillStar(t,x,y,2+i%2,GOLD);
    }
  }else if(theme==6){ // Autumn: golden leaves drift.
    t.fillTriangle(120,64,80,113,120,151,main);
    t.fillTriangle(120,64,160,113,120,151,0xEA21);
    t.drawFastVLine(120,91,65,accent);
    t.drawLine(96,115,120,128,accent);t.drawLine(146,106,120,121,accent);
    for(int i=0;i<1+stage*2;i++){
      int x=69+(i*31+beat*4)%102,y=54+(i*23+beat*3)%95;
      t.fillTriangle(x,y,x+4,y+4,x,y+8,i%2?main:accent);
    }
  }else if(theme==7){ // Candle: glowing remembrance / reflective observances.
    t.fillRoundRect(103,88,34,64,6,0xA553);
    t.fillRoundRect(110,94,20,57,3,WHITE);
    t.fillTriangle(120,61+(beat%3),108,86,132,86,GOLD);
    t.fillCircle(120,84,8,0xFEA0);t.drawFastHLine(80,157,80,accent);
    for(int i=0;i<stage+1;i++)fillStar(t,72+i*22,65+(i%2)*21,2+(stage/2),main);
  }else if(theme==8){ // Custom: cake and celebratory confetti.
    t.fillRoundRect(87,111,66,38,5,0xA25F);t.fillRect(88,108,64,8,WHITE);
    for(int i=0;i<1+(int)stage/2;i++){
      int x=106+i*14;t.drawFastVLine(x,81,25,main);t.fillCircle(x,78+(beat%2),4,GOLD);
    }
    for(int i=0;i<stage*3+3;i++){
      int x=65+(i*29+beat*3)%110,y=56+(i*19+beat*3)%95;
      t.fillCircle(x,y,2,i%2?main:accent);
    }
  }else if(theme>=9 && theme<=12){ // Quiet seasonal scenes between holidays.
    if(theme==9){ // Spring
      t.drawFastHLine(66,147,108,0x4DCD);
      for(int i=0;i<5;i++){
        int x=72+i*24,y=123+(i%2)*12;
        t.drawFastVLine(x,y,25,0x2C25);t.fillCircle(x,y,5,i%2?0xFBBF:0xFEC0);
      }
      t.fillCircle(159,73,18,0xFEE0);
    }else if(theme==10){ // Summer
      t.fillCircle(120,91,29,0xFEE0);
      for(int i=0;i<10;i++){
        float a=2*PI*i/10.0f;t.drawLine(120+(int)(36*cosf(a)),91+(int)(36*sinf(a)),
                120+(int)(44*cosf(a)),91+(int)(44*sinf(a)),GOLD);
      }
      t.drawLine(65,155,120,139,0x7F68);t.drawLine(120,139,176,155,0x7F68);
    }else if(theme==11){ // Autumn
      for(int i=0;i<7;i++){
        int x=70+(i*33+beat*3)%104,y=62+(i*17+beat*3)%82;
        t.fillTriangle(x,y,x+9,y+6,x,y+11,i%2?0xEB40:0xFBC4);
      }
      t.drawFastHLine(70,150,100,0x8A24);
    }else{ // Winter
      t.fillTriangle(91,77,64,147,118,147,0x248B);
      t.fillTriangle(149,69,118,147,179,147,0x3B0B);
      t.drawFastHLine(62,149,115,WHITE);
      for(int i=0;i<7;i++){
        int x=65+(i*31+beat*2)%109,y=60+(i*27+beat*3)%82;
        t.fillCircle(x,y,2,WHITE);
      }
    }
  }
}


// New 0.4 independent scene sketches. Each holiday has context-specific
// motion; no generic rising squiggles. All coordinates flow through ArtCanvas
// to keep motion inside the artwork zone of the circular panel.
void scFlower(ArtCanvas &t,int x,int y,int radius,uint16_t petal,uint16_t core){
  t.drawFastVLine(x,y+radius,14,0x3465);
  for(int a=0;a<6;a++){
    float ang=(float)a*PI/3.0f;
    t.fillCircle(x+(int)(cosf(ang)*radius),y+(int)(sinf(ang)*radius),max(2,radius/2),petal);
  }
  t.fillCircle(x,y,max(2,radius/3),core);
}
void scPoppy(ArtCanvas &t,int x,int y,int size){
  t.drawLine(x,y+size/2,x+2,y+36,0x45C8);
  t.fillCircle(x-size/3,y-size/3,size/2,0xE228);
  t.fillCircle(x+size/3,y-size/3,size/2,0xC987);
  t.fillCircle(x-size/3,y+size/3,size/2,0xD188);
  t.fillCircle(x+size/3,y+size/3,size/2,0xE249);
  t.fillCircle(x,y,4,BLACK);
}
void scPetals(ArtCanvas &t,uint32_t beat,int count,uint16_t color){
  for(int i=0;i<count;i++){
    int x=57+(i*43+(beat*(2+i%3)))%126;
    int y=60+(i*29+(beat*(3+i%2)))%87;
    t.fillCircle(x,y,1+(i%3),color);
  }
}
void scFireworks(ArtCanvas &t,uint32_t beat,int bursts,int spread,uint16_t a,uint16_t b){
  for(int j=0;j<bursts;j++){
    int x=88+(j%3)*33,y=73+(j/3)*24;
    int r=5+(int)((beat*3+j*11)%(uint32_t)spread);
    for(int i=0;i<10;i++){
      float angle=(float)i*2*PI/10;
      t.drawLine(x+(int)((r/2)*cosf(angle)),y+(int)((r/2)*sinf(angle)),
        x+(int)(r*cosf(angle)),y+(int)(r*sinf(angle)),(i%2)?a:b);
    }
    t.fillCircle(x,y,2,GOLD);
  }
}
void scCandle(ArtCanvas &t,int x,int y,uint32_t beat){
  t.fillRoundRect(x-15,y-1,30,48,3,0xDED8);
  t.fillRect(x-10,y+3,20,39,0xEEFC);
  t.drawFastVLine(x,y-7,7,0x49A5);
  int sway=(int)(beat%5)-2;
  t.fillTriangle(x+sway,y-29,x-7,y-9,x+7,y-9,0xFEA0);
  t.fillCircle(x+sway,y-12,4,GOLD);
}
void scGift(ArtCanvas &t,int x,int y,int w,uint16_t c){
  t.fillRoundRect(x-w/2,y,w,21,3,c);t.fillRect(x-3,y,6,21,GOLD);
  t.drawFastHLine(x-w/2,y+9,w,0xF79E);
  t.fillCircle(x-5,y-3,5,GOLD);t.fillCircle(x+5,y-3,5,GOLD);
}
void scMaple(ArtCanvas &t,int x,int y,int r,uint16_t c){
  t.fillTriangle(x,y-r,x-r,y+2,x+r,y+2,c);
  t.fillTriangle(x-r,y-2,x-r/2,y+r,x+1,y+r/2,c);
  t.fillTriangle(x+r,y-2,x+r/2,y+r,x-1,y+r/2,c);
}
// Nordic-cross flag on a pole.
void scNordicFlag(ArtCanvas &t,uint16_t field,uint16_t cross,uint16_t inner){
  t.fillRect(70,76,4,82,0xC618);
  t.fillRect(74,78,96,60,field);
  t.fillRect(100,78,18,60,cross);t.fillRect(74,99,96,18,cross);
  if(inner!=cross){t.fillRect(105,78,8,60,inner);t.fillRect(74,104,96,8,inner);}
}
void sceneArtwork(Adafruit_GFX &screen,int id,const Settings &cfg,uint32_t beat,uint8_t stage){
  ArtCanvas t(screen);const uint16_t cream=0xFF9B;
  const bool au=cfg.region==REG_AU;
  switch(id){
    case H_LUNARNY:{ // Red lanterns that sway.
      for(int i=0;i<3;i++){
        const int x=82+i*38+(int)((beat+i)%3)-1,y=104+(i==1?8:0),r=i==1?21:15;
        t.drawLine(82+i*38,66,x,y-r,GOLD);
        t.fillCircle(x,y,r,0xD800);
        t.fillRect(x-r/2,y-r-2,r,5,GOLD);t.fillRect(x-r/2,y+r-2,r,5,GOLD);
        t.drawFastVLine(x,y-r+3,2*r-5,0xFD20);
        t.drawFastVLine(x,y+r+3,9+(int)((beat+i)%2)*2,GOLD);
      }
      scPetals(t,beat,4+stage*2,GOLD);
      return;
    }
    case H_DIWALI:{ // A row of oil lamps.
      for(int i=0;i<3;i++){
        const int x=82+i*38,y=136+(i==1?6:0),sway=(int)((beat+i*2)%3)-1;
        t.fillCircle(x,y,14,0xC3A6);t.fillRect(x-15,y-15,31,15,BLACK);t.fillRect(x-15,y,31,3,0xE5A8);
        t.fillTriangle(x-6,y-5,x+6,y-5,x+sway*2,y-24-(int)((beat+i)%2)*3,0xFD20);
        t.fillCircle(x,y-7,4,0xFFE0);
      }
      for(int i=0;i<4+stage*2;i++)
        fillStar(t,68+(i*31)%106,66+(i*17)%38,2+(int)((beat+i)%3==0),i%2?GOLD:0xF9A6);
      return;
    }
    case H_HANUKKAH:{ // Hanukkiah: eight candles and a raised ninth.
      for(int i=0;i<9;i++){
        const int x=76+i*11,top=i==4?92:106;
        t.fillRect(x-2,top,5,138-top,i==4?0xFFFF:0x9DDF);
        t.fillCircle(x+(int)((beat+i)%3)-1,top-6,3,GOLD);
      }
      t.fillRect(74,138,93,5,0xC618);t.fillRect(117,143,7,13,0xC618);t.fillRect(102,154,37,5,0xC618);
      scPetals(t,beat,3+stage,0x9DDF);
      return;
    }
    case H_EIDFITR:case H_EIDADHA:{ // Crescent, star and twinkling sky.
      t.fillCircle(114,110,36,id==H_EIDFITR?GOLD:0xEF7D);
      t.fillCircle(130,101,31,BLACK);
      fillStar(t,142,100,8+(int)(beat%2),WHITE);
      for(int i=0;i<5+stage*2;i++)
        fillStar(t,66+(i*37)%112,64+(i*29)%92,(beat+i)%4==0?3:1,i%2?0x5EA6:GOLD);
      return;
    }
    case H_THANKSGIVING:{ // Turkey with a fanned tail.
      const uint16_t tail[5]={0xC1A3,0xE3C0,0xFD20,0xE3C0,0xC1A3};
      for(int i=0;i<5;i++){
        const float a=PI+PI*(i+0.5f)/5.0f;
        t.fillCircle(120+(int)(36*cosf(a)),118+(int)(36*sinf(a)),17,tail[i]);
      }
      t.fillCircle(120,128,27,0x8A64);
      t.fillCircle(120,100,14,0xA2C5);
      t.fillCircle(115,97,2,WHITE);t.fillCircle(125,97,2,WHITE);
      t.fillTriangle(115,103,125,103,120,112,GOLD);
      t.fillCircle(125,112,4,0xD186);
      t.drawFastHLine(70,158,100,0x8A24);
      if(stage>=2){t.fillCircle(77,147,9,0xFC60);t.fillCircle(163,147,9,0xFC60);}
      for(int i=0;i<3+stage*2;i++){ // Drifting leaves.
        const int x=62+(i*37+beat*3)%116,y=64+(i*23+beat*4)%90;
        t.fillTriangle(x,y,x+5,y+5,x,y+9,i%2?0xEB40:GOLD);
      }
      return;
    }
    case H_STPATRICK:{ // Three-leaf shamrock.
      const uint16_t leaf=0x2D48;
      heart(t,120,85,21,leaf);
      t.fillCircle(92,108,12,leaf);t.fillCircle(96,128,12,leaf);t.fillTriangle(84,100,121,121,87,135,leaf);
      t.fillCircle(148,108,12,leaf);t.fillCircle(144,128,12,leaf);t.fillTriangle(156,100,119,121,153,135,leaf);
      for(int i=0;i<4;i++)t.drawLine(119+i,118,128+i,159,leaf);
      for(int i=0;i<stage;i++){
        const int x=70+(i*29+beat*3)%100;
        fillStar(t,x,68+(i*37)%40,3,GOLD);
      }
      return;
    }
    case H_UNITYDE:{
      t.fillRect(72,80,96,20,0x2104);t.fillRect(72,100,96,20,0xD800);t.fillRect(72,120,96,20,0xFE60);
      if(stage>=2)scFireworks(t,beat,stage-1,16,WHITE,GOLD);
      scPetals(t,beat,4+stage,GOLD);
      return;
    }
    case H_NATIONALSE:scNordicFlag(t,0x0355,0xFE60,0xFE60);scPetals(t,beat,4+stage,0xFE60);return;
    case H_CONSTNO:scNordicFlag(t,0xB884,WHITE,0x0150);scPetals(t,beat,4+stage,WHITE);return;
    case H_CONSTDK:scNordicFlag(t,0xC886,WHITE,WHITE);scPetals(t,beat,4+stage,WHITE);return;
    case H_WALPURGIS:case H_MIDSUMMER:{ // Bonfire under a light summer sky.
      t.fillCircle(160,78,13,0xFEA0);
      for(int i=0;i<5;i++)t.drawLine(91+i*9,155,145-i*6,143,0x8A05);
      for(int i=0;i<4+(int)stage*2;i++){
        const int x=100+(i*23+beat*2)%42,y=132-(int)((i*13+beat*4)%40);
        t.fillTriangle(x,y-8,x-7,y+14,x+7,y+14,i%2?0xFCC0:0xFB20);
      }
      for(int i=0;i<2+stage;i++)scFlower(t,i%2?72+i*5:168-i*5,140,4,i%3?WHITE:0x6D5F,GOLD);
      return;
    }
    case H_LUCIA:{ // Crown of candles.
      t.drawFastHLine(86,132,69,0x2D48);t.drawFastHLine(88,135,65,0x2D48);
      for(int i=0;i<5;i++){
        const int x=92+i*14,y=108-(i==2?8:(i==1||i==3)?4:0);
        t.fillRect(x-3,y,7,24,WHITE);
        t.fillCircle(x+(int)((beat+i)%3)-1,y-7,4,GOLD);
        t.fillCircle(88+i*16,134,4,0x2D48);
      }
      if(stage>=3)scPetals(t,beat,6,GOLD);
      return;
    }
    case H_STNICHOLAS:{ // A filled boot.
      t.fillRect(104,92,30,52,0xC0C3);t.fillRect(104,126,54,22,0xC0C3);
      t.fillRect(101,86,36,10,WHITE);
      t.fillCircle(112,81,7,0xFC40);t.fillCircle(126,79,8,0xD800);
      for(int i=0;i<2+stage;i++)fillStar(t,68+(i*31)%110,68+(i*19+beat*2)%44,3,GOLD);
      if(stage>=2)scGift(t,82,128,24,0x2D48);
      return;
    }
    case H_ASCENSION:{
      t.drawFastHLine(63,154,114,0x444B);
      t.fillCircle(100,92,13,0xBDF7);t.fillCircle(118,86,17,0xBDF7);t.fillCircle(137,92,13,0xBDF7);
      for(int i=0;i<3+(int)stage*2;i++)scFlower(t,74+(i*23)%94,130+(i%3)*5,4,WHITE,GOLD);
      scPetals(t,beat,4+stage,WHITE);
      return;
    }
    case H_VICTORIACA:{
      t.fillRect(90,138,60,12,GOLD); // Crown
      t.fillTriangle(90,138,90,108,108,138,GOLD);t.fillTriangle(102,138,120,100,138,138,GOLD);
      t.fillTriangle(132,138,150,108,150,138,GOLD);
      t.fillCircle(90,106,4,WHITE);t.fillCircle(120,98,4,WHITE);t.fillCircle(150,106,4,WHITE);
      t.fillCircle(120,144,4,0xE987);t.fillCircle(102,144,3,0x4416);t.fillCircle(138,144,3,0x4416);
      scFireworks(t,beat,max(1,(int)stage),14+stage*3,WHITE,0xE987);
      return;
    }
    case H_CHRISTMAS:case H_CHRISTMASEVE:{
      if(au){ // Australian summer Christmas: sun, waves and a decorated tree, no falling snow.
        t.fillCircle(159,78,15,0xFEA0);
        t.drawFastHLine(62,159,116,0x5B2E);
        for(int i=0;i<4;i++)t.drawFastHLine(64+i*4,148+i*3,105-i*8,0x5D55);
        t.fillRect(116,134,8,24,0x9A85);
        t.fillTriangle(120,72,78,143,162,143,0x26CB);
        t.fillTriangle(120,91,89,132,151,132,0x37AC);
        for(int i=0;i<stage*3+2;i++){
          int x=96+(i*21)%48,y=96+(i*19)%37;
          t.fillCircle(x,y,2+(stage>=3),i%3==0?GOLD:i%3==1?0xFAEB:WHITE);
        }
        if(stage>=2)fillStar(t,120,70,6,GOLD);
        if(stage>=3){scGift(t,82,137,24,0xA2E3);scGift(t,155,139,23,0xE997);}
        if(stage==4)scPetals(t,beat,8,0xFDC5);
      }else festiveArt(screen,0,beat,stage);
      return;
    }
    case H_EASTERMONDAY:{ // Pastel picnic garden instead of Sunday's egg-filled centerpiece.
      t.drawFastHLine(62,158,116,0x4C66);
      for(int i=0;i<4+stage*2;i++)scFlower(t,70+(i*28)%103,118+(i%3)*11,5,0xF9DE,WHITE);
      if(stage>=1){t.fillRoundRect(91,137,59,20,3,0xAC6D);t.drawFastHLine(92,145,57,GOLD);}
      if(stage>=2){t.fillCircle(105,130,8,0xEDBA);t.fillCircle(121,130,8,0xD9FC);}
      if(stage>=3)scPetals(t,beat,7+stage*2,0xFBDC);
      return;
    }
    case H_WHITMONDAY:{ // Whit Monday: drifting white petals over actual daisies.
      t.drawFastHLine(63,154,114,0x444B);
      for(int i=0;i<4+(int)stage*3;i++){
        int x=72+(i*23)%94,y=124+(i%3)*8;
        scFlower(t,x,y,4+(i%2),WHITE,GOLD);
      }
      if(stage>=2)scPetals(t,beat,5+stage*4,WHITE);
      if(stage==4)fillStar(t,149,84,7,0xEF7B);
      return;
    }
    case H_STSTEPHEN:{ // Holly + winter candle; no decorative squiggles.
      scCandle(t,120,91,beat);
      for(int i=0;i<3+(int)stage*2;i++){
        int x=64+(i*27)%112,y=145+(i%2)*5;
        t.fillTriangle(x,y-8,x-8,y+3,x+8,y+3,0x1DA5);
        if(stage>=2)t.fillCircle(x+5,y,3,0xD924);
      }
      if(stage>=3)scPetals(t,beat,3,0x7CCB);
      return;
    }
    case H_STBRIGID:case H_IMBOLC:{
      t.drawFastHLine(67,150,110,0x2DCA);
      for(int i=0;i<4;i++){
        int ang=i*90;
        if(ang==0)t.fillRect(116,80,8,30,0xD5CC);
        else if(ang==90)t.fillRect(123,108,28,8,0xCBAA);
        else if(ang==180)t.fillRect(116,116,8,27,0xD5CC);
        else t.fillRect(89,108,27,8,0xCBAA);
      }
      if(stage>=1)t.fillRect(106,98,28,27,0xA3E8);
      if(stage>=2){scFlower(t,79,141,5,WHITE,GOLD);scFlower(t,158,139,5,WHITE,GOLD);}
      if(stage>=3)scCandle(t,166,95,beat);
      if(stage>=4)scPetals(t,beat,7,cream);
      return;
    }
    case H_SPRINGEQ:case H_SUMMERSOL:case H_AUTUMNEQ:case H_WINTERSOL:{
      if(id==H_SPRINGEQ){
        t.drawFastHLine(65,155,110,0x4D85);t.drawLine(117,151,117,92,0x6A03);
        t.drawLine(116,110,90,87,0x6A03);t.drawLine(118,106,142,82,0x6A03);
        for(int i=0;i<5+stage*3;i++){
          int x=76+(i*31)%88,y=79+(i*17)%45;
          t.fillCircle(x,y,4,0xF95A);
        }
        scPetals(t,beat,3+stage*4,0xFABB);
      }else if(id==H_SUMMERSOL){
        int yy=100-stage*5; t.fillCircle(120,yy,22+stage*3,0xFEA0);
        for(int i=0;i<12;i++){
          float a=2*PI*i/12;
          int rr=30+stage*4+(beat%3);
          t.drawLine(120+(int)(rr*cosf(a)),yy+(int)(rr*sinf(a)),
            120+(int)((rr+9)*cosf(a)),yy+(int)((rr+9)*sinf(a)),GOLD);
        }
        t.drawFastHLine(60,155,120,0x64CB);
        for(int i=0;i<4+stage*2;i++)scFlower(t,69+(i*17)%103,146,3,0xFE2A,WHITE);
      }else if(id==H_AUTUMNEQ){
        t.drawFastVLine(120,106,47,0x8AA1);
        t.drawLine(120,112,94,96,0x8AA1);t.drawLine(119,113,145,91,0x8AA1);
        t.drawFastHLine(66,154,108,0x8A61);
        for(int i=0;i<7+stage*4;i++){
          int x=70+(i*37+beat*2)%102,y=71+(i*19+beat*3)%77;
          uint16_t c=stage<2?0x44A4:(i%3==0?0xEB84:i%2?0xFD26:0xC9C2);
          t.fillTriangle(x,y,x+5,y+6,x-5,y+8,c);
        }
      }else{
        t.fillTriangle(90,90,64,154,115,154,0x2AAB);
        t.fillTriangle(151,78,117,154,184,154,0x3AAA);
        scCandle(t,120,106,beat);
        if(au){
          // Midyear southern winter can be cool without a snowy landscape.
          for(int i=0;i<4+stage*2;i++)fillStar(t,69+(i*31)%99,71+(i*21+beat)%69,2,0xDDFB);
          t.drawFastHLine(65,157,110,0x4D6A);
        }else{
          for(int i=0;i<4+stage*3;i++)t.fillCircle(65+(i*31+beat*2)%110,68+(i*21+beat*4)%78,2,WHITE);
          t.drawFastHLine(65,157,110,WHITE);
        }
      }
      return;
    }
    case H_NEWYEAR:{
      int yy=140-(int)stage*9;
      t.fillCircle(120,yy,14+(int)stage*3,0xFE8A);
      t.drawFastHLine(67,156,110,0x4A66);
      for(int i=0;i<stage*4+3;i++)fillStar(t,68+(i*31+beat)%104,67+(i*19)%68,2,GOLD);
      if(stage>=3)scFireworks(t,beat,stage-2,20,cream,0xF64D);
      return;
    }
    case H_INDEPENDENCE:case H_CANADADAY:case H_BASTILLE:case H_AUSTRALIADAY:{
      uint16_t red=0xE987,blue=0x4416;
      if(id==H_CANADADAY){scMaple(t,120,110,27,red);}
      else if(id==H_BASTILLE){
        t.fillTriangle(120,67,105,151,135,151,0x5AEB);
        for(int i=0;i<4;i++)t.drawFastHLine(108+i*2,107+i*10,24-i*4,cream);
      }else if(id==H_AUSTRALIADAY){
        for(int i=0;i<5;i++)fillStar(t,87+(i*19)%66,89+(i*23)%43,4,WHITE);
      }else{
        t.fillRect(97,84,45,41,WHITE);
        for(int i=0;i<5;i++)t.drawFastHLine(97,84+i*8,45,red);
        t.fillRect(97,84,20,19,blue);
      }
      if(stage>=1)scFireworks(t,beat,max(1,(int)stage),14+stage*3,
        (id==H_CANADADAY?red:cream),(id==H_BASTILLE?blue:0xFBA6));
      return;
    }
    case H_BOXING:{
      if(au){t.fillCircle(158,83,19,0xFEC0);t.drawFastHLine(60,155,120,0x5CAC);}
      else{t.fillTriangle(84,101,70,148,100,148,0x2AC5);scPetals(t,beat,3,WHITE);}
      scGift(t,115,119,42,0xC2C5);
      if(stage>=1)scGift(t,158,133,26,0x54D7);
      if(stage>=2)scGift(t,79,136,27,0xA277);
      if(stage>=3)scPetals(t,beat,6+stage*2,GOLD);
      return;
    }
    case H_BONFIRE:{
      for(int i=0;i<5;i++)t.drawLine(91+i*9,148,145-i*6,137,0x8A05);
      if(stage>=1){
        for(int i=0;i<3+(int)stage*3;i++){
          int x=92+(i*23+beat*2)%58,y=140-(int)((i*13+beat*4)%54);
          t.fillTriangle(x,y,x-4,y+14,x+4,y+14,i%2?0xFCC0:0xFBE0);
        }
      }
      if(stage>=3)scFireworks(t,beat,stage-2,16,WHITE,GOLD);
      return;
    }
    case H_MEMORIALUS:case H_VETERANSUS:case H_REMEMBRANCE:case H_ANZAC:
    case H_ARMISTICEFR:case H_REMEMBRANCESUNDAY:{
      t.drawFastHLine(68,158,104,0x4DA8);
      for(int i=0;i<1+(int)stage*2;i++)scPoppy(t,76+(i*25)%89,113+(i%3)*9,9);
      if(stage>=3)scPetals(t,beat,4,0xD987);
      return;
    }
    case H_LABORUS:{
      for(int n=0;n<(stage<2?1:2);n++){
        int x=n?149:101,y=n?123:108,rad=n?14:22;
        t.drawCircle(x,y,rad,GOLD);t.fillCircle(x,y,5,0xAD42);
        for(int i=0;i<10;i++){
          float a=2*PI*i/10.0f+(beat%8)*PI/16;
          t.fillCircle(x+(int)(rad*cosf(a)),y+(int)(rad*sinf(a)),3,GOLD);
        }
      }
      if(stage>=3)scPetals(t,beat,5,cream);
      return;
    }
    case H_STGEORGE:{
      t.fillTriangle(120,156,87,92,153,92,0xE6B8);
      t.fillTriangle(120,146,97,96,143,96,WHITE);
      t.fillRect(115,96,10,46,0xD98A);t.fillRect(96,111,48,10,0xD98A);
      if(stage>=2)scPetals(t,beat,2+stage*2,GOLD);
      return;
    }
    case H_STDAVID:{
      t.drawFastHLine(60,159,120,0x2E85);
      for(int i=0;i<1+(int)stage*2;i++){
        int x=81+(i*21)%81,y=117+(i%2)*18;
        scFlower(t,x,y,10,0xFFE0,0xFBC0);
      }
      if(stage>=3)scPetals(t,beat,6,0xFE00);
      return;
    }
    case H_STANDREW:{
      t.drawFastHLine(65,157,110,0x5A28);
      for(int i=0;i<1+(int)stage*2;i++){
        int x=89+(i*29)%67,y=110+(i%2)*12;
        t.fillCircle(x,y,8,0x82B8);t.fillTriangle(x,y-15,x-7,y,x+7,y,0xA55A);
        t.drawFastVLine(x,y+7,33,0x4468);
      }
      if(stage>=3)scPetals(t,beat,5,0xD5B8);
      return;
    }
    case H_MAYBANK:{
      t.drawFastHLine(63,155,114,0x5548);
      for(int i=0;i<3+stage*2;i++)scFlower(t,76+(i*29)%92,116+(i%3)*11,6,0xFEFC,GOLD);
      scPetals(t,beat,3+stage*2,0xFEFC);
      return;
    }
    case H_JUNEBANK:{
      t.drawFastHLine(62,155,116,0x4E0B);
      for(int i=0;i<3+stage*3;i++)scFlower(t,74+(i*21)%93,126+(i%3)*7,4,0xA6DF,WHITE);
      if(stage>=2){
        for(int i=0;i<stage;i++){
          int x=82+(i*31+beat*2)%78,y=84+(i*17+beat)%41;
          t.fillTriangle(x,y,x-8,y+5,x-2,y+11,0xFCEB);
          t.fillTriangle(x,y,x+8,y+5,x+2,y+11,0xDFFA);
        }
      }
      return;
    }
    case H_AUGBANK:{
      t.drawFastHLine(65,159,110,0xA3E3);
      for(int i=0;i<4+stage*3;i++){
        int x=69+(i*17)%104,y=97+(i%3)*11;
        t.drawFastVLine(x,y,60,0x9B22);
        for(int j=0;j<4;j++){
          t.drawLine(x,y+5+j*9,x-5,y+j*9,GOLD);
          t.drawLine(x,y+5+j*9,x+5,y+j*9,0xFDC4);
        }
      }
      if(stage>=3)scPetals(t,beat,5,0xEDE7);
      return;
    }
    case H_OCTBANK:{
      t.drawFastHLine(64,159,112,0x84A3);
      t.drawLine(72,137,87,117,0x6AAC);t.drawLine(87,117,150,117,0x6AAC);
      t.drawLine(150,117,167,137,0x6AAC);
      for(int i=0;i<3+stage*3;i++){
        int x=69+(i*31+beat*2)%104,y=76+(i*19+beat*3)%69;
        t.fillTriangle(x,y,x+4,y+8,x-5,y+6,i%2?0xEE44:0xCA20);
      }
      return;
    }
    case H_LABORFR:{
      t.drawFastHLine(66,158,110,0x4EAA);
      for(int k=0;k<1+stage;k++){
        int x=85+k*14; t.drawLine(x,146,x+11,90,0x3DCA);
        for(int j=0;j<4;j++){
          t.fillCircle(x+11+(j%2?6:-6),93+j*13,4,WHITE);
        }
      }
      if(stage>=3)scPetals(t,beat,5,WHITE);
      return;
    }
    case H_MOTHERS:{
      t.drawFastHLine(63,155,114,0x33A7);
      for(int i=0;i<1+(int)stage*2;i++){
        int x=98+(i*19)%54,y=108+(i%2)*11;
        scFlower(t,x,y,9,0xF2F8,GOLD);
      }
      if(stage>=2)scPetals(t,beat,6+stage*2,0xF2F8);
      return;
    }
    case H_FATHERS:{
      t.drawFastHLine(63,158,114,0x34CC);
      t.fillTriangle(115,71,103,141,135,141,WHITE);
      t.fillRect(110,100,20,44,0x9CFB);
      t.fillTriangle(120,63,105,90,135,90,0xFBE0);
      if(stage>=1)t.drawLine(120,73,152,88,0xFE18);
      if(stage>=3){for(int i=0;i<stage*2;i++)t.drawFastHLine(68+(i*27+beat)%99,152+(i%2)*4,14,0xBDFB);}
      return;
    }
    case H_PENTECOST:case H_GOODFRIDAY:{
      t.drawFastHLine(63,156,114,0x536B);
      if(stage>=1)scCandle(t,120,104,beat);
      if(stage>=2)for(int i=0;i<stage*3;i++)scFlower(t,75+(i*31)%90,136+(i%2)*8,3,WHITE,GOLD);
      if(stage>=3)scPetals(t,beat,stage*2,0xFFE8);
      return;
    }
    default:break;
  }
  // The existing vector scene primitives remain for Christmas, Halloween,
  // Easter, Valentine's, St. Patrick's Day, harvest and personal occasions.
  if((id==H_CHRISTMAS || id==H_CHRISTMASEVE) && au && stage<3){
    festiveArt(screen,0,beat,stage);
  }else{
    festiveArt(screen,holidayTheme(id),beat,stage);
  }
}

void ring(Adafruit_GFX &t,uint16_t outer,uint16_t inner){
  t.drawCircle(120,120,117,outer);t.drawCircle(120,120,116,inner);
}
// Outer ring that fills clockwise during the last 30 days before an occasion.
void countdownRing(Adafruit_GFX &t,int days,uint16_t color){
  const int lit=days>=30?0:(30-max(days,0))*180/30;
  for(int i=0;i<180;i++){
    const float a=i*PI/90.0f-PI/2;
    const int x=120+(int)lroundf(115*cosf(a)),y=120+(int)lroundf(115*sinf(a));
    if(i<lit)t.fillCircle(x,y,2,color);else t.drawPixel(x,y,0x4208);
  }
}
String formatDay(CalendarDate d){
  char out[24];snprintf(out,sizeof(out),"%02d/%02d/%04d",d.month,d.day,d.year);return String(out);
}
// Large rounded digits built from seven bars.
void bigDigit(Adafruit_GFX &t,int x,int y,int d,uint16_t color){
  static const uint8_t SEG[10]={0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
  const int w=34,h=60,k=8,half=h/2;
  const uint8_t m=SEG[d];
  auto bar=[&](int bx,int by,int bw,int bh){t.fillRoundRect(bx,by,bw,bh,3,color);};
  if(m&0x01)bar(x+3,y,w-6,k);
  if(m&0x02)bar(x+w-k,y+3,k,half-3);
  if(m&0x04)bar(x+w-k,y+half,k,half-3);
  if(m&0x08)bar(x+3,y+h-k,w-6,k);
  if(m&0x10)bar(x,y+half,k,half-3);
  if(m&0x20)bar(x,y+3,k,half-3);
  if(m&0x40)bar(x+3,y+half-k/2,w-6,k);
}
bool useFahrenheit(const Settings &c){return c.tempUnit==1||(c.tempUnit==0&&c.region==REG_US);}
int shownTemp(float celsius,const Settings &c){return (int)lroundf(useFahrenheit(c)?celsius*1.8f+32:celsius);}
// WMO weather codes, as used by Open-Meteo.
const char *weatherText(int code){
  if(code==0)return "CLEAR";
  if(code<=2)return "FAIR";
  if(code==3)return "CLOUDY";
  if(code<=48)return "FOG";
  if(code<=57)return "DRIZZLE";
  if(code<=67)return "RAIN";
  if(code<=77)return "SNOW";
  if(code<=82)return "SHOWERS";
  if(code<=86)return "SNOW";
  return "STORMS";
}
// Icon about 60 px wide at scale 4, centered on x,y.
void weatherIcon(Adafruit_GFX &t,int x,int y,int k,int code,bool day,uint32_t beat){
  auto R=[k](int v){return v*k/4;};
  const bool clear=code==0,partly=code>0&&code<=2,fog=code==45||code==48;
  const bool snow=(code>=71&&code<=77)||code==85||code==86,storm=code>=95;
  const bool rain=(code>=51&&code<=67)||(code>=80&&code<=82)||storm;
  if(clear||partly){
    const int sx=partly?x-R(10):x,sy=partly?y-R(10):y;
    if(day){
      t.fillCircle(sx,sy,R(13),0xFE60);
      for(int i=0;i<8;i++){
        const float a=i*PI/4;
        t.drawLine(sx+(int)(R(17)*cosf(a)),sy+(int)(R(17)*sinf(a)),
                   sx+(int)(R(23)*cosf(a)),sy+(int)(R(23)*sinf(a)),0xFE60);
      }
    }else{
      t.fillCircle(sx,sy,R(15),0xEF7D);t.fillCircle(sx+R(7),sy-R(5),R(13),BLACK);
    }
    if(clear)return;
  }
  const uint16_t cloud=rain||snow?0x9CF3:0xC618;
  t.fillCircle(x-R(12),y+R(2),R(10),cloud);t.fillCircle(x+R(2),y-R(5),R(15),cloud);
  t.fillCircle(x+R(16),y+R(3),R(9),cloud);t.fillRect(x-R(12),y+R(2),R(29),R(11),cloud);
  if(fog)for(int i=0;i<3;i++)t.drawFastHLine(x-R(22)+(i%2)*R(6),y+R(17+i*5),R(40),0x8410);
  if(storm)t.fillTriangle(x+R(3),y+R(12),x-R(8),y+R(27),x+R(1),y+R(24),0xFE60);
  if(rain||snow)for(int i=0;i<3;i++){
    const int px=x-R(12)+i*R(13),py=y+R(17)+(int)((beat+i*2)%3)*R(3);
    if(snow)t.fillCircle(px,py+R(3),max(1,R(2)),WHITE);
    else t.drawLine(px,py,px-R(3),py+R(8),0x4D5F);
  }
}
// "72°" with a drawn degree sign, since the fonts only hold plain ASCII.
void temperature(Adafruit_GFX &t,int value,int centerX,int y,int sz,uint16_t color){
  const String text(value);
  const int r=sz+1,w=textWidth(t,text,sz),x=centerX-(w+2*r+4)/2;
  t.setTextColor(color);t.setCursor(x,y+CAPS[sz-1]);t.print(text);t.setFont(nullptr);
  t.drawCircle(x+w+4+r,y+r,r,color);
  if(sz>1)t.drawCircle(x+w+4+r,y+r,r-1,color);
}
void rightFrame(Adafruit_GFX &t,uint16_t main,uint16_t alt);
void viewWeather(Adafruit_GFX &t,const Settings &c,const Weather &w,uint32_t beat){
  rightFrame(t,0x6EFB,0x28C8);
  if(!w.valid){
    center(t,"WEATHER",92,2,0x6EFB);
    center(t,c.locationSet?"WAITING...":"SET LOCATION",126,1,WHITE);
    return;
  }
  center(t,weatherText(w.code),36,1,0x6EFB);
  weatherIcon(t,73,79,4,w.code,w.day,beat);
  temperature(t,shownTemp(w.temp,c),157,62,4,WHITE);
  center(t,"FEELS "+String(shownTemp(w.feels,c)),117,1,DIM);
  center(t,"HIGH "+String(shownTemp(w.high,c))+"   LOW "+String(shownTemp(w.low,c)),141,1,WHITE);
  center(t,"RAIN "+String(w.rain)+"%",162,1,0x4D5F);
  if(w.sunrise[0]&&w.sunset[0]){
    // Sunrise and sunset follow the chosen 12/24-hour format.
    auto clockText=[&](const char *hhmm){
      int h=atoi(hhmm);if(!c.clock24){h%=12;if(!h)h=12;}
      return String(h)+String(hhmm+2);
    };
    center(t,"SUN "+clockText(w.sunrise)+"-"+clockText(w.sunset),184,1,0xFE60);
  }
}
// The Seasons theme lives in season_theme.h, included further down.
void drawSeasonClock(Adafruit_GFX &t,const Settings &c,const struct tm &tm,bool showIp,const String &ip,const Weather &w);
void seasonBackdrop(Adafruit_GFX &t,bool hill=true);
bool seasonThemeOn();
void drawClock(Adafruit_GFX &clockTft,const Settings &c,int holidayTheme,
               time_t now,bool showIp,const String &ip,const Weather &w){
  const uint16_t accent=primaryColor(holidayTheme),second=secondaryColor(holidayTheme);
  clockTft.fillScreen(BLACK);
  if(now<1700000000){ring(clockTft,accent,second);center(clockTft,"SYNCING TIME",112,2,WHITE);return;}
  struct tm t;dateTimeLocal(now,c,t);
  if(seasonThemeOn()){drawSeasonClock(clockTft,c,t,showIp,ip,w);return;}
  // Sixty tick marks, only when seconds are on; they light up as the minute passes.
  for(int i=0;i<60&&c.showSeconds;i++){
    const float a=i*PI/30.0f-PI/2,ca=cosf(a),sa=sinf(a);
    const int inner=i%5==0?107:112;
    const uint16_t color=i<=t.tm_sec?accent:(i%5==0?0x8410:0x39E7);
    clockTft.drawLine(120+(int)lroundf(inner*ca),120+(int)lroundf(inner*sa),
                      120+(int)lroundf(117*ca),120+(int)lroundf(117*sa),color);
  }
  int h=t.tm_hour;const bool pm=h>=12;if(!c.clock24){h%=12;if(h==0)h=12;}
  static const char* week[]={"SUNDAY","MONDAY","TUESDAY","WEDNESDAY","THURSDAY","FRIDAY","SATURDAY"};
  // With weather available, the day moves up to make room for it.
  center(clockTft,String(week[t.tm_wday]),w.valid?28:44,1,second);
  if(w.valid){
    weatherIcon(clockTft,93,57,2,w.code,w.day,0);
    temperature(clockTft,shownTemp(w.temp,c),140,49,2,WHITE);
  }
  const bool twoDigits=c.clock24||h>=10;
  const int width=twoDigits?174:134;
  int x=(240-width)/2;
  if(twoDigits){bigDigit(clockTft,x,78,h/10,WHITE);x+=40;}
  bigDigit(clockTft,x,78,h%10,WHITE);x+=34;
  clockTft.fillCircle(x+10,96,5,accent);clockTft.fillCircle(x+10,120,5,accent);x+=20;
  bigDigit(clockTft,x,78,t.tm_min/10,WHITE);bigDigit(clockTft,x+40,78,t.tm_min%10,WHITE);
  String zone=effectiveZoneLabel(now,c);
  if(zone.length()>9){int off=c.utcOffset/3600;zone=String("UTC")+(off>=0?String("+"):String(""))+String(off);}
  center(clockTft,(c.clock24?String(""):(pm?String("PM  "):String("AM  ")))+zone,152,1,accent,180);
  char buf[40];
  if(c.dateFormat==0)snprintf(buf,sizeof(buf),"%02d/%02d/%04d",t.tm_mon+1,t.tm_mday,t.tm_year+1900);
  else if(c.dateFormat==1)snprintf(buf,sizeof(buf),"%02d/%02d/%04d",t.tm_mday,t.tm_mon+1,t.tm_year+1900);
  else snprintf(buf,sizeof(buf),"%04d-%02d-%02d",t.tm_year+1900,t.tm_mon+1,t.tm_mday);
  // Show the IP IN PLACE OF the date during setup, not below the visible dial.
  if(showIp)center(clockTft,ip,180,1,DIM,154);
  else center(clockTft,String(buf),178,2,WHITE);
}
void renderClock(const Settings &c,int holidayTheme){
  const time_t now=time(nullptr);
  const bool showIp=WiFi.status()==WL_CONNECTED&&(millis()<30000UL||!c.locationSet);
  const String ip=showIp?WiFi.localIP().toString():String();
  const Weather w=currentWeather();
  present(clockTft,[&](Adafruit_GFX &t){drawClock(t,c,holidayTheme,now,showIp,ip,w);});
}
void rightFrame(Adafruit_GFX &t,uint16_t main,uint16_t alt){
  if(seasonThemeOn()){seasonBackdrop(t);return;}
  t.fillScreen(BLACK);ring(t,main,alt);
}
bool remembranceDay(int id);
// Greeting shown on the day itself, in the local language where it differs.
String dayGreeting(int id,const Settings &c){
  if(remembranceDay(id))return "WE REMEMBER";
  if(id==H_CHRISTMAS||id==H_CHRISTMASEVE){
    if(c.region==REG_DE)return "FROHE WEIHNACHTEN";
    if(c.region==REG_SE||c.region==REG_NO)return "GOD JUL";
    if(c.region==REG_DK)return "GLAEDELIG JUL";
    return "MERRY CHRISTMAS";
  }
  switch(id){
    case H_LUNARNY:return "HAPPY NEW YEAR";
    case H_DIWALI:return "HAPPY DIWALI";
    case H_HANUKKAH:return "HAPPY HANUKKAH";
    case H_EIDFITR:case H_EIDADHA:return "EID MUBARAK";
    case H_NEWYEAR:case H_NEWYEARSEVE:return "HAPPY NEW YEAR";
    case H_HALLOWEEN:return "HAPPY HALLOWEEN";
    case H_EASTER:return "HAPPY EASTER";
    case H_THANKSGIVING:return "GIVE THANKS";
    case H_VALENTINE:return "HAPPY VALENTINE'S";
    case H_MIDSUMMER:return c.region==REG_SE?"GLAD MIDSOMMAR":"GOD SANKTHANS";
    case H_GOODFRIDAY:return "GOOD FRIDAY";
    case H_CONSTNO:return c.region==REG_NO?"GRATULERER MED DAGEN":"CELEBRATE TODAY";
    default:return "CELEBRATE TODAY";
  }
}
String dateShort(CalendarDate d){static const char *months[]={"","JAN","FEB","MAR","APR","MAY","JUN","JUL","AUG","SEP","OCT","NOV","DEC"};char b[20];snprintf(b,sizeof(b),"%s %d",months[clampI(d.month,1,12)],d.day);return String(b);}
// Short screen labels keep important words legible at 2x rather than
// shrinking entire lines to the 1x system font.
bool remembranceDay(int id){
  return id==H_MEMORIALUS||id==H_VETERANSUS||id==H_REMEMBRANCE||id==H_ANZAC||
         id==H_ARMISTICEFR||id==H_REMEMBRANCESUNDAY;
}
String displayName(int id,const Settings &c){
  switch(id){
    case H_CHRISTMAS:return "CHRISTMAS";
    case H_CHRISTMASEVE:return "CHRISTMAS EVE";
    case H_SPRINGEQ:return "SPRING EQUINOX";
    case H_SUMMERSOL:return "SUMMER SOLSTICE";
    case H_AUTUMNEQ:return "AUTUMN EQUINOX";
    case H_WINTERSOL:return "WINTER SOLSTICE";
    case H_BASTILLE:return "BASTILLE DAY";
    case H_LABORFR:return "MAY DAY";
    case H_ANZAC:return "ANZAC DAY";
    case H_MEMORIALUS:return "MEMORIAL DAY";
    case H_VETERANSUS:return "VETERANS DAY";
    case H_LABORUS:return "LABOR DAY";
    case H_STDAVID:return "ST DAVID'S";
    case H_STANDREW:return "ST ANDREW'S";
    case H_STGEORGE:return "ST GEORGE'S";
    case H_BOXING:return "BOXING DAY";
    case H_STSTEPHEN:return c.region>=REG_DE?"2ND CHRISTMAS":"ST STEPHEN'S";
    case H_NEWYEAR:return "NEW YEAR";
    case H_VALENTINE:return "VALENTINE'S";
    case H_EASTER:return "EASTER";
    case H_GOODFRIDAY:return "GOOD FRIDAY";
    case H_EASTERMONDAY:return "EASTER MONDAY";
    case H_WHITMONDAY:return "WHIT MONDAY";
    case H_HALLOWEEN:return "HALLOWEEN";
    case H_THANKSGIVING:return "THANKSGIVING";
    case H_INDEPENDENCE:return "INDEPENDENCE";
    case H_STPATRICK:return "ST PATRICK'S";
    case H_MOTHERS:return "MOTHER'S DAY";
    case H_FATHERS:return "FATHER'S DAY";
    case H_REMEMBRANCE:return c.region==REG_US?"VETERANS DAY":"REMEMBRANCE";
    case H_CANADADAY:return "CANADA DAY";
    case H_AUSTRALIADAY:return "AUSTRALIA DAY";
    case H_BONFIRE:return "BONFIRE NIGHT";
    case H_NEWYEARSEVE:return "NEW YEAR'S EVE";
    case H_EARTHDAY:return "EARTH DAY";
    case H_STBRIGID:return "ST BRIGID'S";
    case H_MAYBANK:return "MAY BANK DAY";
    case H_JUNEBANK:return "JUNE BANK DAY";
    case H_AUGBANK:return "AUG BANK DAY";
    case H_OCTBANK:return "OCT BANK DAY";
    case H_REMEMBRANCESUNDAY:return "REMEMBRANCE";
    case H_SPRINGBANKUK:return "SPRING BANK DAY";
    case H_PENTECOST:return "PENTECOST";
    case H_IMBOLC:return "IMBOLC";
    case H_ASCENSION:return "ASCENSION";
    case H_UNITYDE:return "UNITY DAY";
    case H_STNICHOLAS:return "ST NICHOLAS";
    case H_WALPURGIS:return "WALPURGIS";
    case H_NATIONALSE:return "NATIONAL DAY";
    case H_CONSTNO:return c.region==REG_NO?"17. MAI":"NORWAY DAY";
    case H_CONSTDK:return c.region==REG_DK?"GRUNDLOVSDAG":"DENMARK DAY";
    case H_MIDSUMMER:return "MIDSUMMER";
    case H_LUCIA:return "LUCIA";
    case H_VICTORIACA:return "VICTORIA DAY";
    case H_LUNARNY:return "LUNAR YEAR";
    case H_DIWALI:return "DIWALI";
    case H_HANUKKAH:return "HANUKKAH";
    case H_EIDFITR:return "EID AL-FITR";
    case H_EIDADHA:return "EID AL-ADHA";
    default:return holidayName(id,c);
  }
}
// The circular display can only hold a short, prominent message. Detailed facts
// live on the phone dashboard rather than in 1-pixel-tiny on-device pages.
void viewHoliday(Adafruit_GFX &holidayTft,const Settings &c,const HolidayPick &pick,uint32_t beat,
                 CalendarDate today){
  const int id=pick.id;
  const uint8_t stage=c.testStage>=0?(uint8_t)clampI(c.testStage,0,4):sceneStage(pick.days);
  const uint8_t eventTheme=holidayTheme(id);
  const bool seasonal=c.seasonalScenes && c.autoHoliday && pick.days>30;
  const uint8_t visualTheme=seasonal?seasonTheme(today,c.region):eventTheme;
  const uint16_t main=primaryColor(visualTheme);
  holidayTft.fillScreen(BLACK);
  countdownRing(holidayTft,pick.days,main);
  String title=seasonal?(visualTheme==9?"SPRING":visualTheme==10?"SUMMER":visualTheme==11?"AUTUMN":"WINTER"):
    displayName(id,c);
  if(seasonal) festiveArt(holidayTft,visualTheme,c.motionEnabled?beat:0,0);
  else sceneArtwork(holidayTft,id,c,c.motionEnabled?beat:0,stage);
  // Long names drop to the small size, a little lower where the dial is wider.
  center(holidayTft,title,textWidth(holidayTft,title,2)<=safeTextWidth(40,CAPS[1])?40:50,2,main);
  const String unit=pick.days==1?"DAY":"DAYS";
  if(pick.days==0){
    wrapped(holidayTft,dayGreeting(id,c),159,2,24,WHITE);
  }else if(seasonal){
    center(holidayTft,displayName(id,c),158,1,WHITE);
    center(holidayTft,"IN "+String(pick.days)+" "+unit,182,2,main);
  }else if(pick.days==1){
    center(holidayTft,"TOMORROW",170,2,WHITE);
  }else{
    center(holidayTft,String(pick.days),156,3,WHITE);
    center(holidayTft,unit,192,1,main);
  }
}

void viewUpcoming(Adafruit_GFX &holidayTft,const Settings &c,CalendarDate today){
  rightFrame(holidayTft,0x6EFB,0x28C8);
  center(holidayTft,"UP NEXT",32,1,0x6EFB);
  int32_t origin=daysFromCivil(today.year,today.month,today.day);
  bool used[TOTAL_HOLIDAYS]={};
  for(int row=0;row<2;row++){
    int best=-1,days=99999;CalendarDate dt;
    for(int i=0;i<TOTAL_HOLIDAYS;i++){
      if(used[i]||!eventAvailable(i,c,true))continue;
      CalendarDate next=nextEventDate(i,today,c);
      if(next.year==0)continue;
      int distance=daysFromCivil(next.year,next.month,next.day)-origin;
      if(distance<days){best=i;days=distance;dt=next;}
    }
    if(best==-1)break;
    used[best]=true;
    const int y=68+row*74;
    center(holidayTft,displayName(best,c),y,2,WHITE);
    String when=days==0?String("TODAY"):dateShort(dt)+"  -  "+String(days)+(days==1?" day":" days");
    center(holidayTft,when,y+27,1,row==0?GOLD:0x6EFB);
    if(row==0)holidayTft.drawFastHLine(72,124,96,0x4208);
  }
}
// 0 scene, 1 sun and moon, 2 year wheel, 3 up next, 4 rotate, 5 weather.
// Rotation shows the views the owner ticked, skipping weather until there is some.
static const uint8_t ROTATION_VIEWS[5]={0,1,2,3,5};
int activeView(const Settings &c,uint32_t now){
  if(c.view!=4)return c.view;
  const bool haveWeather=currentWeather().valid;
  int list[5],count=0;
  for(int i=0;i<5;i++)
    if((c.rotation>>i&1)&&(ROTATION_VIEWS[i]!=5||haveWeather))list[count++]=ROTATION_VIEWS[i];
  if(!count)return c.rotation==16?5:0; // weather alone, still waiting
  return list[(now/((uint32_t)c.rotateSeconds*1000UL))%count];
}
// ---- Sun and Moon ----
// Height of the sun above the horizon in degrees (standard low-precision formula).
double sunAltitude(time_t utc,double lat,double lon){
  const double D=M_PI/180.0,n=utc/86400.0-10957.5; // days since noon, 1 Jan 2000
  const double L=280.460+0.9856474*n,g=(357.528+0.9856003*n)*D;
  const double lam=(L+1.915*sin(g)+0.020*sin(2*g))*D,eps=(23.439-0.0000004*n)*D;
  const double dec=asin(sin(eps)*sin(lam)),ra=atan2(cos(eps)*sin(lam),cos(lam));
  const double H=fmod(18.697374558+24.06570982441908*n,24.0)*15*D+lon*D-ra;
  return asin(sin(lat*D)*sin(dec)+cos(lat*D)*cos(dec)*cos(H))/D;
}
struct SunState {
  bool up=false,found=false;
  time_t now=0,from=0,to=0; // the last and next sunrise or sunset
};
SunState sunState(time_t now,const Settings &c){
  SunState s;s.now=now;
  auto above=[&](time_t t){return sunAltitude(t,c.lat,c.lon)>-0.833;};
  s.up=above(now);
  // Step away from now until the sun changes side, then narrow it to the minute.
  auto edge=[&](int step)->time_t{
    for(int i=1;i<=144;i++){
      time_t far=now+(time_t)step*i;
      if(above(far)==s.up)continue;
      time_t near=far-step;
      for(int k=0;k<8;k++){const time_t mid=near+(far-near)/2;if(above(mid)==s.up)near=mid;else far=mid;}
      return far;
    }
    return 0;
  };
  s.from=edge(-600);s.to=edge(600);s.found=s.from&&s.to;
  return s;
}
// 0 = new moon, 0.5 = full moon.
double moonPhase(time_t utc){
  const double p=fmod((utc-947182440.0)/86400.0/29.530588853,1.0);
  return p<0?p+1:p;
}
const char *moonName(double p){
  if(p<0.033||p>0.967)return "NEW MOON";
  if((p>0.217&&p<0.283)||(p>0.717&&p<0.783))return "HALF MOON";
  if(p>0.467&&p<0.533)return "FULL MOON";
  return p<0.5?"WAXING":"WANING";
}
void drawMoon(Adafruit_GFX &t,int cx,int cy,int r,double phase,bool south){
  const double edge=cos(phase*2*M_PI);
  for(int dy=-r;dy<=r;dy++){
    const int w=(int)lround(sqrt((double)(r*r-dy*dy)));
    t.drawFastHLine(cx-w,cy+dy,2*w+1,0x3186); // unlit side
    int a=phase<0.5?(int)lround(w*edge):-w,b=phase<0.5?w:(int)lround(-w*edge);
    if(south){const int swap=a;a=-b;b=-swap;}
    if(b>a)t.drawFastHLine(cx+a,cy+dy,b-a+1,0xEF7D);
  }
}
String localClock(time_t utc,const Settings &c){
  struct tm t;dateTimeLocal(utc,c,t);
  int h=t.tm_hour;if(!c.clock24){h%=12;if(!h)h=12;}
  char out[16];snprintf(out,sizeof(out),"%d:%02d",h,t.tm_min);return String(out);
}
void viewSun(Adafruit_GFX &t,const Settings &c,const SunState &s,uint32_t beat){
  rightFrame(t,0x6EFB,0x28C8);
  if(!c.locationSet){center(t,"SUN & MOON",92,2,0x6EFB);center(t,"SET LOCATION",126,1,WHITE);return;}
  const double phase=moonPhase(s.now);
  center(t,s.up?"DAYLIGHT":moonName(phase),38,1,s.up?0xFE60:0x9DDF);
  static const uint8_t STARS[][2]={{52,88},{66,66},{88,104},{101,58},{118,92},{139,62},{150,108},
    {171,77},{190,99},{73,124},{164,128},{122,121},{42,113},{199,120}};
  if(!s.up)for(int i=0;i<14;i++)
    fillStar(t,STARS[i][0],STARS[i][1],(beat+i)%5==0?3:1,i%3?0x8410:WHITE);
  for(int i=0;i<=36;i++){ // path across the sky
    const float a=PI+i*PI/36;
    t.drawPixel(120+(int)lroundf(66*cosf(a)),136+(int)lroundf(66*sinf(a)),0x8410);
  }
  t.drawFastHLine(36,136,169,s.up?0x3D89:0x39E7);
  float f=s.found&&s.to>s.from?(float)(s.now-s.from)/(float)(s.to-s.from):0.5f;
  const float a=PI+f*PI;
  const int x=120+(int)lroundf(66*cosf(a)),y=136+(int)lroundf(66*sinf(a));
  if(s.up){
    for(int i=0;i<8;i++){
      const float r=i*PI/4+((beat&1)?PI/16:0);
      t.drawLine(x+(int)(14*cosf(r)),y+(int)(14*sinf(r)),x+(int)(19*cosf(r)),y+(int)(19*sinf(r)),0xFE60);
    }
    t.fillCircle(x,y,11,0xFE60);
  }else drawMoon(t,x,y,14,phase,c.lat<0);
  if(!s.found){center(t,s.up?"SUN ALL DAY":"POLAR NIGHT",160,2,WHITE);return;}
  const long minutes=(long)((s.to-s.now+59)/60);
  center(t,s.up?"SUNSET IN":"SUNRISE IN",145,1,DIM);
  center(t,String((int)(minutes/60))+"h "+String((int)(minutes%60))+"m",164,2,WHITE);
  const time_t rise=s.up?s.from:s.to,set=s.up?s.to:s.from;
  center(t,localClock(rise,c)+"  -  "+localClock(set,c),189,1,0xFE60);
}

// ---- Year Wheel ----
struct YearData {
  int year=2026,today=0,length=365,count=0,nextId=-1,nextDays=0,nextDay=0;
  struct Mark{uint16_t day,color;bool personal;} mark[TOTAL_HOLIDAYS];
};
void yearData(const Settings &c,CalendarDate today,YearData &y){
  const int32_t jan1=daysFromCivil(today.year,1,1),now=daysFromCivil(today.year,today.month,today.day);
  y.year=today.year;y.today=now-jan1;y.length=daysFromCivil(today.year+1,1,1)-jan1;
  y.count=0;y.nextId=-1;
  for(int i=0;i<TOTAL_HOLIDAYS;i++){
    if(!eventAvailable(i,c,true))continue;
    const CalendarDate d=nextEventDate(i,today,c);
    if(d.year==0)continue;
    const int days=daysFromCivil(d.year,d.month,d.day)-now;
    if(days>366)continue;
    // Each occasion sits at its own place in the calendar, wrapping into next year.
    const int place=daysFromCivil(today.year,d.month,d.day)-jan1;
    y.mark[y.count++]={(uint16_t)place,primaryColor(holidayTheme(i)),i>=CUSTOM_START};
    if(y.nextId<0||days<y.nextDays){y.nextId=i;y.nextDays=days;y.nextDay=place;}
  }
}
void viewYear(Adafruit_GFX &t,const Settings &c,const YearData &y,uint32_t beat){
  if(seasonThemeOn())seasonBackdrop(t,false);else t.fillScreen(BLACK);
  auto px=[&](float day,int r){return 120+(int)lroundf(r*cosf(day*2*PI/y.length-PI/2));};
  auto py=[&](float day,int r){return 120+(int)lroundf(r*sinf(day*2*PI/y.length-PI/2));};
  // The part of the year already gone is dim; what is still to come is brighter.
  for(int d=0;d<y.length;d++)t.fillCircle(px(d,84),py(d,84),1,d<y.today?0x2945:0x6B4D);
  static const char *const M="JFMAMJJASOND";
  t.setFont(FONTS[0]);t.setTextSize(1);
  for(int m=0;m<12;m++){
    const float mid=m*y.length/12.0f+y.length/24.0f;
    const char letter[2]={M[m],0};
    int16_t bx,by;uint16_t w,h;t.getTextBounds(letter,0,0,&bx,&by,&w,&h);
    t.setTextColor(m*y.length/12<=y.today&&y.today<(m+1)*y.length/12?WHITE:0x8410);
    t.setCursor(px(mid,104)-(int)w/2-bx,py(mid,104)-(int)h/2-by);t.print(letter);
  }
  t.setFont(nullptr);
  for(int i=0;i<y.count;i++){
    const int x=px(y.mark[i].day,84),z=py(y.mark[i].day,84);
    if(y.mark[i].personal){t.fillCircle(x,z,5,WHITE);t.fillCircle(x,z,3,y.mark[i].color);}
    else t.fillCircle(x,z,3,y.mark[i].color);
  }
  // Today's hand, and a ring around whatever is next.
  for(int side=-1;side<=1;side++)
    t.drawLine(px(y.today,68)+side,py(y.today,68),px(y.today,94)+side,py(y.today,94),WHITE);
  center(t,String(y.year),72,1,DIM);
  if(y.nextId<0){center(t,"NO DATES",112,2,WHITE);return;}
  t.drawCircle(px(y.nextDay,84),py(y.nextDay,84),(beat&1)?8:7,WHITE);
  const String name=displayName(y.nextId,c);
  const uint16_t tint=primaryColor(holidayTheme(y.nextId));
  int split=-1,narrowest=9999; // long names go on two lines
  if(textWidth(t,name,2)>146)for(int i=1;i<(int)name.length()-1;i++){
    if(name[i]!=' ')continue;
    const int w=max(textWidth(t,name.substring(0,i),2),textWidth(t,name.substring(i+1,name.length()),2));
    if(w<narrowest){split=i;narrowest=w;}
  }
  if(split<0)center(t,name,104,2,tint,146);
  else{
    const int sz=narrowest<=146?2:1; // both lines the same size
    center(t,name.substring(0,split),94,sz,tint,146);
    center(t,name.substring(split+1,name.length()),115,sz,tint,146);
  }
  if(y.nextDays==0)center(t,"TODAY",142,2,WHITE);
  else center(t,"IN "+String(y.nextDays)+(y.nextDays==1?" DAY":" DAYS"),142,1,WHITE);
}

#include "season_theme.h"
bool seasonThemeOn(){return themeSeason>=0;}

void renderRight(const Settings &c,CalendarDate today){
  const int mode=activeView(c,millis());
  if(mode==1){
    const SunState sun=sunState(time(nullptr),c);
    const uint32_t beat=c.motionEnabled?millis()/650UL:0;
    present(holidayTft,[&](Adafruit_GFX &t){viewSun(t,c,sun,beat);});return;
  }
  if(mode==2){
    static YearData year; // too large for the stack
    yearData(c,today,year);
    const uint32_t beat=c.motionEnabled?millis()/650UL:0;
    present(holidayTft,[&](Adafruit_GFX &t){viewYear(t,c,year,beat);});return;
  }
  if(mode==5){
    const Weather w=currentWeather();
    const uint32_t beat=c.motionEnabled?millis()/650UL:0;
    present(holidayTft,[&](Adafruit_GFX &t){viewWeather(t,c,w,beat);});return;
  }
  if(mode==3){present(holidayTft,[&](Adafruit_GFX &t){viewUpcoming(t,c,today);});return;}
  HolidayPick pick=nextHoliday(today,c,c.autoHoliday?0:1);
  if(pick.id<0){
    present(holidayTft,[](Adafruit_GFX &t){rightFrame(t,0x6EFB,0x2452);center(t,"ADD A HOLIDAY",103,2,WHITE);});
    return;
  }
  // In the Seasons theme the landscape counts down, then the occasion's own
  // scene takes over on the eve and the day.
  if(themeSeason>=0&&pick.days>1&&c.testStage<0){
    const time_t now=time(nullptr);
    present(holidayTft,[&](Adafruit_GFX &t){viewSeason(t,c,pick,now);});return;
  }
  const uint32_t beat=millis()/650UL;
  present(holidayTft,[&](Adafruit_GFX &t){viewHoliday(t,c,pick,beat,today);});
}
void jsonReply(JsonDocument &d,int code=200){String out;serializeJson(d,out);server.send(code,"application/json",out);}
void bad(const String &s){JsonDocument d;d["error"]=s;jsonReply(d,400);}
void getConfig(){
  Settings c=snapshot();JsonDocument d;
  d["wifi"]=WiFi.status()==WL_CONNECTED?"connected":"not connected";
  d["homeIp"]=WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():"";
  d["setupActive"]=apActive;d["locked"]=pagePassword.length()>0;d["site"]=c.site;d["lat"]=c.lat;d["lon"]=c.lon;
  d["locationSet"]=c.locationSet;d["timezone"]=c.timezone;
  d["tzAbbr"]=effectiveZoneLabel(time(nullptr),c);d["tzMode"]=c.tzMode;
  d["autoZoneReady"]=c.timezone.length()>0&&c.timezone!="UTC";
  d["clock24"]=c.clock24;d["seconds"]=c.showSeconds;d["dateFormat"]=c.dateFormat;
  d["region"]=c.region;d["holiday"]=c.holiday;d["autoHoliday"]=c.autoHoliday;
  d["showWorldwide"]=c.showWorldwide;d["seasonalScenes"]=c.seasonalScenes;
  d["motionEnabled"]=c.motionEnabled;d["includeObservances"]=c.includeObservances;
  d["theme"]=c.theme;d["testSeason"]=c.testSeason;
  d["tempUnit"]=c.tempUnit;d["extras"]=c.extras;d["rotation"]=c.rotation;
  d["nightOn"]=c.nightOn;d["nightLevel"]=c.nightLevel;
  d["tiltLeft"]=tiltLeft;d["tiltRight"]=tiltRight;
  auto hhmm=[](int m){char b[16];snprintf(b,sizeof(b),"%02d:%02d",m/60,m%60);return String(b);};
  d["nightStart"]=hhmm(c.nightStart);d["nightEnd"]=hhmm(c.nightEnd);
  const Weather w=currentWeather();
  if(w.valid){
    JsonObject o=d["weather"].to<JsonObject>();
    o["temp"]=shownTemp(w.temp,c);o["high"]=shownTemp(w.high,c);o["low"]=shownTemp(w.low,c);
    o["rain"]=w.rain;o["text"]=weatherText(w.code);o["unit"]=useFahrenheit(c)?"F":"C";
  }
  d["view"]=c.view;d["rotateSeconds"]=c.rotateSeconds;d["testStage"]=c.testStage;
  JsonArray list=d["holidays"].to<JsonArray>();
  for(int i=0;i<TOTAL_HOLIDAYS;i++){
    JsonObject h=list.add<JsonObject>();h["id"]=i;h["name"]=holidayName(i,c);
    h["available"]=eventAvailable(i,c,false);h["regions"]=i<H_COUNT?HOLIDAYS[i].regions:ALL_REGIONS;
    h["cultural"]=i<H_COUNT?culturalEvent(i):false;h["custom"]=i>=CUSTOM_START;
    if(optionalEvent(i))h["extra"]=1<<(i-H_LUNARNY);
  }
  JsonArray custom=d["custom"].to<JsonArray>();
  for(int i=0;i<3;i++){JsonObject o=custom.add<JsonObject>();o["name"]=c.custom[i].title;
    o["month"]=c.custom[i].month;o["day"]=c.custom[i].day;}
  const time_t now=time(nullptr);
  if(now>1700000000){
    CalendarDate today=localDate(now,c);HolidayPick h=nextHoliday(today,c,c.autoHoliday?0:1);
    if(h.id>=0){d["nextName"]=holidayName(h.id,c);d["daysLeft"]=h.days;
      d["funFact"]=holidayFact(h.id);d["sceneStage"]=sceneStage(h.days);
      d["sceneDescription"]=h.days==0?"Celebration":h.days==1?"The eve":h.days<=7?"Final week":h.days<=30?"Approaching":"Seasonal";
      d["nextDate"]=formatDay(h.date);}else d["nextName"]="No selected holiday";
  }
  jsonReply(d);
}
void saveWifi(){
  String ssid=server.arg("ssid"),pw=server.arg("password");ssid.trim();
  if(!ssid.length()||ssid.length()>32||pw.length()>63){bad("Invalid Wi-Fi details");return;}
  xSemaphoreTake(guard,portMAX_DELAY);cfg.ssid=ssid;cfg.password=pw;xSemaphoreGive(guard);
  savePrefs();WiFi.disconnect(false,false);connectHome();needTimezone=true;refreshClock=true;
  JsonDocument d;d["message"]="Wi-Fi saved. Reconnect your phone to your home network.";jsonReply(d);
}
void saveLocation(){
  if(!server.hasArg("lat")||!server.hasArg("lon")){bad("Coordinates required");return;}
  float lat=server.arg("lat").toFloat(),lon=server.arg("lon").toFloat();
  if(!isfinite(lat)||!isfinite(lon)||lat<-90||lat>90||lon<-180||lon>180){bad("Coordinates out of range");return;}
  String site=server.arg("site");site.trim();if(site.length()>30)site.remove(30);
  xSemaphoreTake(guard,portMAX_DELAY);cfg.lat=lat;cfg.lon=lon;cfg.site=site;
  cfg.locationSet=true;cfg.timezone="UTC";cfg.tzAbbr="UTC";cfg.utcOffset=0;
  weather.valid=false;
  xSemaphoreGive(guard);savePrefs();needTimezone=true;refreshClock=true;refreshHoliday=true;
  JsonDocument d;d["message"]="Location saved. Time zone will update automatically.";jsonReply(d);
}
void saveDisplay(){
  if(!server.hasArg("region")||!server.hasArg("holiday")||!server.hasArg("view")||
     !server.hasArg("rotateSeconds")||!server.hasArg("dateFormat")||!server.hasArg("tzMode")){bad("Missing settings");return;}
  int region=server.arg("region").toInt(),id=server.arg("holiday").toInt();
  int view=server.arg("view").toInt(),period=server.arg("rotateSeconds").toInt();
  int date=server.arg("dateFormat").toInt();
  int tzMode=server.arg("tzMode").toInt();
  if(region<0||region>REGION_MAX||id<0||id>=TOTAL_HOLIDAYS||view<0||view>5||period<10||period>60||date<0||date>2||tzMode<0||tzMode>=ZONE_COUNT){bad("Invalid screen preference");return;}
  Settings c=snapshot();
  c.region=region;c.holiday=id;c.autoHoliday=server.arg("autoHoliday")=="1";
  c.showWorldwide=server.arg("showWorldwide")=="1";
  c.seasonalScenes=server.arg("seasonalScenes")=="1";
  c.motionEnabled=server.arg("motionEnabled")=="1";
  c.includeObservances=server.arg("includeObservances")=="1";
  c.testStage=server.hasArg("testStage")?clampI(server.arg("testStage").toInt(),-1,4):-1;
  c.view=view;c.rotateSeconds=period;
  if(server.hasArg("theme"))c.theme=clampI(server.arg("theme").toInt(),0,1);
  c.testSeason=server.hasArg("testSeason")?clampI(server.arg("testSeason").toInt(),-1,3):-1;
  if(server.hasArg("tempUnit"))c.tempUnit=clampI(server.arg("tempUnit").toInt(),0,2);
  if(server.hasArg("extras"))c.extras=server.arg("extras").toInt()&31;
  if(server.hasArg("rotation")){
    c.rotation=server.arg("rotation").toInt()&31;
    if(!c.rotation){
      if(view==4){bad("Tick at least one view to rotate");return;}
      c.rotation=31;
    }
  }
  if(server.hasArg("nightOn")){
    c.nightOn=server.arg("nightOn")=="1";
    c.nightLevel=clampI(server.arg("nightLevel").toInt(),0,2);
    auto minutes=[](const String &v,int fallback){
      int h=0,m=0;
      return sscanf(v.c_str(),"%d:%d",&h,&m)==2&&h>=0&&h<24&&m>=0&&m<60?h*60+m:fallback;
    };
    c.nightStart=minutes(server.arg("nightStart"),c.nightStart);
    c.nightEnd=minutes(server.arg("nightEnd"),c.nightEnd);
  }c.dateFormat=date;c.tzMode=tzMode;
  c.clock24=server.arg("clock24")=="1";c.showSeconds=server.arg("seconds")=="1";
  for(int i=0;i<3;i++){
    String n=server.arg(String("name")+String(i));n.trim();if(n.length()>24)n.remove(24);
    int month=server.arg(String("month")+String(i)).toInt(),day=server.arg(String("day")+String(i)).toInt();
    if(month<0||month>12||day<0||day>31){bad("Custom date out of range");return;}
    CustomDay custom;custom.title=n;custom.month=month;custom.day=day;
    if((n.length()||month||day)&&!validCustom(custom)){bad("Each custom event needs a title and valid month/day");return;}
    c.custom[i]=custom;
  }
  if(!c.autoHoliday && !eventAvailable(c.holiday,c,false)){
    bad("That occasion is not in this region. Enable Show worldwide holidays or select another occasion.");return;
  }
  if(!c.autoHoliday && c.holiday>=CUSTOM_START && !validCustom(c.custom[c.holiday-CUSTOM_START])){
    bad("Please complete the selected custom holiday first");return;
  }
  xSemaphoreTake(guard,portMAX_DELAY);
  cfg.region=c.region;cfg.holiday=c.holiday;cfg.autoHoliday=c.autoHoliday;
  cfg.showWorldwide=c.showWorldwide;cfg.seasonalScenes=c.seasonalScenes;
  cfg.motionEnabled=c.motionEnabled;cfg.includeObservances=c.includeObservances;cfg.testStage=c.testStage;
  cfg.view=c.view;cfg.rotateSeconds=c.rotateSeconds;cfg.dateFormat=c.dateFormat;
  cfg.tzMode=c.tzMode;cfg.tempUnit=c.tempUnit;
  cfg.theme=c.theme;cfg.testSeason=c.testSeason;
  cfg.rotation=c.rotation;cfg.extras=c.extras;cfg.nightOn=c.nightOn;cfg.nightLevel=c.nightLevel;
  cfg.nightStart=c.nightStart;cfg.nightEnd=c.nightEnd;
  cfg.clock24=c.clock24;cfg.showSeconds=c.showSeconds;
  for(int i=0;i<3;i++)cfg.custom[i]=c.custom[i];
  xSemaphoreGive(guard);
  if(server.hasArg("tiltLeft"))tiltLeft=clampI(server.arg("tiltLeft").toInt(),-TILT_MAX,TILT_MAX);
  if(server.hasArg("tiltRight"))tiltRight=clampI(server.arg("tiltRight").toInt(),-TILT_MAX,TILT_MAX);
  configureTimezone(c.tzMode);
  if(c.tzMode==0)needTimezone=true;
  savePrefs();refreshClock=true;refreshHoliday=true;
  JsonDocument d;d["message"]="Season Clock settings saved. No restart needed.";jsonReply(d);
}
// Asks for the page password if the owner has set one.
bool signedIn(){
  if(!pagePassword.length()||server.authenticate("clock",pagePassword.c_str()))return true;
  server.requestAuthentication(BASIC_AUTH,"Season Clock","Password needed");
  return false;
}
// Changes must come from our own page. Other websites cannot add this header.
bool ownPage(){
  if(!signedIn())return false;
  if(server.header("X-Clock")=="1")return true;
  server.send(403,"application/json","{\"error\":\"Reload the settings page and try again\"}");
  return false;
}
void savePassword(){
  const String next=server.arg("password");
  if(next.length()&&(next.length()<6||next.length()>32)){bad("Use 6 to 32 characters");return;}
  for(unsigned i=0;i<next.length();i++)
    if(next[i]<33||next[i]>126){bad("Use letters, numbers and symbols, without spaces");return;}
  pagePassword=next;prefs.putString("webpass",pagePassword);
  JsonDocument d;d["message"]=next.length()?"Password saved. Sign in with the name clock.":"Password removed.";
  jsonReply(d);
}
void initWeb(){
  server.on("/",HTTP_GET,[](){if(signedIn())server.send_P(200,"text/html",SEASON_UI);});
  server.on("/setup",HTTP_GET,[](){server.sendHeader("Location","/",true);server.send(302,"text/plain","");});
  server.on("/api/config",HTTP_GET,[](){if(signedIn())getConfig();});
  server.on("/api/scan",HTTP_GET,[](){
    if(!signedIn())return;
    int n=WiFi.scanNetworks(false,true);JsonDocument d;JsonArray a=d["networks"].to<JsonArray>();
    if(n>=0){for(int i=0;i<n&&i<30;i++){
      JsonObject o=a.add<JsonObject>();o["ssid"]=WiFi.SSID(i);o["rssi"]=WiFi.RSSI(i);
    }}WiFi.scanDelete();jsonReply(d);
  });
  server.on("/api/wifi",HTTP_POST,[](){if(ownPage())saveWifi();});
  server.on("/api/location",HTTP_POST,[](){if(ownPage())saveLocation();});
  server.on("/api/display",HTTP_POST,[](){if(ownPage())saveDisplay();});
  server.onNotFound([](){server.send(404,"text/plain","Page not found");});
  server.on("/api/password",HTTP_POST,[](){if(ownPage())savePassword();});
  static const char *headers[]={"X-Clock"};
  server.collectHeaders(headers,1);
  server.begin();
}
void setup(){
  Serial.begin(115200);delay(250);
  guard=xSemaphoreCreateMutex();loadPrefs();
  SPI.begin(18,19,23,-1);
  pinMode(CLK_CS,OUTPUT);pinMode(HOL_CS,OUTPUT);
  digitalWrite(CLK_CS,HIGH);digitalWrite(HOL_CS,HIGH);
  clockTft.begin(27000000);holidayTft.begin(27000000);
  clockTft.setRotation(0);holidayTft.setRotation(0);
  clockTft.fillScreen(BLACK);holidayTft.fillScreen(BLACK);
  pinMode(0,INPUT_PULLUP); // BOOT button
  present(clockTft,[](Adafruit_GFX &t){t.fillScreen(BLACK);center(t,"SEASON",91,2,GOLD);center(t,"CLOCK",115,2,WHITE);});
  present(holidayTft,[](Adafruit_GFX &t){t.fillScreen(BLACK);center(t,"SEASON",91,2,GOLD);center(t,"SCENES",115,2,WHITE);});
  startAP();connectHome();initWeb();
  configTime(0,0,"pool.ntp.org","time.google.com");
  configureTimezone(cfg.tzMode);
  xTaskCreatePinnedToCore(weatherWorker,"weather",10240,nullptr,1,nullptr,0);
}
void viewSetup(Adafruit_GFX &t){
  rightFrame(t,GOLD,0x39E7);
  center(t,"SETUP WI-FI",36,1,GOLD);
  center(t,"SeasonClock-Setup",68,1,WHITE);
  center(t,"PASSWORD",100,1,DIM);
  center(t,apPassword,122,3,WHITE);
  center(t,"then open",162,1,DIM);
  center(t,"192.168.4.1",184,1,GOLD);
}
// Holding the BOOT button for five seconds removes a forgotten page password.
void checkResetButton(){
  static uint32_t since=0;static bool done=false;
  if(digitalRead(0)==HIGH){since=0;done=false;return;}
  if(!since){since=millis();return;}
  if(done||millis()-since<5000UL)return;
  done=true;pagePassword="";prefs.remove("webpass");
  present(holidayTft,[](Adafruit_GFX &t){rightFrame(t,GOLD,0x39E7);
    center(t,"PASSWORD",92,2,WHITE);center(t,"REMOVED",124,2,GOLD);});
  delay(3000);refreshHoliday=true;
}
void loop(){
  server.handleClient();
  checkResetButton();
  const uint32_t now=millis();
  // Show the setup details until the clock is on a network, or after two minutes offline.
  static uint32_t lastOnline=0;static bool setupShown=false;
  if(WiFi.status()==WL_CONNECTED)lastOnline=now;
  static uint32_t prevClockPoll=0,prevRight=0,prevWifi=0,reconnectAt=0;
  static int64_t lastMinute=-1;static bool ipShown=false;
  static int previousMode=-1,previousId=-1;static int32_t previousDate=-1;
  Settings c=snapshot();time_t utc=time(nullptr);
  CalendarDate today=utc>1700000000?localDate(utc,c):CalendarDate{2026,1,1};
  static HolidayPick chosen;static uint32_t prevPick=0;
  if(!prevPick||refreshHoliday||refreshClock||now-prevPick>=1000){prevPick=now;chosen=nextHoliday(today,c,c.autoHoliday?0:1);}
  int theme=chosen.id>=0?holidayTheme(chosen.id):4;
  updateTheme(c,today,utc);
  const int level=brightnessFor(utc,c);
  if(level!=brightness){brightness=level;refreshClock=true;refreshHoliday=true;prevClockPoll=0;}
  if(now-prevClockPoll>=1000){
    prevClockPoll=now;
    int64_t minute=utc>1700000000?(int64_t)utc/60:-1;
    bool showIp=WiFi.status()==WL_CONNECTED&&(now<30000UL||!c.locationSet);
    if(c.showSeconds||minute!=lastMinute||showIp!=ipShown||refreshClock){
      lastMinute=minute;ipShown=showIp;refreshClock=false;
      renderClock(c,theme);
    }
  }
  int mode=activeView(c,now);
  int32_t dnum=daysFromCivil(today.year,today.month,today.day);
  // Animation frames run about once per 650ms.
  uint32_t minimum=((mode<=2||mode==5) && c.motionEnabled)?650UL:30000UL;
  // The landscape moves more smoothly than the other scenes.
  if(mode==0&&themeSeason>=0&&chosen.days>1&&c.motionEnabled)minimum=300UL;
  const bool needSetup=apActive&&WiFi.status()!=WL_CONNECTED&&(!c.ssid.length()||now-lastOnline>120000UL);
  if(needSetup!=setupShown){setupShown=needSetup;refreshHoliday=true;}
  if(needSetup){
    if(refreshHoliday){refreshHoliday=false;present(holidayTft,viewSetup);}
  }else if(refreshHoliday||mode!=previousMode||chosen.id!=previousId||dnum!=previousDate||now-prevRight>=minimum){
    previousMode=mode;previousId=chosen.id;previousDate=dnum;prevRight=now;
    refreshHoliday=false;
    if(utc<=1700000000)
      present(holidayTft,[](Adafruit_GFX &t){rightFrame(t,0x6EFB,0x2452);center(t,"SYNCING TIME",106,2,WHITE);});
    else renderRight(c,today);
  }
  if(now-prevWifi>=5000){
    prevWifi=now;
    bool connected=WiFi.status()==WL_CONNECTED;
    if(!connected){
      if(!reconnectAt||now-reconnectAt>20000UL){WiFi.reconnect();reconnectAt=now;}
      if(!apActive)startAP();
    }else{
      if(!everConnected){everConnected=true;refreshClock=true;needTimezone=true;
        Serial.printf("[WiFi] Home IP %s\n",WiFi.localIP().toString().c_str());}
      reconnectAt=0;
      if(apActive && c.locationSet && now-apStart>AP_GRACE){
        WiFi.softAPdisconnect(true);WiFi.mode(WIFI_STA);apActive=false;
      }
    }
  }
  delay(5);
}
