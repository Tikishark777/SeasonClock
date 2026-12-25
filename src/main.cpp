/*
 * Season Clock - Every Season. Every Celebration. Every Moment.
 * v0.4.0 International Living Scenes Test - independent holiday clock by John Christensen (@Tikishark777).
 * Compatible with original SkyOrb dual GC9A01 hardware pinout (GulfCoastMaker).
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
#include "web_ui.h"
#include "band_canvas.h"

static constexpr int CLK_CS=16, CLK_DC=17, CLK_RST=21;
static constexpr int HOL_CS=5, HOL_DC=2, HOL_RST=4;
static constexpr uint16_t BLACK=0x0000, WHITE=0xffff, DIM=0x7390, GOLD=0xfe29;
static constexpr uint32_t TZ_PERIOD=6UL*3600000UL, AP_GRACE=15UL*60000UL;
static constexpr int REG_US=0,REG_UK=1,REG_IE=2,REG_CA=3,REG_AU=4,REG_FR=5;
static constexpr uint8_t ALL_REGIONS=63;

struct CustomDay {String title="";uint8_t month=0,day=0;};
struct Settings {
  String ssid="",password="",site="",timezone="UTC",tzAbbr="UTC";
  float lat=0,lon=0;
  int utcOffset=0,region=0,holiday=0,view=0,rotateSeconds=20,dateFormat=0,tzMode=0;
  bool autoHoliday=true,clock24=false,showSeconds=false,locationSet=false;
  bool showWorldwide=false,seasonalScenes=true,motionEnabled=true,includeObservances=true;
  int testStage=-1; // -1 = real calendar; 0..4 = visual preview (temporary setting).
  CustomDay custom[3];
};
struct CalendarDate {
  int year,month,day;
  CalendarDate(int y=0,int m=0,int d=0):year(y),month(m),day(d){}
};
struct HolidayDef {const char *name;uint8_t theme,regions;const char *fact;};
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
  H_COUNT
};
static const HolidayDef HOLIDAYS[H_COUNT]={
  {"Christmas Day",0,ALL_REGIONS,"A decorated evergreen is a Christmas tradition in many places."},
  {"Boxing Day",0,(1<<REG_UK)|(1<<REG_CA)|(1<<REG_AU),"Boxing Day is observed on December 26 in several Commonwealth countries."},
  {"St. Stephen's Day",7,(1<<REG_IE),"St. Stephen's Day is observed on December 26 in Ireland and parts of Europe."},
  {"New Year's Day",4,ALL_REGIONS,"The first day of the Gregorian calendar year is January 1."},
  {"Valentine's Day",3,ALL_REGIONS,"Valentine's Day is celebrated on February 14 in many countries."},
  {"Easter Sunday",2,ALL_REGIONS,"Western Easter changes dates each year."},
  {"Good Friday",7,ALL_REGIONS,"Good Friday is two days before Western Easter Sunday."},
  {"Easter Monday",2,ALL_REGIONS,"Easter Monday follows Easter Sunday."},
  {"Whit Monday",7,(1<<REG_IE)|(1<<REG_UK)|(1<<REG_FR),"Whit Monday follows Pentecost; it is not Ireland's modern June bank holiday."},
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
  {"Labor Day — USA",4,(1<<REG_US),"In the U.S., Labor Day is the first Monday of September."},
  {"St. George's Day — England",4,(1<<REG_UK),"St. George's Day is April 23 in England."},
  {"St. David's Day — Wales",5,(1<<REG_UK),"Wales marks St. David's Day on March 1."},
  {"St. Andrew's Day — Scotland",5,(1<<REG_UK),"Scotland marks St. Andrew's Day on November 30."},
  {"Remembrance Sunday — UK",7,(1<<REG_UK),"In the UK, Remembrance Sunday is the second Sunday in November."},
  {"Spring Bank Holiday — UK",5,(1<<REG_UK),"The late May bank holiday normally falls on the last Monday of May in England and Wales."},
  {"ANZAC Day — Australia",7,(1<<REG_AU),"ANZAC Day is observed on April 25."},
  {"Bastille Day — France",4,(1<<REG_FR),"France celebrates its national day on July 14."},
  {"Armistice Day — France",7,(1<<REG_FR),"France marks the 1918 armistice on November 11."},
  {"Labour Day — France",5,(1<<REG_FR),"The lily of the valley is closely associated with May 1 in France."},
  {"Veterans Day — USA",7,(1<<REG_US),"Veterans Day in the United States is observed on November 11."},
  {"Pentecost Sunday",7,(1<<REG_IE)|(1<<REG_UK)|(1<<REG_FR),"Pentecost Sunday falls 49 days after Easter Sunday."},
  {"Imbolc — Seasonal Observance",5,(1<<REG_IE),"Imbolc is a traditional early-February seasonal observance."},
  {"Spring Equinox",9,ALL_REGIONS,"The spring equinox marks a seasonal turning point; the hemisphere changes its date."},
  {"Summer Solstice",10,ALL_REGIONS,"The summer solstice brings the longest daylight period of the year."},
  {"Autumn Equinox",11,ALL_REGIONS,"The autumn equinox signals the arrival of astronomical autumn."},
  {"Winter Solstice",12,ALL_REGIONS,"The winter solstice brings the shortest daylight period of the year."}
};

static constexpr int CUSTOM_START=H_COUNT, TOTAL_HOLIDAYS=H_COUNT+3;

Adafruit_GC9A01A clockTft(CLK_CS,CLK_DC,CLK_RST);
Adafruit_GC9A01A holidayTft(HOL_CS,HOL_DC,HOL_RST);
WebServer server(80);
static BandCanvas band; // Shared by both screens; only loop() draws.
// draw() runs once per strip, so it must produce the same picture every time:
// read the clock, millis() and Wi-Fi state BEFORE calling present().
template <typename Draw>
void present(Adafruit_GC9A01A &tft,Draw draw){
  for(int16_t top=0;top<BandCanvas::SIZE;top+=BandCanvas::ROWS){
    band.startBand(top);
    draw(band);
    tft.drawRGBBitmap(0,top,band.pixels(),BandCanvas::SIZE,BandCanvas::ROWS);
  }
}
Preferences prefs;
SemaphoreHandle_t guard;
Settings cfg;
volatile bool needTimezone=true,refreshClock=true,refreshHoliday=true;
bool apActive=false,everConnected=false;
uint32_t apStart=0,lastTZ=0;
Settings snapshot(){xSemaphoreTake(guard,portMAX_DELAY);Settings c=cfg;xSemaphoreGive(guard);return c;}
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
    case H_MOTHERS:{
      if(c.region==REG_UK||c.region==REG_IE)return addDays(easter,-21);
      if(c.region==REG_FR){CalendarDate may=lastWeekday(year,5,0);
        if(daysFromCivil(may.year,may.month,may.day)==daysFromCivil(addDays(easter,49).year,addDays(easter,49).month,addDays(easter,49).day))return nthWeekday(year,6,0,1);
        return may;}
      return nthWeekday(year,5,0,2);
    }
    case H_FATHERS:return c.region==REG_AU?nthWeekday(year,9,0,1):nthWeekday(year,6,0,3);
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
    case H_STGEORGE:case H_STDAVID:case H_STANDREW:return true;
    default:return false;
  }
}
bool eventAvailable(int id,const Settings &c,bool autoMode){
  if(id>=CUSTOM_START&&id<TOTAL_HOLIDAYS)return validCustom(c.custom[id-CUSTOM_START]);
  if(id<0||id>=H_COUNT)return false;
  if(!c.includeObservances && culturalEvent(id))return false;
  return ((HOLIDAYS[id].regions&(1<<c.region))!=0) || (!autoMode && c.showWorldwide);
}

CalendarDate nextEventDate(int id,CalendarDate today,const Settings &c){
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
CalendarDate localDate(time_t utc,const Settings &c){
  struct tm t;dateTimeLocal(utc,c,t);
  return {t.tm_year+1900,t.tm_mon+1,t.tm_mday};
}

void savePrefs(){
  Settings c=snapshot();
  prefs.putString("ssid",c.ssid);prefs.putString("pass",c.password);
  prefs.putBool("loc",c.locationSet);prefs.putFloat("lat",c.lat);prefs.putFloat("lon",c.lon);
  prefs.putString("site",c.site);prefs.putString("tz",c.timezone);prefs.putString("abbr",c.tzAbbr);
  prefs.putInt("offset",c.utcOffset);prefs.putInt("region",c.region);prefs.putInt("holiday",c.holiday);
  prefs.putBool("automatic",c.autoHoliday);prefs.putInt("view",c.view);prefs.putInt("period",c.rotateSeconds);
  prefs.putBool("24h",c.clock24);prefs.putBool("seconds",c.showSeconds);prefs.putInt("date",c.dateFormat);
  prefs.putInt("tzmode",c.tzMode);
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
  cfg.utcOffset=prefs.getInt("offset",0);cfg.region=clampI(prefs.getInt("region",REG_US),0,5);
  cfg.holiday=clampI(prefs.getInt("holiday",H_CHRISTMAS),0,TOTAL_HOLIDAYS-1);
  cfg.autoHoliday=prefs.getBool("automatic",true);cfg.view=clampI(prefs.getInt("view",0),0,4);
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
  if(WiFi.softAP("SeasonClock-Setup","Season2027!")){
    apActive=true;apStart=millis();Serial.println("[Setup] SeasonClock-Setup / http://192.168.4.1/");
  }
}
void connectHome(){Settings c=snapshot();if(!c.ssid.length())return;
  WiFi.mode(WIFI_AP_STA);WiFi.begin(c.ssid.c_str(),c.password.c_str());}
bool fetchTimezone(){
  Settings c=snapshot();if(WiFi.status()!=WL_CONNECTED||!c.locationSet)return false;
  String url="https://api.open-meteo.com/v1/forecast?latitude="+String(c.lat,5)+
    "&longitude="+String(c.lon,5)+"&current=temperature_2m&timezone=auto&forecast_days=1";
  WiFiClientSecure ssl;ssl.setInsecure();ssl.setTimeout(10);
  HTTPClient http;http.setTimeout(11000);
  if(!http.begin(ssl,url))return false;
  http.addHeader("User-Agent","SeasonClock/0.4.0 (https://github.com/Tikishark777/SeasonClock)");
  http.addHeader("Accept-Encoding","identity");
  int code=http.GET();bool ok=false;
  if(code==HTTP_CODE_OK){JsonDocument d;
    // A compact reply; parsing the complete body avoids incomplete stream reads.
    String body=http.getString();
    DeserializationError err=deserializeJson(d,body);
    if(!err){String zone=d["timezone"]|"";String abbr=d["timezone_abbreviation"]|"UTC";
      if(zone.length()){
        xSemaphoreTake(guard,portMAX_DELAY);cfg.timezone=zone;cfg.tzAbbr=abbr;
        cfg.utcOffset=d["utc_offset_seconds"]|0;xSemaphoreGive(guard);ok=true;
        refreshClock=true;refreshHoliday=true;
      }
    }
  }
  http.end();if(ok)savePrefs();
  Serial.printf("[Timezone] %s (%d)\n",ok?"updated":"unavailable",code);return ok;
}
void timezoneWorker(void*){
  uint32_t lastAttempt=0;
  for(;;){
    uint32_t now=millis();
    if(time(nullptr)>1700000000 && WiFi.status()==WL_CONNECTED && snapshot().locationSet && snapshot().tzMode==0 &&
       (needTimezone||!lastTZ||now-lastTZ>=TZ_PERIOD) &&
       (!lastAttempt||now-lastAttempt>=60000UL)){
      lastAttempt=now;
      // Keep retrying every 60 seconds after failures, not every six hours.
      if(fetchTimezone()){needTimezone=false;lastTZ=millis();}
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
// The physical display is circular. At the top and bottom a 190px-wide
// line can be INSIDE the square framebuffer but OUTSIDE the visible dial.
// Measure both top and bottom of each line and keep padding inside the ring.
int safeTextWidth(int y,int sz){
  const int radius=102;
  const int top=y-3,bottom=y+8*sz+3;
  const int distance=max(abs(top-120),abs(bottom-120));
  if(distance>=radius)return 0;
  return max(0,(int)(2.0f*sqrtf((float)(radius*radius-distance*distance)))-10);
}
int textCapacity(int y,int sz,int width=190){
  return max(0,min(width,safeTextWidth(y,sz))/(6*sz));
}
void center(Adafruit_GFX &t,String text,int y,int sz,uint16_t color,int maxWidth=190){
  int cap=textCapacity(y,sz,maxWidth);
  if(cap<=0)return;
  text=shorten(text,cap);
  t.setTextSize(sz);t.setTextColor(color);t.setCursor((240-(int)text.length()*6*sz)/2,y);t.print(text);
}
// Large-font, word-wrapped messages that never extend beyond the dial.
int wrapped(Adafruit_GFX &t,String message,int y,int sz,int lineHeight,int lines,uint16_t color){
  message.trim();int drawn=0;
  for(int i=0;i<lines && message.length();i++){
    int currentY=y+i*lineHeight;
    int cap=textCapacity(currentY,sz,196);
    if(cap<2)break;
    int n=min((int)message.length(),cap);
    if(n<(int)message.length()){
      int space=message.lastIndexOf(' ',n);
      if(space>0)n=space;
    }
    if(n<=0)break;
    String part=message.substring(0,n);part.trim();
    center(t,part,currentY,sz,color,196);
    message.remove(0,n);message.trim();drawn++;
  }
  return drawn;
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
void sceneArtwork(Adafruit_GFX &screen,int id,const Settings &cfg,uint32_t beat,uint8_t stage){
  ArtCanvas t(screen);const uint16_t cream=0xFF9B;
  const bool au=cfg.region==REG_AU;
  switch(id){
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
  t.drawCircle(120,120,114,outer);t.drawCircle(120,120,109,inner);
}
String formatDay(CalendarDate d){
  char out[24];snprintf(out,sizeof(out),"%02d/%02d/%04d",d.month,d.day,d.year);return String(out);
}
void drawClock(Adafruit_GFX &clockTft,const Settings &c,int holidayTheme,
               time_t now,bool showIp,const String &ip){
  uint16_t accent=primaryColor(holidayTheme),second=secondaryColor(holidayTheme);
  clockTft.fillScreen(BLACK);ring(clockTft,accent,second);
  if(now<1700000000){center(clockTft,"SYNCING TIME",102,2,WHITE);return;}
  struct tm t;dateTimeLocal(now,c,t);
  int h=t.tm_hour;bool pm=h>=12;if(!c.clock24){h%=12;if(h==0)h=12;}
  char buf[48];snprintf(buf,sizeof(buf),c.clock24?"%02d:%02d":"%d:%02d",h,t.tm_min);
  center(clockTft,String(buf),81,4,WHITE,200);
  if(c.showSeconds){snprintf(buf,sizeof(buf),":%02d",t.tm_sec);center(clockTft,String(buf),124,2,accent);}
  String zone=effectiveZoneLabel(now,c);
  if(zone.length()>9){int off=c.utcOffset/3600;zone=String("UTC")+(off>=0?String("+"):String(""))+String(off);}
  String sub=(c.clock24?String(""):(pm?String("PM "):String("AM ")))+zone;
  center(clockTft,sub,143,sub.length()>13?1:2,accent,180);
  static const char* week[]={"SUN","MON","TUE","WED","THU","FRI","SAT"};
  center(clockTft,String(week[t.tm_wday]),171,2,second);
  if(c.dateFormat==0)snprintf(buf,sizeof(buf),"%02d/%02d/%04d",t.tm_mon+1,t.tm_mday,t.tm_year+1900);
  else if(c.dateFormat==1)snprintf(buf,sizeof(buf),"%02d/%02d/%04d",t.tm_mday,t.tm_mon+1,t.tm_year+1900);
  else snprintf(buf,sizeof(buf),"%04d-%02d-%02d",t.tm_year+1900,t.tm_mon+1,t.tm_mday);
  // Show the IP IN PLACE OF the date during setup, not below the visible dial.
  if(showIp)center(clockTft,ip,195,1,DIM,154);
  else center(clockTft,String(buf),195,1,second);
}
void renderClock(const Settings &c,int holidayTheme){
  const time_t now=time(nullptr);
  const bool showIp=WiFi.status()==WL_CONNECTED&&(millis()<30000UL||!c.locationSet);
  const String ip=showIp?WiFi.localIP().toString():String();
  present(clockTft,[&](Adafruit_GFX &t){drawClock(t,c,holidayTheme,now,showIp,ip);});
}
void rightFrame(Adafruit_GFX &t,uint16_t main,uint16_t alt){
  t.fillScreen(BLACK);ring(t,main,alt);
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
    case H_STSTEPHEN:return "ST STEPHEN'S";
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
    default:return holidayName(id,c);
  }
}
// The circular display can only hold a short, prominent message. Detailed facts
// live on the phone dashboard rather than in 1-pixel-tiny on-device pages.
void viewHoliday(Adafruit_GFX &holidayTft,const Settings &c,const HolidayPick &pick,int view,uint32_t beat,
                 CalendarDate today){
  const int id=pick.id;
  const uint8_t stage=c.testStage>=0?(uint8_t)clampI(c.testStage,0,4):sceneStage(pick.days);
  const uint8_t eventTheme=holidayTheme(id);
  const bool seasonal=c.seasonalScenes && c.autoHoliday && pick.days>30;
  const uint8_t visualTheme=seasonal?seasonTheme(today,c.region):eventTheme;
  const uint16_t main=primaryColor(visualTheme),alt=secondaryColor(visualTheme);
  rightFrame(holidayTft,main,alt);
  // A larger title and strong contrast; the scene is the visual focus.
  String title=seasonal?(visualTheme==9?"SPRING":visualTheme==10?"SUMMER":visualTheme==11?"AUTUMN":"WINTER"):
    displayName(id,c);
  const int titleSize=(int)title.length()<=textCapacity(44,2,170)?2:1;
  center(holidayTft,title,44,titleSize,main,170);
  if(seasonal) festiveArt(holidayTft,visualTheme,c.motionEnabled?beat:0,0);
  else sceneArtwork(holidayTft,id,c,c.motionEnabled?beat:0,stage);
  if(view==1){ // Large countdown
    if(pick.days==0){center(holidayTft,"TODAY!",158,3,WHITE,174);}
    else{center(holidayTft,String(pick.days),151,4,WHITE,175);
         center(holidayTft,pick.days==1?"DAY":"DAYS",190,2,main,142);}
  }else if(view==2 || pick.days==0){ // Celebration / greeting
    if(pick.days==0){
      String shortGreeting=(id==H_CHRISTMAS?"MERRY CHRISTMAS":id==H_HALLOWEEN?"HAPPY HALLOWEEN":
        id==H_EASTER?"HAPPY EASTER":id==H_NEWYEAR?"HAPPY NEW YEAR":
        remembranceDay(id)?"WE REMEMBER":id==H_GOODFRIDAY?"GOOD FRIDAY":"CELEBRATE TODAY");
      wrapped(holidayTft,shortGreeting,156,2,20,2,WHITE);
    }else{
      center(holidayTft,"COMING SOON",165,2,WHITE,156);
      center(holidayTft,String(pick.days)+" DAYS",186,2,main,140);
    }
  }else{ // Living scene - keep a small, readable countdown under the art.
    if(seasonal){
      center(holidayTft,"NEXT: "+displayName(id,c),156,1,WHITE,150);
      center(holidayTft,String(pick.days)+" DAYS",180,2,main,155);
    }else{
      center(holidayTft,pick.days==1?"TOMORROW":String(pick.days)+" DAYS",171,2,WHITE,170);
    }
  }
}

void viewUpcoming(Adafruit_GFX &holidayTft,const Settings &c,CalendarDate today){
  rightFrame(holidayTft,0x6EFB,0x28C8);
  center(holidayTft,"UP NEXT",37,2,0x6EFB);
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
    // Two generous rows, not three cramped rows near the circular edge.
    const int y=78+row*64;
    String label=displayName(best,c);
    int sz=(int)label.length()<=textCapacity(y,2,190)?2:1;
    center(holidayTft,label,y,sz,row==0?WHITE:0xBDB7,190);
    String when=days==0?"TODAY":dateShort(dt)+" "+String(days)+"D";
    int whenSize=(int)when.length()<=textCapacity(y+23,2,184)?2:1;
    center(holidayTft,when,y+23,whenSize,row==0?GOLD:0x6EFB,184);
  }
}
void renderRight(const Settings &c,CalendarDate today){
  int mode=c.view;
  if(mode==4)mode=(millis()/((uint32_t)c.rotateSeconds*1000UL))%4;
  if(mode==3){present(holidayTft,[&](Adafruit_GFX &t){viewUpcoming(t,c,today);});return;}
  HolidayPick pick=nextHoliday(today,c,c.autoHoliday?0:1);
  if(pick.id<0){
    present(holidayTft,[](Adafruit_GFX &t){rightFrame(t,0x6EFB,0x2452);center(t,"ADD A HOLIDAY",103,2,WHITE);});
    return;
  }
  const uint32_t beat=millis()/650UL;
  present(holidayTft,[&](Adafruit_GFX &t){viewHoliday(t,c,pick,mode,beat,today);});
}
void jsonReply(JsonDocument &d,int code=200){String out;serializeJson(d,out);server.send(code,"application/json",out);}
void bad(const String &s){JsonDocument d;d["error"]=s;jsonReply(d,400);}
void getConfig(){
  Settings c=snapshot();JsonDocument d;
  d["wifi"]=WiFi.status()==WL_CONNECTED?"connected":"not connected";
  d["homeIp"]=WiFi.status()==WL_CONNECTED?WiFi.localIP().toString():"";
  d["setupActive"]=apActive;d["site"]=c.site;d["lat"]=c.lat;d["lon"]=c.lon;
  d["locationSet"]=c.locationSet;d["timezone"]=c.timezone;
  d["tzAbbr"]=effectiveZoneLabel(time(nullptr),c);d["tzMode"]=c.tzMode;
  d["autoZoneReady"]=c.timezone.length()>0&&c.timezone!="UTC";
  d["clock24"]=c.clock24;d["seconds"]=c.showSeconds;d["dateFormat"]=c.dateFormat;
  d["region"]=c.region;d["holiday"]=c.holiday;d["autoHoliday"]=c.autoHoliday;
  d["showWorldwide"]=c.showWorldwide;d["seasonalScenes"]=c.seasonalScenes;
  d["motionEnabled"]=c.motionEnabled;d["includeObservances"]=c.includeObservances;
  d["view"]=c.view;d["rotateSeconds"]=c.rotateSeconds;d["testStage"]=c.testStage;
  JsonArray list=d["holidays"].to<JsonArray>();
  for(int i=0;i<TOTAL_HOLIDAYS;i++){
    JsonObject h=list.add<JsonObject>();h["id"]=i;h["name"]=holidayName(i,c);
    h["available"]=eventAvailable(i,c,false);h["regions"]=i<H_COUNT?HOLIDAYS[i].regions:ALL_REGIONS;
    h["cultural"]=i<H_COUNT?culturalEvent(i):false;h["custom"]=i>=CUSTOM_START;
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
  if(region<0||region>5||id<0||id>=TOTAL_HOLIDAYS||view<0||view>4||period<10||period>60||date<0||date>2||tzMode<0||tzMode>=ZONE_COUNT){bad("Invalid screen preference");return;}
  Settings c=snapshot();
  c.region=region;c.holiday=id;c.autoHoliday=server.arg("autoHoliday")=="1";
  c.showWorldwide=server.arg("showWorldwide")=="1";
  c.seasonalScenes=server.arg("seasonalScenes")=="1";
  c.motionEnabled=server.arg("motionEnabled")=="1";
  c.includeObservances=server.arg("includeObservances")=="1";
  c.testStage=server.hasArg("testStage")?clampI(server.arg("testStage").toInt(),-1,4):-1;
  c.view=view;c.rotateSeconds=period;c.dateFormat=date;c.tzMode=tzMode;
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
  cfg.tzMode=c.tzMode;
  cfg.clock24=c.clock24;cfg.showSeconds=c.showSeconds;
  for(int i=0;i<3;i++)cfg.custom[i]=c.custom[i];
  xSemaphoreGive(guard);
  configureTimezone(c.tzMode);
  if(c.tzMode==0){needTimezone=true;lastTZ=0;}
  savePrefs();refreshClock=true;refreshHoliday=true;
  JsonDocument d;d["message"]="Season Clock settings saved. No restart needed.";jsonReply(d);
}
void initWeb(){
  server.on("/",HTTP_GET,[](){server.send_P(200,"text/html",SEASON_UI);});
  server.on("/setup",HTTP_GET,[](){server.sendHeader("Location","/",true);server.send(302,"text/plain","");});
  server.on("/api/config",HTTP_GET,getConfig);
  server.on("/api/scan",HTTP_GET,[](){
    int n=WiFi.scanNetworks(false,true);JsonDocument d;JsonArray a=d["networks"].to<JsonArray>();
    if(n>=0){for(int i=0;i<n&&i<30;i++){
      JsonObject o=a.add<JsonObject>();o["ssid"]=WiFi.SSID(i);o["rssi"]=WiFi.RSSI(i);
    }}WiFi.scanDelete();jsonReply(d);
  });
  server.on("/api/wifi",HTTP_POST,saveWifi);
  server.on("/api/location",HTTP_POST,saveLocation);
  server.on("/api/display",HTTP_POST,saveDisplay);
  server.onNotFound([](){server.send(404,"text/plain","Page not found");});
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
  center(clockTft,"SEASON",91,2,GOLD);center(clockTft,"CLOCK",115,2,WHITE);center(holidayTft,"SEASON",91,2,GOLD);center(holidayTft,"SCENES",115,2,WHITE);
  startAP();connectHome();initWeb();
  configTime(0,0,"pool.ntp.org","time.google.com");
  configureTimezone(cfg.tzMode);
  xTaskCreatePinnedToCore(timezoneWorker,"timezone",10240,nullptr,1,nullptr,0);
}
void loop(){
  server.handleClient();
  const uint32_t now=millis();
  static uint32_t prevClockPoll=0,prevRight=0,prevWifi=0,reconnectAt=0;
  static int64_t lastMinute=-1;static bool ipShown=false;
  static int previousMode=-1,previousId=-1;static int32_t previousDate=-1;
  Settings c=snapshot();time_t utc=time(nullptr);
  CalendarDate today=utc>1700000000?localDate(utc,c):CalendarDate{2026,1,1};
  HolidayPick chosen=nextHoliday(today,c,c.autoHoliday?0:1);
  int theme=chosen.id>=0?holidayTheme(chosen.id):4;
  if(now-prevClockPoll>=1000){
    prevClockPoll=now;
    int64_t minute=utc>1700000000?(int64_t)utc/60:-1;
    bool showIp=WiFi.status()==WL_CONNECTED&&(now<30000UL||!c.locationSet);
    if(c.showSeconds||minute!=lastMinute||showIp!=ipShown||refreshClock){
      lastMinute=minute;ipShown=showIp;refreshClock=false;
      renderClock(c,theme);
    }
  }
  int mode=c.view==4?(int)((now/((uint32_t)c.rotateSeconds*1000UL))%4):c.view;
  int32_t dnum=daysFromCivil(today.year,today.month,today.day);
  // Animation frames run about once per 650ms.
  uint32_t minimum=((mode==0||mode==1||mode==2) && c.motionEnabled)?650UL:30000UL;
  if(refreshHoliday||mode!=previousMode||chosen.id!=previousId||dnum!=previousDate||now-prevRight>=minimum){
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
