#pragma once
#include <Adafruit_GFX.h>

// Flicker-free drawing without PSRAM. A whole 240x240 frame needs 115 KB in one
// block, which a plain ESP32 running Wi-Fi often cannot provide. Instead the
// frame is drawn once per horizontal strip into one small buffer (19 KB), and
// each finished strip is sent to the panel. The panel never shows a blank frame.
// Draw code keeps using normal screen coordinates; other rows are clipped.
class BandCanvas : public Adafruit_GFX {
public:
  static constexpr int16_t SIZE=240, ROWS=40;
  BandCanvas():Adafruit_GFX(SIZE,SIZE){}
  void startBand(int16_t top){startBand(top,buffer_,ROWS);}
  // Draw a strip into another buffer (used when the picture is being tilted).
  void startBand(int16_t top,uint16_t *target,int16_t rows){
    top_=top;rows_=rows;target_=target;memset(target_,0,(size_t)rows*SIZE*2);
  }
  uint16_t *pixels(){return buffer_;}
  void drawPixel(int16_t x,int16_t y,uint16_t color) override {
    if(x<0||x>=SIZE||y<top_||y>=top_+rows_)return;
    target_[(y-top_)*SIZE+x]=color;
  }
  void fillRect(int16_t x,int16_t y,int16_t w,int16_t h,uint16_t color) override {
    const int x0=max((int)x,0),x1=min((int)x+w,(int)SIZE);
    const int y0=max((int)y,(int)top_),y1=min((int)y+h,top_+rows_);
    for(int row=y0;row<y1;row++)
      for(int col=x0;col<x1;col++)target_[(row-top_)*SIZE+col]=color;
  }
  void drawFastHLine(int16_t x,int16_t y,int16_t w,uint16_t color) override {fillRect(x,y,w,1,color);}
  void drawFastVLine(int16_t x,int16_t y,int16_t h,uint16_t color) override {fillRect(x,y,1,h,color);}
private:
  int16_t top_=0,rows_=ROWS;
  uint16_t *target_=nullptr;
  uint16_t buffer_[SIZE*ROWS];
};
