/* previa.c — vinheta da abertura com a logo 3D, no PC (sem console). Gera q/NNN.ppm.
 *   K=~/PROJETOS/PORT\ RETROGAMES/PS2/ps2-port-kit; mkdir -p /tmp/previa/q && cd /tmp/previa &&
 *   gcc -O2 -I"$K/include" "$K/ferramentas/logo3d/previa.c" "$K/src/logo3d.c" -lm -o previa && ./previa
 * Depois, para um GIF: python3 -c "from PIL import Image; ..." ou ffmpeg -i q/%03d.ppm vinheta.gif */
#include "kit/logo3d.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#define W 320
#define H 224
static uint32_t px[W*H];
static void add_px(int x,int y,unsigned r,unsigned g,unsigned b){ if((unsigned)x>=W||(unsigned)y>=H)return; uint32_t p=px[y*W+x];
 uint32_t nr=((p>>16)&255)+r,ng=((p>>8)&255)+g,nb=(p&255)+b; px[y*W+x]=(nr>255?255:nr)<<16|(ng>255?255:ng)<<8|(nb>255?255:nb);}
static void glow_dot(int x,int y,unsigned r,unsigned g,unsigned b){add_px(x,y,r,g,b);add_px(x+1,y,r/3,g/3,b/3);add_px(x-1,y,r/3,g/3,b/3);add_px(x,y+1,r/3,g/3,b/3);add_px(x,y-1,r/3,g/3,b/3);}
#define PARTICLES 160
static float pa_[PARTICLES], pr_[PARTICLES]; static unsigned seed=0x1234567u;
static float rnd(void){seed=seed*1103515245u+12345u;return (float)((seed>>8)&0xFFFF)/65535.0f;}
static void sweep(int y0,int y1,int at){for(int y=y0;y<y1;y++)for(int x=at-15;x<at+15;x++){if((unsigned)x>=W||(unsigned)y>=H)continue;if(!(px[y*W+x]&0xFFFFFF))continue;int k=15-(x>at?x-at:at-x);add_px(x,y,k*10,k*10,k*8);}}
int main(void){
  enum{A_START=20,LOCK=110,A_FADE=300,B_START=330};
  for(int i=0;i<PARTICLES;i++)pa_[i]=rnd()*6.2831853f,pr_[i]=130+rnd()*130;
  double tempo=0; int nlogo=0;
  for(int f=0;f<B_START;f++){
    memset(px,0,sizeof px); float t=(float)(f-A_START);
    if(f>=A_START){
      for(int i=0;i<PARTICLES;i++){
        if(f<LOCK){float k=1.0f-(float)(f-A_START)/(LOCK-A_START);float r=pr_[i]*k*k,a=pa_[i]+t*0.04f+(1-k)*3.0f;glow_dot(W/2+(int)(r*cosf(a)),80+(int)(r*sinf(a)*0.75f),160,120,50);}
        else if(f<LOCK+40){float e=(float)(f-LOCK)*3.0f*(0.5f+pr_[i]/260.0f);int fade=200-(f-LOCK)*5;if(fade>0)glow_dot(W/2+(int)(e*cosf(pa_[i])),80+(int)(e*sinf(pa_[i])*0.75f),(unsigned)fade,(unsigned)fade*3/4,(unsigned)fade/3);}
      }
      if(f>=LOCK-30){int grow=f<LOCK?(f-(LOCK-30))*256/30:256; float ay,ax; kit_logo3d_animacao(f-(LOCK-30),&ay,&ax);
        float larg=240.0f*(0.4f+0.6f*grow/256.0f);
        struct timespec a,b; clock_gettime(CLOCK_MONOTONIC,&a);
        kit_logo3d_desenha(px,W,H,W/2,80,larg,larg*KIT_LOGO3D_PROPORCAO*0.95f,ay,ax,f<LOCK?grow/2+64:256);
        clock_gettime(CLOCK_MONOTONIC,&b); tempo+=(b.tv_sec-a.tv_sec)*1e3+(b.tv_nsec-a.tv_nsec)/1e6; nlogo++;}
      if(f>=LOCK&&f<LOCK+12){int k=(LOCK+12-f)*20;for(int i=0;i<W*H;i++){uint32_t p=px[i];unsigned r=((p>>16)&255)+k,g=((p>>8)&255)+k,b=(p&255)+k;px[i]=(r>255?255:r)<<16|(g>255?255:g)<<8|(b>255?255:b);}}
      if(f>=LOCK+70&&f<LOCK+160) sweep(36,126,20+(f-(LOCK+70))*3);
    }
    char nome[64]; sprintf(nome,"q/%03d.ppm",f); FILE*o=fopen(nome,"wb"); fprintf(o,"P6 %d %d 255\n",W,H);
    for(int i=0;i<W*H;i++){unsigned char c[3]={px[i]>>16,px[i]>>8,px[i]};fwrite(c,1,3,o);} fclose(o);
  }
  printf("logo: %.3f ms/quadro (PC, %d quadros)\n",tempo/nlogo,nlogo);
}
