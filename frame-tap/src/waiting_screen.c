#include "waiting_screen.h"
#include "font.h"
#include "font_smooth.h"
#include "ui_language.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

enum { BG=0x10151D, PANEL=0x19222E, WHITE=0xF0F4FA, SOFT=0xBAC6D5, MUTED=0x8594A8,
       GREEN=0x64DC9B, YELLOW=0xFFD078, RED=0xFF8585, BLUE=0x7EBBFF };
static void rect(uint8_t *p, int W, int H, unsigned stride, int x, int y, int w, int h, uint32_t color)
{
    for (int j=y; j<y+h && j<H; j++) {
        if (j<0) continue;
        uint32_t *row=(uint32_t *)(p+(size_t)j*stride);
        for (int i=x; i<x+w && i<W; i++) if(i>=0) row[i]=color;
    }
}
static uint32_t cp(const char **p)
{
    const unsigned char *s=(const unsigned char *)*p; uint32_t c=*s++;
    if(c>=0xE0){c=(c&15)<<12|(s[0]&63)<<6|(s[1]&63);s+=2;}
    else if(c>=0xC0){c=(c&31)<<6|(s[0]&63);s++;}
    *p=(const char *)s;return c;
}
static void text(uint8_t *p,int W,int H,unsigned stride,int x,int y,const char *s,uint32_t color,double scale)
{
    while(*s){
        int gw,gh;
        const unsigned char *g=smooth_glyph(cp(&s),(int)(scale*2+0.5),&gw,&gh);
        for(int row=0;row<gh;row++)for(int col=0;col<gw;col++) {
            unsigned alpha=g[row*gw+col];
            if(!alpha)continue;
            int px=x+col,py=y+row;
            if(px<0 || px>=W || py<0 || py>=H)continue;
                uint32_t *dst=(uint32_t *)(p+(size_t)py*stride)+px;
                uint32_t blended=0;
                for(int shift=0;shift<24;shift+=8)
                    blended|=((((color>>shift)&255)*alpha+((*dst>>shift)&255)*(255-alpha)+127)/255)<<shift;
                *dst=blended;
        }
        x+=gw;
    }
}
static void draw_base(uint8_t *p,int W,int H,unsigned stride,const char *decoder,const char *audio,
                         int gpu,int nv12,int game_missing,double refresh_hz,int edid_available,
                         hdmi_warning warning,const char *version)
{
    double sc=W>=1920 && H>=1080 ? 1.5 : 1.0;
    int no_edid=edid_available==0;
    int extra=no_edid?38:0;
    int width=1120*sc, height=(316+extra)*sc;
    int left=(W-width)/2, top=(H-height)/2;
    if (left < 16) left = 16;
    if (top < 8) top = 8;
    int panel_w=W-left*2;
    if(panel_w>width)panel_w=width;
    rect(p,W,H,stride,0,0,W,H,BG);
    int hardware=decoder && !strcmp(decoder,"v4l2");
    int software=decoder && !strcmp(decoder,"ffmpeg");
    int off=!decoder || !strcmp(decoder,"none") || !strcmp(decoder,"null");
    uint32_t video_color=hardware?GREEN:software?YELLOW:off?MUTED:RED;
    int audio_off=!audio || !strcmp(audio,"off");
    uint32_t audio_color=audio_off?MUTED:(!hdmi_audio_output_available() || warning==HDMI_WARNING_OUTPUT)?RED:
                          warning==HDMI_WARNING_NONE?GREEN:YELLOW;
    {
        int ru = ui_is_russian();
        int y=top, x=left+24*sc;
        rect(p,W,H,stride,x,y+130*sc,panel_w-24*sc,(96+extra)*sc,PANEL);
        rect(p,W,H,stride,x,y+130*sc,4*sc,(96+extra)*sc,BLUE);
        const char *title=game_missing==2?(ru?"Frame Tap подключён":"Frame Tap connected"):
                          game_missing==3?(ru?"Frame Tap: ожидание изображения":"Frame Tap: waiting for video"):
                          ru?(game_missing?"Ожидание игры":"Док готов. Подключите Switch"):
                             (game_missing?"Waiting for your game":"Dock ready. Connect your Switch");
        text(p,W,H,stride,x,y,title,WHITE,2*sc);
        const char *video=ru?(hardware?(nv12?"Аппаратное декодирование + NV12":"Аппаратное декодирование"):software?"Программное декодирование":off?"Изображение: декодирование отключено":"Изображение: неизвестный декодер"):
                             (hardware?(nv12?"Hardware video decoding + NV12":"Hardware video decoding"):software?"Software video decoding":off?"Video: decoding disabled":"Video: unknown decoder");
        text(p,W,H,stride,x+24*sc,y+144*sc,video,video_color,sc);
        const char *sound=audio_off?(ru?"Звук: отключён":"Audio: disabled"):
            (!hdmi_audio_output_available() && !hdmi_audio_enabled())?(ru?"Звук: аудиовыход недоступен":"Audio: output unavailable"):
            warning==HDMI_WARNING_NONE?(ru?(hdmi_audio_enabled()?"Звук по HDMI | динамики / наушники":"Звук: выбран отдельный аудиовыход"):
                                          (hdmi_audio_enabled()?"HDMI audio supported | speakers / headphones":"Audio: custom output selected")):
            hdmi_audio_message(warning,ru);
        text(p,W,H,stride,x+24*sc,y+182*sc,sound,audio_color,sc);
        if(no_edid)text(p,W,H,stride,x+24*sc,y+220*sc,
            ru?"EDID недоступен":"EDID unavailable",RED,sc);
        const char *instruction=game_missing>=2?(ru?"Закройте системное окно или вернитесь в HOME / игру.":
                                                     "Close the system applet or return to HOME / your game."):
                                game_missing?(ru?"Вернитесь в игру. Экран погас? Нажмите питание дважды.":
                                                  "Return to your game. Screen off? Press Power twice."):
                                             (ru?"Подключите USB | SysDVR или Frame Tap в режиме USB":
                                                  "Connect USB | SysDVR or Frame Tap in USB mode");
        text(p,W,H,stride,x,y+72*sc,instruction,SOFT,sc);
    }
    char footer[256];
    snprintf(footer,sizeof footer,"Audio device: %s",audio?audio:"off");
    text(p,W,H,stride,left+24*sc,top+(252+extra)*sc,footer,MUTED,sc);
    if(refresh_hz>0)
        snprintf(footer,sizeof footer,ui_is_russian()?"Экран: %dx%d @ %.2f Гц":"Display: %dx%d @ %.2f Hz",W,H,refresh_hz);
    else
        snprintf(footer,sizeof footer,ui_is_russian()?"Экран: %dx%d @ -- Гц":"Display: %dx%d @ -- Hz",W,H);
    text(p,W,H,stride,left+24*sc,top+(284+extra)*sc,footer,MUTED,sc);
    snprintf(footer,sizeof footer,ui_is_russian()?"Версия: %s":"Version: %s",version);
    const char *cursor=footer;int version_w=0,version_h=0;
    while(*cursor){int gw,gh;smooth_glyph(cp(&cursor),(int)(sc*2+0.5),&gw,&gh);version_w+=gw;version_h=gh;}
    text(p,W,H,stride,W-24*sc-version_w,H-24*sc-version_h,footer,MUTED,sc);
}

void waiting_screen_draw(uint8_t *p,int W,int H,unsigned stride,const char *decoder,const char *audio,
                         int gpu,int nv12,int game_missing,double refresh_hz,int edid_available,
                         hdmi_warning warning,const char *version)
{
    draw_base(p,W,H,stride,decoder,audio,gpu,nv12,game_missing,refresh_hz,edid_available,warning,version);
}
