// Porag Car Race 1.3.0 - funny 3D car racing game in C++ (SDL2 + OpenGL)
// Premium-look upgrade: detailed lofted sports cars, procedural textures,
// sky/fog/sun, smoke + skid marks, modern HUD. Runs on weak PCs / iGPU.
#include <SDL2/SDL.h>
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <unistd.h>
#include <limits.h>
#include <ctime>
#include <sys/stat.h>

static const float PI=3.14159265f;
static float clampf(float v,float a,float b){return v<a?a:(v>b?b:v);}
static float lerpf(float a,float b,float t){return a+(b-a)*t;}
static float angDiff(float a,float b){float d=a-b;while(d>PI)d-=2*PI;while(d<-PI)d+=2*PI;return d;}
static float frand(){return rand()/(float)RAND_MAX;}
struct Col{float r,g,b;};
static Col mixc(Col a,Col b,float t){return {lerpf(a.r,b.r,t),lerpf(a.g,b.g,t),lerpf(a.b,b.b,t)};}
static Col scalec(Col c,float s){return {clampf(c.r*s,0,1),clampf(c.g*s,0,1),clampf(c.b*s,0,1)};}

// ---------------- audio ----------------
struct Wav{std::vector<short> s;};
static std::map<std::string,Wav> g_wavs;
struct Voice{const Wav* w=nullptr;size_t pos=0;float gain=1;};
static Voice g_voices[10];
static SDL_AudioDeviceID g_audio=0;
static float g_engineFreq=0,g_engineGain=0,g_enginePhase=0;
static void audioCb(void*,Uint8* stream,int len){
  short* out=(short*)stream;int n=len/2;
  for(int i=0;i<n;i++){
    float mix=0;
    for(auto&v:g_voices) if(v.w&&v.pos<v.w->s.size()) mix+=v.w->s[v.pos++]/32768.0f*v.gain;
    if(g_engineGain>0.001f&&g_engineFreq>1){
      g_enginePhase+=g_engineFreq/22050.0f; if(g_enginePhase>1)g_enginePhase-=1;
      float saw=g_enginePhase*2-1;
      mix+=saw*0.35f*g_engineGain+sinf(g_enginePhase*2*PI)*0.25f*g_engineGain;
    }
    out[i]=(short)(clampf(mix,-1,1)*28000);
  }
}
static bool loadWav(const std::string& path,Wav& w){
  SDL_AudioSpec spec;Uint8* buf=nullptr;Uint32 blen=0;
  if(!SDL_LoadWAV(path.c_str(),&spec,&buf,&blen))return false;
  SDL_AudioCVT cvt;
  if(SDL_BuildAudioCVT(&cvt,spec.format,spec.channels,spec.freq,AUDIO_S16SYS,1,22050)<0){SDL_FreeWAV(buf);return false;}
  cvt.len=blen;cvt.buf=(Uint8*)malloc((size_t)blen*cvt.len_mult);
  memcpy(cvt.buf,buf,blen);SDL_FreeWAV(buf);
  if(SDL_ConvertAudio(&cvt)<0){free(cvt.buf);return false;}
  w.s.assign((short*)cvt.buf,(short*)(cvt.buf+cvt.len_cvt));free(cvt.buf);return true;
}
static std::string assetDir(){
  const char* env=getenv("PORAG_CAR_RACE_ASSETS"); if(env)return env;
  char exe[PATH_MAX];ssize_t n=readlink("/proc/self/exe",exe,sizeof(exe)-1);
  std::vector<std::string> cand={"/usr/share/porag-car-race/audio","assets/audio","../assets/audio"};
  if(n>0){exe[n]=0;std::string p(exe);auto sl=p.rfind('/');
    if(sl!=std::string::npos){std::string d=p.substr(0,sl);
      cand.insert(cand.begin(),d+"/../share/porag-car-race/audio");
      cand.insert(cand.begin(),d+"/assets/audio");}}
  for(auto&c:cand){std::string t=c+"/start.wav";if(access(t.c_str(),R_OK)==0)return c;}
  return cand[0];
}
static void initAudio(){
  SDL_AudioSpec want{};want.freq=22050;want.format=AUDIO_S16SYS;want.channels=1;want.samples=1024;want.callback=audioCb;
  g_audio=SDL_OpenAudioDevice(nullptr,0,&want,nullptr,0);
  if(g_audio)SDL_PauseAudioDevice(g_audio,0);
  std::string d=assetDir();
  for(const char* name:{"start","overtake","crash","nitro","finallap","win","lose","banana","chicken","horn","skid","crowd","beep","go","lap"}){
    Wav w;if(loadWav(d+"/"+name+".wav",w))g_wavs[name]=std::move(w);
  }
}
static void playSnd(const char* name,float gain=1.0f){
  auto it=g_wavs.find(name);if(it==g_wavs.end()||!g_audio)return;
  SDL_LockAudioDevice(g_audio);
  for(auto&v:g_voices)if(!v.w||v.pos>=v.w->s.size()){v.w=&it->second;v.pos=0;v.gain=gain;break;}
  SDL_UnlockAudioDevice(g_audio);
}

// ---------------- font (embedded DejaVu Sans Bold atlas) ----------------
#include "font_atlas.h"
static GLuint g_fontTex=0;
static const int FONT_ATLAS_W=1024,FONT_ATLAS_H=512;
static int g_glyphX[95],g_glyphY[95];
static void buildFontTexture(){
  std::vector<unsigned char> px(FONT_ATLAS_W*FONT_ATLAS_H*4,0);
  int cx=2,cy=2,rowH=0;
  for(int i=0;i<95;i++){
    const Glyph&g=GLYPHS[i];
    if(g.w==0){g_glyphX[i]=0;g_glyphY[i]=0;continue;}
    if(cx+g.w+2>FONT_ATLAS_W){cx=2;cy+=rowH+2;rowH=0;}
    g_glyphX[i]=cx;g_glyphY[i]=cy;
    for(int y=0;y<g.h;y++)for(int x=0;x<g.w;x++){
      unsigned char a=GLYPH_DATA[g.off+y*g.w+x];
      size_t o=((cy+y)*FONT_ATLAS_W+(cx+x))*4;
      px[o]=px[o+1]=px[o+2]=255;px[o+3]=a;
    }
    cx+=g.w+2;rowH=std::max(rowH,g.h);
  }
  glGenTextures(1,&g_fontTex);glBindTexture(GL_TEXTURE_2D,g_fontTex);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,FONT_ATLAS_W,FONT_ATLAS_H,0,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
}
// text size = cap height in px (approx). Baseline at y+size.
static float textW(const std::string& t,float size){
  float s=size/44.0f,w=0;
  for(char ch:t){int i=(unsigned char)ch-32;if(i<0||i>94)i=0;w+=GLYPHS[i].adv*s;}
  return w;
}
static void drawText(float x,float y,float size,const std::string& t,float r,float g,float b,float a=1){
  float s=size/44.0f;
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,g_fontTex);
  glColor4f(r,g,b,a);glBegin(GL_QUADS);
  float cx=x;
  for(char ch:t){int i=(unsigned char)ch-32;if(i<0||i>94)i=0;const Glyph&gl=GLYPHS[i];
    if(gl.w>0){
      float px=cx+gl.bx*s,py=y+gl.by*s,pw=gl.w*s,ph=gl.h*s;
      float u0=g_glyphX[i]/(float)FONT_ATLAS_W,v0=g_glyphY[i]/(float)FONT_ATLAS_H;
      float u1=(g_glyphX[i]+gl.w)/(float)FONT_ATLAS_W,v1=(g_glyphY[i]+gl.h)/(float)FONT_ATLAS_H;
      glTexCoord2f(u0,v0);glVertex2f(px,py);
      glTexCoord2f(u1,v0);glVertex2f(px+pw,py);
      glTexCoord2f(u1,v1);glVertex2f(px+pw,py+ph);
      glTexCoord2f(u0,v1);glVertex2f(px,py+ph);
    }
    cx+=gl.adv*s;}
  glEnd();glDisable(GL_TEXTURE_2D);
}
static void drawTextC(float cx,float y,float size,const std::string& t,float r,float g,float b,float a=1){
  drawText(cx-textW(t,size)/2.0f,y,size,t,r,g,b,a);
}
static void drawTextShadow(float x,float y,float size,const std::string& t,float r,float g,float b){
  drawText(x+2,y+2,size,t,0,0,0,0.55f);drawText(x,y,size,t,r,g,b);
}
static void drawTextCShadow(float cx,float y,float size,const std::string& t,float r,float g,float b){
  drawTextC(cx+2,y+2,size,t,0,0,0,0.55f);drawTextC(cx,y,size,t,r,g,b);
}

// ---------------- procedural textures ----------------
struct Tex{GLuint id=0;};
static Tex T_ASPHALT,T_GRASS,T_CROWD,T_BUILD,T_ROOF,T_SOFT,T_BOARD[4],T_CHECKER,T_FOLIAGE;
static GLuint makeTex(int w,int h,const std::vector<unsigned char>& px,bool repeat=true){
  GLuint id;glGenTextures(1,&id);glBindTexture(GL_TEXTURE_2D,id);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,repeat?GL_REPEAT:GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,repeat?GL_REPEAT:GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
  glGenerateMipmap(GL_TEXTURE_2D);
  return id;
}
static unsigned hash2(int x,int y){unsigned h=(unsigned)x*374761393u+(unsigned)y*668265263u;h=(h^(h>>13))*1274126177u;return h^(h>>16);}
static float noise2(float x,float y){
  int xi=(int)floorf(x),yi=(int)floorf(y);float xf=x-xi,yf=y-yi;
  auto v=[&](int a,int b){return (hash2(a&255,b&255)%1000)/1000.0f;};
  float u=xf*xf*(3-2*xf),w=yf*yf*(3-2*yf);
  return lerpf(lerpf(v(xi,yi),v(xi+1,yi),u),lerpf(v(xi,yi+1),v(xi+1,yi+1),u),w);
}
static void buildTextures(){
  const int S=256;
  { // asphalt: dark grey, speckle, patches, faint cracks
    std::vector<unsigned char> px(S*S*4);
    for(int y=0;y<S;y++)for(int x=0;x<S;x++){
      float n=noise2(x/9.0f,y/9.0f)*0.5f+noise2(x/2.5f,y/2.5f)*0.5f;
      float sp=(hash2(x,y)%100)/100.0f;
      float base=0.17f+n*0.07f+(sp>0.94f?0.09f:0)+(sp<0.06f?-0.04f:0);
      size_t o=(y*S+x)*4;
      px[o]=(unsigned char)(base*255);px[o+1]=(unsigned char)(base*1.02f*255);
      px[o+2]=(unsigned char)(base*1.12f*255);px[o+3]=255;
    }
    T_ASPHALT.id=makeTex(S,S,px);
  }
  { // grass: green noise + blade speckles
    std::vector<unsigned char> px(S*S*4);
    for(int y=0;y<S;y++)for(int x=0;x<S;x++){
      float n=noise2(x/14.0f,y/14.0f)*0.55f+noise2(x/3.0f,y/3.0f)*0.45f;
      float sp=(hash2(x*3,y*7)%100)/100.0f;
      float r=0.13f+n*0.10f,g=0.34f+n*0.22f+(sp>0.9f?0.14f:0),b=0.12f+n*0.07f;
      size_t o=(y*S+x)*4;
      px[o]=(unsigned char)(r*255);px[o+1]=(unsigned char)(g*255);px[o+2]=(unsigned char)(b*255);px[o+3]=255;
    }
    T_GRASS.id=makeTex(S,S,px);
  }
  { // crowd: rows of colorful heads
    std::vector<unsigned char> px(S*S*4);
    for(int y=0;y<S;y++)for(int x=0;x<S;x++){
      int row=y/22,col=(x+((row%2)*11))/22;
      unsigned h=hash2(col,row*7+1);
      float cx=(x+((row%2)*11))%22-11,cy=y%22-13;
      float d=sqrtf(cx*cx+cy*cy);
      Col c;
      if(d<6.5f){float skin=0.55f+(h%40)/100.0f;c={skin,skin*0.78f,skin*0.6f};}
      else if(cy>4){c={(h%100)/130.0f+0.15f,((h>>4)%100)/130.0f+0.15f,((h>>8)%100)/130.0f+0.2f};}
      else c={0.32f,0.34f,0.4f};
      size_t o=(y*S+x)*4;
      px[o]=(unsigned char)(c.r*255);px[o+1]=(unsigned char)(c.g*255);px[o+2]=(unsigned char)(c.b*255);px[o+3]=255;
    }
    T_CROWD.id=makeTex(S,S,px);
  }
  { // building facade: wall + window grid, some lit
    std::vector<unsigned char> px(S*S*4);
    for(int y=0;y<S;y++)for(int x=0;x<S;x++){
      int wx=x%42,wy=y%42;Col c={0.82f,0.8f,0.74f};
      float n=noise2(x/20.0f,y/20.0f);c=scalec(c,0.92f+n*0.12f);
      if(wx>7&&wx<35&&wy>7&&wy<32){
        unsigned h=hash2(x/42,y/42);
        c=(h%9==0)?Col{0.9f,0.78f,0.45f}:Col{0.3f,0.45f,0.6f};
        if(wx==21)c=scalec(c,0.7f);
      }
      size_t o=(y*S+x)*4;
      px[o]=(unsigned char)(c.r*255);px[o+1]=(unsigned char)(c.g*255);px[o+2]=(unsigned char)(c.b*255);px[o+3]=255;
    }
    T_BUILD.id=makeTex(S,S,px);
  }
  { // roof tiles
    std::vector<unsigned char> px(S*S*4);
    for(int y=0;y<S;y++)for(int x=0;x<S;x++){
      int row=y/18;float off=(row%2)*16;
      float t=fmodf(x+off,32)/32.0f;
      float sh=0.75f+0.35f*sinf(t*PI);
      if(y%18<2)sh*=0.6f;
      Col c=scalec({0.62f,0.24f,0.16f},sh);
      size_t o=(y*S+x)*4;
      px[o]=(unsigned char)(c.r*255);px[o+1]=(unsigned char)(c.g*255);px[o+2]=(unsigned char)(c.b*255);px[o+3]=255;
    }
    T_ROOF.id=makeTex(S,S,px);
  }
  { // soft round sprite (smoke/glow)
    const int N=128;std::vector<unsigned char> px(N*N*4);
    for(int y=0;y<N;y++)for(int x=0;x<N;x++){
      float dx=(x-N/2)/(N/2.0f),dy=(y-N/2)/(N/2.0f);
      float d=sqrtf(dx*dx+dy*dy);
      float a=clampf(1-d,0,1);a=a*a*(3-2*a);
      size_t o=(y*N+x)*4;px[o]=px[o+1]=px[o+2]=255;px[o+3]=(unsigned char)(a*255);
    }
    T_SOFT.id=makeTex(N,N,px,false);
  }
  { // foliage speckle
    std::vector<unsigned char> px(S*S*4);
    for(int y=0;y<S;y++)for(int x=0;x<S;x++){
      float n=noise2(x/6.0f,y/6.0f)*0.6f+noise2(x/2.0f,y/2.0f)*0.4f;
      Col c=mixc({0.08f,0.3f,0.1f},{0.3f,0.62f,0.24f},n);
      size_t o=(y*S+x)*4;
      px[o]=(unsigned char)(c.r*255);px[o+1]=(unsigned char)(c.g*255);px[o+2]=(unsigned char)(c.b*255);px[o+3]=255;
    }
    T_FOLIAGE.id=makeTex(S,S,px);
  }
  { // checker
    const int N=128;std::vector<unsigned char> px(N*N*4);
    for(int y=0;y<N;y++)for(int x=0;x<N;x++){
      bool b=((x/16)+(y/16))%2;unsigned char v=b?20:245;
      size_t o=(y*N+x)*4;px[o]=px[o+1]=px[o+2]=v;px[o+3]=255;
    }
    T_CHECKER.id=makeTex(N,N,px);
  }
  // billboards with real text blitted from glyph atlas
  struct BoardDef{Col bg,fg;const char* l1;const char* l2;};
  BoardDef defs[4]={
    {{0.98f,0.78f,0.08f},{0.12f,0.1f,0.05f},"PORAG","BANANA POWER!"},
    {{0.06f,0.4f,0.85f},{1,1,1},"PORAG","TURBO DRINK"},
    {{0.9f,0.22f,0.4f},{1,1,1},"CHICKEN","CROSSING!"},
    {{0.05f,0.55f,0.35f},{1,1,1},"PORAG.ME","PLAY FREE!"},
  };
  for(int bi=0;bi<4;bi++){
    const int BW=512,BH=256;std::vector<unsigned char> px(BW*BH*4);
    for(int y=0;y<BH;y++)for(int x=0;x<BW;x++){
      float t=y/(float)BH;
      Col c=mixc(scalec(defs[bi].bg,1.12f),scalec(defs[bi].bg,0.78f),t);
      if(x<10||x>BW-11||y<10||y>BH-11)c={1,1,1};
      size_t o=(y*BW+x)*4;
      px[o]=(unsigned char)(clampf(c.r,0,1)*255);px[o+1]=(unsigned char)(clampf(c.g,0,1)*255);
      px[o+2]=(unsigned char)(clampf(c.b,0,1)*255);px[o+3]=255;
    }
    auto blit=[&](const char* txt,float cx,float cy,float size,Col col){
      float w=textW(txt,size);float pen=cx-w/2;float s=size/44.0f;
      for(const char*p=txt;*p;p++){int i=(unsigned char)*p-32;if(i<0||i>94)i=0;const Glyph&g=GLYPHS[i];
        for(int yy=0;yy<g.h;yy++)for(int xx=0;xx<g.w;xx++){
          float a=GLYPH_DATA[g.off+yy*g.w+xx]/255.0f;if(a<0.03f)continue;
          int X=(int)(pen+(g.bx+xx)*s),Y=(int)(cy+(g.by+yy)*s);
          int rad=std::max(1,(int)(s*0.9f));
          for(int dy=0;dy<rad;dy++)for(int dx=0;dx<rad;dx++){
            int PX=X+dx,PY=Y+dy;if(PX<0||PY<0||PX>=BW||PY>=BH)continue;
            size_t o=(PY*BW+PX)*4;
            px[o]=(unsigned char)(lerpf(px[o],col.r*255,a));
            px[o+1]=(unsigned char)(lerpf(px[o+1],col.g*255,a));
            px[o+2]=(unsigned char)(lerpf(px[o+2],col.b*255,a));
          }
        }
        pen+=g.adv*s;}
    };
    blit(defs[bi].l1,BW/2,38,92,defs[bi].fg);
    blit(defs[bi].l2,BW/2,152,56,defs[bi].fg);
    T_BOARD[bi].id=makeTex(BW,BH,px,false);
  }
}

// ---------------- 3D helpers ----------------
static const float SUNX=-0.45f,SUNY=0.82f,SUNZ=-0.35f; // normalized-ish sun dir
static float lightShade(float nx,float ny,float nz){
  float l=sqrtf(nx*nx+ny*ny+nz*nz)+1e-6f;
  float d=(nx*SUNX+ny*SUNY+nz*SUNZ)/l;
  return clampf(0.42f+0.72f*std::max(d,0.0f),0.3f,1.15f);
}
static void vcol(Col c,float sh,float a=1){glColor4f(clampf(c.r*sh,0,1),clampf(c.g*sh,0,1),clampf(c.b*sh,0,1),a);}
// quad with computed normal shading; verts CCW seen from outside
static void quad3(float ax,float ay,float az,float bx,float by,float bz,
                  float cx,float cy,float cz,float dx,float dy,float dz,Col c,float a=1){
  float ux=bx-ax,uy=by-ay,uz=bz-az,vx=dx-ax,vy=dy-ay,vz=dz-az;
  float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
  vcol(c,lightShade(nx,ny,nz),a);
  glVertex3f(ax,ay,az);glVertex3f(bx,by,bz);glVertex3f(cx,cy,cz);glVertex3f(dx,dy,dz);
}
static void quadTex(float ax,float ay,float az,float bx,float by,float bz,
                    float cx,float cy,float cz,float dx,float dy,float dz,
                    float u0,float v0,float u1,float v1,Col tint,float a=1){
  float ux=bx-ax,uy=by-ay,uz=bz-az,vx=dx-ax,vy=dy-ay,vz=dz-az;
  float nx=uy*vz-uz*vy,ny=uz*vx-ux*vz,nz=ux*vy-uy*vx;
  vcol(tint,lightShade(nx,ny,nz),a);
  glTexCoord2f(u0,v1);glVertex3f(ax,ay,az);
  glTexCoord2f(u1,v1);glVertex3f(bx,by,bz);
  glTexCoord2f(u1,v0);glVertex3f(cx,cy,cz);
  glTexCoord2f(u0,v0);glVertex3f(dx,dy,dz);
}
// box: centered x,z ; base y ; sizes sx,sy,sz (local space)
static void box(float x,float y,float z,float sx,float sy,float sz,Col c){
  float x0=x-sx/2,x1=x+sx/2,z0=z-sz/2,z1=z+sz/2,y1=y+sy;
  glBegin(GL_QUADS);
  quad3(x0,y1,z1,x1,y1,z1,x1,y1,z0,x0,y1,z0,c);
  quad3(x0,y,z0,x1,y,z0,x1,y1,z0,x0,y1,z0,c);
  quad3(x1,y,z1,x0,y,z1,x0,y1,z1,x1,y1,z1,c);
  quad3(x0,y,z1,x0,y,z0,x0,y1,z0,x0,y1,z1,c);
  quad3(x1,y,z0,x1,y,z1,x1,y1,z1,x1,y1,z0,c);
  glEnd();
}
static void sphere(float x,float y,float z,float rad,Col c,float squashY=1.0f,bool tex=false){
  const int lat=10,lon=14;
  if(tex){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_FOLIAGE.id);}
  for(int i=0;i<lat;i++){float t0=PI*i/lat,t1=PI*(i+1)/lat;
    glBegin(GL_QUAD_STRIP);
    for(int j=0;j<=lon;j++){float p=2*PI*j/lon;
      for(int k=0;k<2;k++){float t=k?t1:t0;
        float nx=sinf(t)*cosf(p),ny=cosf(t),nz=sinf(t)*sinf(p);
        vcol(c,lightShade(nx,ny,nz));
        if(tex)glTexCoord2f(j/(float)lon*2,i/(float)lat*2);
        glVertex3f(x+rad*nx,y+rad*ny*squashY,z+rad*nz);}
    }
    glEnd();}
  if(tex)glDisable(GL_TEXTURE_2D);
}
static void cone(float x,float y,float z,float rad,float h,Col c){
  const int n=12;glBegin(GL_TRIANGLES);
  for(int i=0;i<n;i++){float a0=2*PI*i/n,a1=2*PI*(i+1)/n;
    float mx=cosf((a0+a1)/2),mz=sinf((a0+a1)/2);
    vcol(c,lightShade(mx,0.45f,mz));
    glVertex3f(x+rad*cosf(a0),y,z+rad*sinf(a0));
    glVertex3f(x+rad*cosf(a1),y,z+rad*sinf(a1));
    glVertex3f(x,y+h,z);}
  glEnd();
}
// vertical tapered cylinder (trunk/pole)
static void cylY(float x,float y,float z,float r0,float r1,float h,Col c,int n=10){
  glBegin(GL_QUADS);
  for(int i=0;i<n;i++){float a0=2*PI*i/n,a1=2*PI*(i+1)/n;
    quad3(x+r0*cosf(a0),y,z+r0*sinf(a0),x+r0*cosf(a1),y,z+r0*sinf(a1),
          x+r1*cosf(a1),y+h,z+r1*sinf(a1),x+r1*cosf(a0),y+h,z+r1*sinf(a0),c);}
  glEnd();
}
// horizontal cylinder along X (wheel tire / exhaust rotated by caller)
static void cylX(float x,float y,float z,float rad,float w,Col c,int n=20){
  glBegin(GL_QUADS);
  for(int i=0;i<n;i++){float a0=2*PI*i/n,a1=2*PI*(i+1)/n;
    quad3(x-w/2,y+rad*cosf(a0),z+rad*sinf(a0),x+w/2,y+rad*cosf(a0),z+rad*sinf(a0),
          x+w/2,y+rad*cosf(a1),z+rad*sinf(a1),x-w/2,y+rad*cosf(a1),z+rad*sinf(a1),c);}
  glEnd();
}
static void discX(float x,float y,float z,float rad,Col c,int n=20,float a=1){
  glBegin(GL_TRIANGLE_FAN);vcol(c,0.95f,a);glVertex3f(x,y,z);
  for(int i=0;i<=n;i++){float t=2*PI*i/n;glVertex3f(x,y+rad*cosf(t),z+rad*sinf(t));}
  glEnd();
}

// ---------------- track ----------------
struct Sample{float x,y,z,tx,tz,nx,nz,cum,curve;};
static std::vector<Sample> g_track;
static float g_trackLen=1;
static float ROAD_HALF=7.0f; // wider on the Simple straight highway
static int g_trackId=2; // Mountain Coast is the Hard-mode default
static int g_mode=0; // 0 = HARD (winding tracks, like before), 1 = SIMPLE (soja rasta / straight road)
static const char* modeName(){return g_mode==1?"SIMPLE":"HARD";}
static const char* trackName(int id){return id==0?"PORAG PARK":id==1?"BANANA BAY":id==2?"MOUNTAIN COAST":"STRAIGHT HIGHWAY";}
static std::string configPath(){
  const char* home=getenv("HOME"); if(!home)return "";
  return std::string(home)+"/.config/porag-car-race/mode.txt";
}
static void saveMode(){
  std::string path=configPath(); if(path.empty())return;
  const char* home=getenv("HOME");
  mkdir((std::string(home)+"/.config").c_str(),0755);
  mkdir((std::string(home)+"/.config/porag-car-race").c_str(),0755);
  FILE* f=fopen(path.c_str(),"w"); if(f){fprintf(f,"%d %d %d\n",g_mode,g_trackId,0);fclose(f);}
}
static void loadMode(){
  std::string path=configPath(); if(path.empty())return;
  FILE* f=fopen(path.c_str(),"r"); if(!f)return;
  int m=0,t=2,d=0;
  if(fscanf(f,"%d %d %d",&m,&t,&d)>=1){
    g_mode=(m==1)?1:0;
    if(g_mode==1)g_trackId=3;
    else g_trackId=(t>=0&&t<=2)?t:2;
  }
  fclose(f);
}
static void buildTrack(int id){
  ROAD_HALF=(id==3)?10.5f:7.0f;
  struct CP{float x,z,y;};
  std::vector<CP> cp;
  if(id==0){
    cp={{0,-150,0},{70,-145,1},{125,-105,3},{140,-40,5},{105,5,7},{120,60,5},{80,110,2},{20,135,0},
        {-45,125,-1},{-95,90,1},{-70,35,4},{-115,-5,6},{-130,-65,3},{-80,-120,1}};
  }else if(id==1){
    cp={{0,-160,0},{85,-150,2},{150,-95,6},{120,-25,9},{155,45,6},{105,105,3},{35,150,0},
        {-40,140,2},{-105,110,5},{-85,45,8},{-140,-10,5},{-150,-85,2},{-85,-140,0}};
  }else if(id==3){
    // Straight Highway (SIMPLE / soja rasta): big simple loop, very long straights,
    // only two gentle wide end curves, flat and wide - beginner friendly.
    cp={{-60,-300,0},{-60,-180,0},{-60,-60,0},{-60,60,0},{-60,180,0},{-60,300,0},
        {-30,360,0},{30,360,0},{60,300,0},{60,180,0},{60,60,0},{60,-60,0},
        {60,-180,0},{60,-300,0},{30,-360,0},{-30,-360,0}};
  }else{
    // Mountain Coast: long winding climb, cliff on the right (+normal), sea/valley left
    cp={{0,-190,0},{55,-178,3},{105,-140,8},{92,-82,14},{128,-28,19},{104,34,24},{138,92,20},
        {92,148,14},{28,178,8},{-42,166,12},{-96,122,18},{-76,58,23},{-122,2,18},
        {-138,-64,11},{-96,-128,5},{-48,-172,1}};
  }
  int n=cp.size(),per=48;g_track.clear();
  for(int i=0;i<n;i++){
    CP p0=cp[(i+n-1)%n],p1=cp[i],p2=cp[(i+1)%n],p3=cp[(i+2)%n];
    for(int j=0;j<per;j++){float t=j/(float)per,t2=t*t,t3=t2*t;
      auto cr=[&](float a,float b,float c,float d){
        return 0.5f*((2*b)+(-a+c)*t+(2*a-5*b+4*c-d)*t2+(-a+3*b-3*c+d)*t3);};
      Sample s;s.x=cr(p0.x,p1.x,p2.x,p3.x);s.z=cr(p0.z,p1.z,p2.z,p3.z);s.y=cr(p0.y,p1.y,p2.y,p3.y);
      s.tx=s.tz=s.nx=s.nz=s.cum=s.curve=0;g_track.push_back(s);}
  }
  int m=g_track.size();float cum=0;
  for(int i=0;i<m;i++){
    Sample&s=g_track[i];Sample&nx=g_track[(i+1)%m];Sample&pv=g_track[(i+m-1)%m];
    float dx=nx.x-pv.x,dz=nx.z-pv.z;float l=sqrtf(dx*dx+dz*dz)+1e-5f;
    s.tx=dx/l;s.tz=dz/l;s.nx=s.tz;s.nz=-s.tx;
    s.cum=cum;cum+=sqrtf((nx.x-s.x)*(nx.x-s.x)+(nx.z-s.z)*(nx.z-s.z));
  }
  g_trackLen=cum;
  for(int i=0;i<m;i++){
    Sample&a=g_track[i];Sample&b=g_track[(i+14)%m];
    a.curve=fabsf(angDiff(atan2f(b.tx,b.tz),atan2f(a.tx,a.tz)));
  }
}
static int nearestIdx(float x,float z,int hint){
  int m=g_track.size(),best=hint;float bd=1e18f;
  for(int k=-50;k<=50;k++){int i=((hint+k)%m+m)%m;
    float dx=g_track[i].x-x,dz=g_track[i].z-z;float d=dx*dx+dz*dz;
    if(d<bd){bd=d;best=i;}}
  return best;
}
static void trackPoint(float dist,float lat,float&x,float&y,float&z,float&heading){
  float d=fmodf(dist,g_trackLen);if(d<0)d+=g_trackLen;
  int m=g_track.size();int lo=0,hi=m-1;
  while(lo<hi){int mid=(lo+hi)/2;if(g_track[mid].cum<d)lo=mid+1;else hi=mid;}
  Sample&s=g_track[lo];
  x=s.x+s.nx*lat;z=s.z+s.nz*lat;y=s.y;heading=atan2f(s.tx,s.tz);
}

// ---------------- game state ----------------
struct Car{
  std::string name;Col col;bool isPlayer=false;
  float x=0,y=0,z=0,heading=0,vx=0,vz=0,speed=0;
  float steerVis=0,wheelSpin=0,skill=1,lane=0;
  float roll=0,pitch=0,prevSpeed=0,susp=0;
  int idx=0,lap=1,position=8;float progress=0,lastCum=0;
  float spinT=0,spinDir=1,crashT=0,nitro=100,finishTime=-1,lapStart=0,bestLap=-1,lastLap=-1;
  bool finished=false,offroad=false,boosting=false,drifting=false,braking=false;
};
struct Item{int idx;float lat;int type;float cool=0;};
struct Chicken{int idx;float phase;float cool=0;};
struct Particle{float x,y,z,vx,vy,vz,life,maxLife;Col c;float size,grow;bool additive;};
struct Skid{float x1,y1,z1,x2,y2,z2,life;};
enum State{MENU,COUNTDOWN,RACE,FINISH,PAUSED};
static State g_state=MENU;
static std::vector<Car> g_cars;
static std::vector<Item> g_items;
static std::vector<Chicken> g_chickens;
static std::vector<Particle> g_parts;
static std::vector<Skid> g_skids;
static int g_diff=0;
static float g_raceTime=0,g_countT=0,g_bannerT=0,g_time=0;
static std::string g_banner;
static int g_camMode=0,g_prevPlayerPos=8;
static bool g_finalLapSaid=false;
static float g_overtakeT=0;
static const int TOTAL_LAPS=3;
static void banner(const std::string& t,float dur=2.2f){g_banner=t;g_bannerT=dur;}
static void spawnParts(float x,float y,float z,int n,Col c,float spread,float up,float size=0.5f,bool additive=false,float grow=1.6f){
  for(int i=0;i<n;i++){Particle p;p.x=x;p.y=y;p.z=z;
    p.vx=(frand()-0.5f)*spread;p.vz=(frand()-0.5f)*spread;p.vy=frand()*up;
    p.life=p.maxLife=0.7f+frand()*0.9f;p.c=c;p.size=size*(0.7f+frand()*0.6f);p.grow=grow;p.additive=additive;
    g_parts.push_back(p);}
}
static void resetRace(){
  buildTrack(g_trackId);
  g_cars.clear();g_items.clear();g_chickens.clear();g_parts.clear();g_skids.clear();
  struct Def{const char* name;Col c;float skill;};
  std::vector<Def> defs={
    {"PORAG",{0.015f,0.20f,0.88f},1.0f},
    {"TURBO TUKTU",{0.88f,0.1f,0.12f},0.97f},
    {"BANANA BABLU",{0.98f,0.78f,0.06f},0.95f},
    {"CAPTAIN KOLA",{0.02f,0.72f,0.78f},0.99f},
    {"MISS MISTI",{0.94f,0.36f,0.72f},0.94f},
    {"ROCKET RAHIM",{0.96f,0.46f,0.06f},0.98f},
    {"SLOW SAGOR",{0.42f,0.44f,0.5f},0.90f},
    {"PRINCESS PINKY",{0.6f,0.26f,0.94f},0.96f},
  };
  int slots[8]={6,0,2,1,4,3,7,5};
  for(int i=0;i<8;i++){
    Car c;c.name=defs[i].name;c.col=defs[i].c;c.skill=defs[i].skill;c.isPlayer=(i==0);
    int slot=slots[i];int row=slot/2,colI=slot%2;
    float dist=-14.0f-row*9.0f,lat=(colI==0?-3.2f:3.2f);
    trackPoint(dist,lat,c.x,c.y,c.z,c.heading);
    c.lane=lat;
    float bd=1e18f;for(int k=0;k<(int)g_track.size();k++){
      float dx=g_track[k].x-c.x,dz=g_track[k].z-c.z;float d=dx*dx+dz*dz;
      if(d<bd){bd=d;c.idx=k;}}
    c.lastCum=g_track[c.idx].cum;c.progress=dist;c.lap=1;c.lapStart=0;
    g_cars.push_back(c);
  }
  int m=g_track.size();
  if(g_mode==1){
    // SIMPLE: almost no hazards - just 3 banana peels far apart, 2 funny chickens
    for(int i=0;i<3;i++){Item it;it.idx=(int)((i+0.5f)*m/3);it.lat=(i%2?-4.5f:4.5f);it.type=0;g_items.push_back(it);}
    for(int i=0;i<2;i++){Chicken ch;ch.idx=(int)((i+0.4f)*m/2);ch.phase=i*1.7f;g_chickens.push_back(ch);}
  }else{
    for(int i=0;i<14;i++){Item it;it.idx=(int)((i+0.5f)*m/14)+(i%3)*7;it.lat=(i%2?-3.4f:3.4f);it.type=i%2;g_items.push_back(it);}
    for(int i=0;i<5;i++){Chicken ch;ch.idx=(int)((i+0.35f)*m/5);ch.phase=i*1.7f;g_chickens.push_back(ch);}
  }
  g_raceTime=0;g_countT=3.6f;g_state=COUNTDOWN;g_prevPlayerPos=8;g_finalLapSaid=false;
  g_engineGain=0;
}
static float diffAiTop(){float base=g_diff==0?30.0f:(g_diff==1?34.0f:37.5f);return g_mode==1?base*0.78f:base;}
static void updateProgress(Car&c){
  c.idx=nearestIdx(c.x,c.z,c.idx);
  float cum=g_track[c.idx].cum;
  float dc=cum-c.lastCum;
  if(dc<-g_trackLen*0.5f){
    if(g_state==RACE&&!c.finished){
      float lt=g_raceTime-c.lapStart;
      if(c.lap>=1&&lt>5){c.lastLap=lt;if(c.bestLap<0||lt<c.bestLap)c.bestLap=lt;}
      c.lap++;c.lapStart=g_raceTime;
      if(c.isPlayer){
        if(c.lap==TOTAL_LAPS&&!g_finalLapSaid){g_finalLapSaid=true;banner("FINAL LAP!");playSnd("finallap");}
        else if(c.lap<=TOTAL_LAPS){char b[64];snprintf(b,sizeof b,"LAP %d / %d",c.lap,TOTAL_LAPS);banner(b,1.6f);playSnd("lap",0.8f);}
      }
      if(c.lap>TOTAL_LAPS&&!c.finished){c.finished=true;c.finishTime=g_raceTime;}
    }
  }else if(dc>g_trackLen*0.5f){if(c.lap>1)c.lap--;}
  c.lastCum=cum;
  float lat=(c.x-g_track[c.idx].x)*g_track[c.idx].nx+(c.z-g_track[c.idx].z)*g_track[c.idx].nz;
  c.offroad=fabsf(lat)>ROAD_HALF+0.4f;
  c.y=g_track[c.idx].y;
  c.progress=(c.lap-1)*g_trackLen+cum;
  if(c.finished)c.progress=TOTAL_LAPS*g_trackLen+(10000-c.finishTime);
}
static void computePositions(){
  std::vector<int> order;
  for(int i=0;i<(int)g_cars.size();i++)order.push_back(i);
  std::sort(order.begin(),order.end(),[](int a,int b){return g_cars[a].progress>g_cars[b].progress;});
  for(int i=0;i<(int)order.size();i++)g_cars[order[i]].position=i+1;
}
struct Input{bool up=false,down=false,left=false,right=false,nitro=false,hand=false;};
static void driveCar(Car&c,const Input&in,float dt,bool ai){
  float fx=sinf(c.heading),fz=cosf(c.heading);
  float fwd=c.vx*fx+c.vz*fz;
  float rx=fz,rz=-fx;
  float latV=c.vx*rx+c.vz*rz;
  c.speed=fwd;c.braking=in.down&&fwd>1;
  float top=ai?diffAiTop()*c.skill:36.0f;
  if(c.offroad)top*=0.45f;
  c.boosting=false;c.drifting=false;
  float oldX=c.x,oldZ=c.z;
  if(c.spinT>0){
    c.spinT-=dt;c.heading+=c.spinDir*7.0f*dt;
    c.vx*=powf(0.25f,dt);c.vz*=powf(0.25f,dt);
    if(frand()<0.6f)spawnParts(c.x,c.y+0.4f,c.z,1,{0.85f,0.85f,0.88f},2,1.5f,0.55f);
  }else{
    float steer=0;
    if(in.left)steer+=1;if(in.right)steer-=1;
    c.steerVis=lerpf(c.steerVis,steer,dt*10);
    float steerPower=1.55f/(1.0f+fabsf(fwd)*0.028f);
    if(in.hand)steerPower*=1.7f;
    if(fabsf(fwd)>0.5f)c.heading+=steer*steerPower*dt*(fwd<0?-1:1)*clampf(fabsf(fwd)/6.0f,0,1);
    fx=sinf(c.heading);fz=cosf(c.heading);rx=fz;rz=-fx;
    fwd=c.vx*fx+c.vz*fz;latV=c.vx*rx+c.vz*rz;
    float accel=ai?17.0f:19.0f;
    if(in.up){if(fwd<top)fwd+=accel*dt*(1.0f-clampf(fwd/top,0,1)*0.75f);}
    if(in.down){if(fwd>1)fwd-=30*dt;else if(fwd>-11)fwd-=13*dt;}
    if(in.nitro&&c.nitro>0&&fwd>2){
      c.boosting=true;c.nitro-=38*dt;fwd+=24*dt;
      spawnParts(c.x-fx*2.4f,c.y+0.45f,c.z-fz*2.4f,1,{1,0.55f,0.12f},1.2f,0.6f,0.5f,true,0.4f);
    }
    if(!in.nitro&&c.nitro<100)c.nitro=clampf(c.nitro+5.5f*dt,0,100);
    float grip=in.hand?2.2f:9.0f;
    latV*=powf(0.001f,dt*grip/9.0f);
    fwd-=fwd*(c.offroad?0.55f:0.16f)*dt;
    if(!in.up&&!in.down)fwd-=fwd*0.35f*dt;
    if(in.hand)fwd-=fwd*0.9f*dt;
    c.vx=fx*fwd+rx*latV;c.vz=fz*fwd+rz*latV;
    c.drifting=(in.hand&&fabsf(fwd)>8)||fabsf(latV)>5.5f;
    if(c.drifting&&!c.offroad){
      spawnParts(c.x-rx*0.9f-fx*1.5f,c.y+0.35f,c.z-rz*0.9f-fz*1.5f,1,{0.9f,0.9f,0.92f},1.5f,1.2f,0.6f);
      spawnParts(c.x+rx*0.9f-fx*1.5f,c.y+0.35f,c.z+rz*0.9f-fz*1.5f,1,{0.9f,0.9f,0.92f},1.5f,1.2f,0.6f);
    }
    if(c.offroad&&fabsf(fwd)>6&&frand()<0.8f)
      spawnParts(c.x-fx*1.8f,c.y+0.4f,c.z-fz*1.8f,2,{0.55f,0.45f,0.3f},3,2.5f,0.7f);
    if(g_trackId==2&&!c.offroad&&fabsf(fwd)>7){ // wet-road tire spray
      for(int sd=-1;sd<=1;sd+=2)
        spawnParts(c.x+rx*sd*0.95f-fx*1.75f,c.y+0.28f,c.z+rz*sd*0.95f-fz*1.75f,1,
                   {0.82f,0.88f,0.94f},1.1f,1.7f,0.5f,false,2.4f);
    }
    if(in.up&&fwd>2&&frand()<0.35f) // exhaust puffs
      spawnParts(c.x-fx*2.45f+rx*0.45f,c.y+0.35f,c.z-fz*2.45f+rz*0.45f,1,{0.75f,0.78f,0.82f},0.8f,0.8f,0.32f);
  }
  c.x+=c.vx*dt;c.z+=c.vz*dt;
  c.wheelSpin+=fwd*dt/0.42f;
  if(c.crashT>0)c.crashT-=dt;
  // body roll / pitch / suspension
  float accelNow=dt>0?(fwd-c.prevSpeed)/dt:0;c.prevSpeed=fwd;
  float targetRoll=clampf(-c.steerVis*fabsf(fwd)*0.0016f,-0.055f,0.055f);
  float targetPitch=clampf(-accelNow*0.0016f,-0.04f,0.05f);
  c.roll=lerpf(c.roll,targetRoll,dt*7);
  c.pitch=lerpf(c.pitch,targetPitch,dt*6);
  c.susp=sinf(g_time*23+c.skill*40)*(c.offroad?0.035f:0.008f)*clampf(fabsf(fwd)/18,0,1);
  // skid marks
  if(c.drifting&&g_skids.size()<900){
    for(int s=-1;s<=1;s+=2){
      Skid sk;float ox=rx*s*0.92f-fx*1.55f,oz=rz*s*0.92f-fz*1.55f;
      sk.x1=oldX+ox;sk.z1=oldZ+oz;sk.y1=c.y+0.055f;
      sk.x2=c.x+ox;sk.z2=c.z+oz;sk.y2=c.y+0.055f;sk.life=14;
      g_skids.push_back(sk);
    }
  }
  int idx=nearestIdx(c.x,c.z,c.idx);Sample&s=g_track[idx];
  float lat=(c.x-s.x)*s.nx+(c.z-s.z)*s.nz;
  float maxLat=ROAD_HALF+9.0f;
  if(fabsf(lat)>maxLat){
    float push=lat>0?maxLat:-maxLat;
    c.x=s.x+s.nx*push+(c.x-s.x)-s.nx*lat;
    c.z=s.z+s.nz*push+(c.z-s.z)-s.nz*lat;
    float vn=c.vx*s.nx+c.vz*s.nz;
    if((lat>0&&vn>0)||(lat<0&&vn<0)){c.vx-=s.nx*vn*1.4f;c.vz-=s.nz*vn*1.4f;}
    c.vx*=0.72f;c.vz*=0.72f;
    if(c.isPlayer&&c.crashT<=0&&fabsf(c.speed)>6){playSnd("crash",0.8f);banner("OUCH! BARRIER!",1.2f);c.crashT=1.2f;
      spawnParts(c.x,c.y+1,c.z,10,{1,0.85f,0.2f},6,5,0.3f,true);}
  }
}
static Input aiInput(Car&c,float dt){
  Input in;in.up=true;
  int m=g_track.size();
  float look=14.0f+fabsf(c.speed)*0.85f;
  int ahead=(c.idx+(int)(look/(g_trackLen/m)))%m;
  Sample&s=g_track[ahead];
  float lane=c.lane+sinf(g_time*0.35f+c.skill*20)*1.6f;
  for(auto&o:g_cars){if(&o==&c)continue;
    float dx=o.x-c.x,dz=o.z-c.z;float d2=dx*dx+dz*dz;
    float fx=sinf(c.heading),fz=cosf(c.heading);
    if(d2<130&&dx*fx+dz*fz>0){lane+=(o.lane>=lane?-3.4f:3.4f);break;}}
  lane=clampf(lane,-4.6f,4.6f);
  float tx=s.x+s.nx*lane,tz=s.z+s.nz*lane;
  float want=atan2f(tx-c.x,tz-c.z);
  float diff=angDiff(want,c.heading);
  if(diff>0.045f)in.left=true;else if(diff<-0.045f)in.right=true;
  float curve=g_track[(c.idx+22)%m].curve;
  float target=diffAiTop()*c.skill*(1.0f-clampf(curve*1.15f,0,0.52f));
  float gap=g_cars[0].progress-c.progress;
  target*=clampf(1.0f+gap*0.00045f,0.93f,1.07f);
  if(c.speed>target+2){in.up=false;in.down=c.speed>target+7;}
  if(fabsf(diff)<0.06f&&curve<0.12f&&c.nitro>55&&frand()<dt*0.25f)in.nitro=true;
  if(c.spinT>0)in.up=false;
  return in;
}
static void carCollisions(){
  for(int i=0;i<(int)g_cars.size();i++)for(int j=i+1;j<(int)g_cars.size();j++){
    Car&a=g_cars[i],&b=g_cars[j];
    float dx=b.x-a.x,dz=b.z-a.z;float d2=dx*dx+dz*dz;
    if(d2<7.3f&&d2>0.001f){
      float d=sqrtf(d2),nx=dx/d,nz=dz/d,push=(2.7f-d)*0.5f;
      a.x-=nx*push;a.z-=nz*push;b.x+=nx*push;b.z+=nz*push;
      float rvx=b.vx-a.vx,rvz=b.vz-a.vz;float vn=rvx*nx+rvz*nz;
      if(vn<0){a.vx+=nx*vn*0.65f;a.vz+=nz*vn*0.65f;b.vx-=nx*vn*0.65f;b.vz-=nz*vn*0.65f;
        a.vx*=0.94f;a.vz*=0.94f;b.vx*=0.94f;b.vz*=0.94f;
        if((a.isPlayer||b.isPlayer)&&g_cars[0].crashT<=0&&fabsf(vn)>4){
          playSnd("crash",0.9f);banner("BUMP! WATCH OUT!",1.2f);g_cars[0].crashT=1.2f;
          spawnParts((a.x+b.x)/2,a.y+1,(a.z+b.z)/2,12,{1,0.85f,0.2f},7,6,0.3f,true);}}
    }
  }
}
static void updateItems(float dt){
  for(auto&it:g_items){if(it.cool>0)it.cool-=dt;
    Sample&s=g_track[it.idx%g_track.size()];
    float ix=s.x+s.nx*it.lat,iz=s.z+s.nz*it.lat;
    for(auto&c:g_cars){if(it.cool>0)break;
      float dx=c.x-ix,dz=c.z-iz;
      if(dx*dx+dz*dz<3.2f&&fabsf(c.speed)>3&&c.spinT<=0){
        c.spinT=it.type==0?1.15f:1.5f;c.spinDir=frand()<0.5f?-1:1;it.cool=7;
        if(c.isPlayer){playSnd("banana");banner(it.type==0?"BANANA PEEL! WHOOA!":"OIL SLICK! WHOOA!",1.8f);}
        spawnParts(ix,s.y+0.6f,iz,10,{1,0.9f,0.2f},5,5,0.3f,true);
      }}}
  for(auto&ch:g_chickens){if(ch.cool>0)ch.cool-=dt;
    Sample&s=g_track[ch.idx%g_track.size()];
    float lat=sinf(g_time*0.55f+ch.phase)*(ROAD_HALF+3);
    float cx=s.x+s.nx*lat,cz=s.z+s.nz*lat;
    for(auto&c:g_cars){
      float dx=c.x-cx,dz=c.z-cz;
      if(dx*dx+dz*dz<2.6f&&fabsf(c.speed)>4&&ch.cool<=0){
        ch.cool=6;c.vx*=0.55f;c.vz*=0.55f;
        if(c.isPlayer){playSnd("chicken");banner("CHICKEN ON THE ROAD!",1.6f);}
        spawnParts(cx,s.y+1,cz,14,{1,1,1},6,7,0.35f);
      }}}
}
static void updateRace(float dt,const Input&pin,bool playerAI=false){
  if(g_state==COUNTDOWN){
    float prev=g_countT;g_countT-=dt;
    if((int)prev!=(int)g_countT&&g_countT>0.6f)playSnd("beep",0.9f);
    if(g_countT<=0.6f&&prev>0.6f){playSnd("go");playSnd("start",0.95f);playSnd("crowd",0.5f);g_state=RACE;banner("GO GO GO!",1.4f);}
    for(auto&c:g_cars)updateProgress(c);
    computePositions();return;
  }
  if(g_state!=RACE)return;
  g_raceTime+=dt;
  for(auto&c:g_cars){
    if(c.finished)driveCar(c,aiInput(c,dt),dt,true);
    else if(c.isPlayer&&!playerAI)driveCar(c,pin,dt,false);
    else driveCar(c,aiInput(c,dt),dt,true);
    updateProgress(c);
  }
  carCollisions();updateItems(dt);
  computePositions();
  Car&p=g_cars[0];
  if(g_overtakeT>0)g_overtakeT-=dt;
  if(p.position<g_prevPlayerPos&&g_raceTime>4&&g_overtakeT<=0&&!p.finished){
    playSnd("overtake",0.9f);char b[64];
    snprintf(b,sizeof b,"OVERTAKE! NOW %d%s!",p.position,p.position==1?"ST":p.position==2?"ND":p.position==3?"RD":"TH");
    banner(b,1.6f);g_overtakeT=6;
  }
  g_prevPlayerPos=p.position;
  if(p.finished){
    g_state=FINISH;g_engineGain=0;
    if(p.position==1){playSnd("win");playSnd("crowd");}
    else playSnd("lose");
    for(int i=0;i<6;i++)spawnParts(p.x+(frand()-0.5f)*14,p.y+7,p.z+(frand()-0.5f)*14,26,
      {0.4f+frand()*0.6f,0.4f+frand()*0.6f,0.4f+frand()*0.6f},7,2,0.4f);
  }
  for(auto&pt:g_parts){pt.life-=dt;pt.x+=pt.vx*dt;pt.z+=pt.vz*dt;pt.y+=pt.vy*dt;pt.vy-=6*dt;pt.vx*=0.985f;pt.vz*=0.985f;}
  g_parts.erase(std::remove_if(g_parts.begin(),g_parts.end(),[](Particle&p){return p.life<=0;}),g_parts.end());
  for(auto&sk:g_skids)sk.life-=dt;
  g_skids.erase(std::remove_if(g_skids.begin(),g_skids.end(),[](Skid&s){return s.life<=0;}),g_skids.end());
  if(g_bannerT>0)g_bannerT-=dt;
}

// ---------------- car model (detailed lofted sports car) ----------------
static float g_camX=0,g_camY=8,g_camZ=0;
static void softQuad(float x,float y,float z,float w,float h,Col c,float a,bool billboard=true,float rotY=0){
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_SOFT.id);
  glColor4f(c.r,c.g,c.b,a);
  float rx,rz;
  if(billboard){float dx=g_camX-x,dz=g_camZ-z;float l=sqrtf(dx*dx+dz*dz)+1e-5f;rx=-dz/l;rz=dx/l;}
  else{rx=cosf(rotY);rz=-sinf(rotY);}
  glBegin(GL_QUADS);
  glTexCoord2f(0,1);glVertex3f(x-rx*w/2,y-h/2,z-rz*w/2);
  glTexCoord2f(1,1);glVertex3f(x+rx*w/2,y-h/2,z+rz*w/2);
  glTexCoord2f(1,0);glVertex3f(x+rx*w/2,y+h/2,z+rz*w/2);
  glTexCoord2f(0,0);glVertex3f(x-rx*w/2,y+h/2,z-rz*w/2);
  glEnd();glDisable(GL_TEXTURE_2D);
}
struct Section{float z,w,yb,yt;};
// lofted body shell through cross-sections; paint shading + clearcoat sheen band
static void loftBody(const Section* secs,int n,Col paint,bool glass){
  // cross-section profile: (xFactor, yFactor between yb..yt, normalX, normalY)
  static const float prof[11][4]={
    {-1.00f,0.16f,-1,0.1f},{-1.00f,0.55f,-1,0.35f},{-0.93f,0.88f,-0.8f,0.7f},
    {-0.58f,1.00f,-0.35f,1},{0.0f,1.04f,0,1},{0.58f,1.00f,0.35f,1},
    {0.93f,0.88f,0.8f,0.7f},{1.00f,0.55f,1,0.35f},{1.00f,0.16f,1,0.1f},
    {0.72f,0.0f,0.4f,-1},{-0.72f,0.0f,-0.4f,-1}};
  for(int s=0;s<n-1;s++){
    glBegin(GL_QUAD_STRIP);
    for(int p=0;p<=11;p++){
      int pi=p%11;
      for(int k=0;k<2;k++){
        const Section&sc=secs[s+k];
        float x=prof[pi][0]*sc.w;
        float y=sc.yb+(sc.yt-sc.yb)*prof[pi][1];
        float sh=lightShade(prof[pi][2],prof[pi][3],glass?0.25f:0.1f);
        if(glass){
          // sky reflection gradient on glass
          Col gc=mixc({0.03f,0.05f,0.09f},{0.28f,0.42f,0.58f},prof[pi][1]*0.8f);
          vcol(gc,0.75f+sh*0.35f);
        }else vcol(paint,sh);
        glVertex3f(x,y,sc.z);
      }
    }
    glEnd();
  }
  // end caps
  for(int e=0;e<2;e++){
    const Section&sc=secs[e?n-1:0];
    glBegin(GL_TRIANGLE_FAN);
    vcol(glass?Col{0.08f,0.12f,0.18f}:paint,glass?0.8f:lightShade(0,0.3f,e?1:-1));
    glVertex3f(0,(sc.yb+sc.yt)/2,sc.z);
    for(int p=0;p<=11;p++){int pi=p%11;
      glVertex3f(prof[pi][0]*sc.w,sc.yb+(sc.yt-sc.yb)*prof[pi][1],sc.z);}
    glEnd();
  }
  if(!glass){
    // clearcoat sheen: glossy highlight ribbons along shoulders
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    for(int side=-1;side<=1;side+=2){
      glBegin(GL_QUAD_STRIP);
      for(int s=0;s<n;s++){
        const Section&sc=secs[s];
        glColor4f(1,1,1,0.0f);glVertex3f(side*sc.w*0.995f,sc.yb+(sc.yt-sc.yb)*0.42f,sc.z);
        glColor4f(1,1,1,0.34f);glVertex3f(side*sc.w*0.95f,sc.yb+(sc.yt-sc.yb)*0.8f,sc.z);
      }
      glEnd();
    }
    // top sheen
    glBegin(GL_QUAD_STRIP);
    for(int s=0;s<n;s++){
      const Section&sc=secs[s];
      glColor4f(1,1,1,0.20f);glVertex3f(-sc.w*0.34f,sc.yt+0.015f,sc.z);
      glColor4f(1,1,1,0.02f);glVertex3f(sc.w*0.34f,sc.yt+0.015f,sc.z);
    }
    glEnd();
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  }
}
static void drawWheel(float x,float y,float z,float spin,float steer,bool front,float wScale=1.0f,float rScale=1.0f){
  glPushMatrix();glTranslatef(x,y,z);
  if(front)glRotatef(steer*27,0,1,0);
  glRotatef(spin*180/PI,1,0,0);
  float R=0.44f*rScale,Wd=0.36f*wScale;
  // tire with tread blocks
  cylX(0,0,0,R,Wd,{0.06f,0.06f,0.07f},24);
  for(int i=0;i<16;i++){
    float a=i*2*PI/16;
    glPushMatrix();glRotatef(a*180/PI,1,0,0);
    box(0,R-0.03f,0,Wd*0.9f,0.035f,0.15f,{0.09f,0.09f,0.1f});
    glPopMatrix();
  }
  // sidewalls + alloy rim + spokes + brake disc, both faces
  for(int s=-1;s<=1;s+=2){
    float fx=s*(Wd/2+0.005f);
    discX(fx,0,0,R*0.98f,{0.09f,0.09f,0.1f},24);
    discX(fx+s*0.012f,0,0,R*0.52f,{0.42f,0.44f,0.47f},20);   // brake disc
    box(fx+s*0.02f,R*0.28f,0,0.04f,0.16f,0.1f,{0.65f,0.14f,0.11f}); // caliper
    for(int i=0;i<5;i++){
      float a=i*2*PI/5;
      glPushMatrix();glTranslatef(fx+s*0.03f,0,0);glRotatef(a*180/PI,1,0,0);
      box(0,R*0.30f,0,0.04f,R*0.55f,0.08f,{0.45f,0.48f,0.52f});
      glPopMatrix();
    }
    discX(fx+s*0.045f,0,0,R*0.16f,{0.7f,0.72f,0.76f},16);  // hub
    // rim lip ring
    glBegin(GL_QUAD_STRIP);
    for(int i=0;i<=24;i++){float a=2*PI*i/24;
      vcol({0.66f,0.69f,0.74f},lightShade(0,cosf(a),sinf(a)));
      glVertex3f(fx+s*0.03f,R*0.58f*cosf(a),R*0.58f*sinf(a));
      glVertex3f(fx+s*0.03f,R*0.51f*cosf(a),R*0.51f*sinf(a));}
    glEnd();
  }
  glPopMatrix();
}
static void drawGlyphPlane(float x,float y,float z,float size,char ch,Col c,int side){
  int i=(unsigned char)ch-32;if(i<0||i>94)return;const Glyph&g=GLYPHS[i];if(!g.w)return;
  float s=size/44.0f,w=g.w*s,h=g.h*s;
  float u0=g_glyphX[i]/(float)FONT_ATLAS_W,v0=g_glyphY[i]/(float)FONT_ATLAS_H;
  float u1=(g_glyphX[i]+g.w)/(float)FONT_ATLAS_W,v1=(g_glyphY[i]+g.h)/(float)FONT_ATLAS_H;
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,g_fontTex);
  glColor4f(c.r,c.g,c.b,1);glBegin(GL_QUADS);
  float zz0=z-w/2*side,zz1=z+w/2*side;
  glTexCoord2f(u0,v1);glVertex3f(x,y-h/2,zz0);
  glTexCoord2f(u1,v1);glVertex3f(x,y-h/2,zz1);
  glTexCoord2f(u1,v0);glVertex3f(x,y+h/2,zz1);
  glTexCoord2f(u0,v0);glVertex3f(x,y+h/2,zz0);
  glEnd();glDisable(GL_TEXTURE_2D);
}
static void drawRearText(float cx,float cy,float z,float size,const char* t,Col c){
  char rev[32];int len=0;while(t[len]&&len<31)len++;
  for(int i=0;i<len;i++)rev[i]=t[len-1-i];rev[len]=0;t=rev;
  float total=0;for(const char*q=t;*q;q++){int i=(unsigned char)*q-32;if(i>=0&&i<95)total+=(GLYPHS[i].w+4)*size/44.0f;}
  float x=cx-total/2;
  for(const char*q=t;*q;q++){int i=(unsigned char)*q-32;if(i<0||i>94)continue;const Glyph&g=GLYPHS[i];
    float sc=size/44.0f,w=g.w*sc,h=g.h*sc;
    if(g.w){float u0=g_glyphX[i]/(float)FONT_ATLAS_W,v0=g_glyphY[i]/(float)FONT_ATLAS_H;
      float u1=(g_glyphX[i]+g.w)/(float)FONT_ATLAS_W,v1=(g_glyphY[i]+g.h)/(float)FONT_ATLAS_H;
      glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,g_fontTex);
      glColor4f(c.r,c.g,c.b,1);glBegin(GL_QUADS);
      glTexCoord2f(u0,v1);glVertex3f(x+w,cy-h/2,z);
      glTexCoord2f(u1,v1);glVertex3f(x,cy-h/2,z);
      glTexCoord2f(u1,v0);glVertex3f(x,cy+h/2,z);
      glTexCoord2f(u0,v0);glVertex3f(x+w,cy+h/2,z);
      glEnd();glDisable(GL_TEXTURE_2D);}
    x+=(g.w+4)*sc;}
}
static void drawCar(const Car&c,int number){
  // soft ground shadow (world space, before body transform)
  glPushMatrix();glTranslatef(c.x,c.y+0.045f,c.z);glRotatef(c.heading*180/PI,0,1,0);
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_SOFT.id);
  glColor4f(0,0,0,0.5f);glBegin(GL_QUADS);
  glTexCoord2f(0,0);glVertex3f(-1.7f,0,-3.1f);
  glTexCoord2f(1,0);glVertex3f(1.7f,0,-3.1f);
  glTexCoord2f(1,1);glVertex3f(1.7f,0,3.1f);
  glTexCoord2f(0,1);glVertex3f(-1.7f,0,3.1f);
  glEnd();glDisable(GL_TEXTURE_2D);
  glPopMatrix();

  glPushMatrix();
  glTranslatef(c.x,c.y+0.10f+c.susp,c.z);
  glRotatef(c.heading*180/PI,0,1,0);
  glRotatef(c.roll*180/PI,0,0,1);
  glRotatef(c.pitch*180/PI,1,0,0);
  if(c.spinT>0)glRotatef(sinf(g_time*22)*3.5f,0,0,1);
  Col paint=c.col;
  // main body loft: nose low -> hood -> rear deck
  static const Section body[]={
    {-2.48f,1.02f,0.26f,0.84f},{-2.30f,1.13f,0.20f,0.92f},{-1.60f,1.16f,0.17f,0.90f},
    {-0.55f,1.10f,0.17f,0.85f},{0.45f,1.06f,0.17f,0.81f},{1.25f,1.08f,0.17f,0.76f},
    {1.85f,1.05f,0.19f,0.67f},{2.32f,0.97f,0.24f,0.57f},{2.52f,0.80f,0.32f,0.50f}};
  loftBody(body,9,paint,false);
  // glass cabin loft
  static const Section cabin[]={
    {-1.42f,0.60f,0.82f,0.96f},{-0.98f,0.76f,0.80f,1.22f},{-0.25f,0.80f,0.80f,1.30f},
    {0.45f,0.78f,0.80f,1.26f},{1.05f,0.68f,0.78f,1.00f},{1.38f,0.52f,0.78f,0.84f}};
  loftBody(cabin,6,paint,true);
  // painted roof panel over glass
  static const Section roof[]={
    {-0.95f,0.58f,1.20f,1.255f},{-0.25f,0.62f,1.28f,1.315f},{0.45f,0.60f,1.24f,1.275f}};
  loftBody(roof,3,paint,false);
  // racing stripes over hood/roof/deck
  for(int s=-1;s<=1;s+=2){
    glBegin(GL_QUAD_STRIP);
    const Section* all=body;
    for(int i=0;i<9;i++){
      vcol({0.05f,0.06f,0.09f},1.0f);
      glVertex3f(s*0.17f-0.14f,all[i].yt+0.045f,all[i].z);
      glVertex3f(s*0.17f+0.14f,all[i].yt+0.045f,all[i].z);
    }
    glEnd();
  }
  // exposed engine under rear mesh (reference hypercar)
  box(0,0.86f,-1.78f,1.05f,0.16f,0.95f,{0.05f,0.05f,0.07f});
  for(int sd=-1;sd<=1;sd+=2){
    box(sd*0.30f,0.96f,-1.78f,0.34f,0.13f,0.78f,{0.45f,0.07f,0.08f}); // red cam covers
    box(sd*0.30f,1.035f,-1.78f,0.20f,0.04f,0.62f,{0.72f,0.74f,0.78f});
  }
  box(0,0.98f,-1.78f,0.22f,0.16f,0.55f,{0.18f,0.19f,0.22f});
  for(int i=0;i<5;i++)box(0,1.02f,-2.12f+i*0.17f,1.12f,0.035f,0.07f,{0.10f,0.11f,0.14f}); // mesh slats
  // side skirts + splitter + diffuser
  box(-1.10f,0.15f,0,0.12f,0.22f,3.1f,{0.07f,0.07f,0.09f});
  box(1.10f,0.15f,0,0.12f,0.22f,3.1f,{0.07f,0.07f,0.09f});
  box(0,0.13f,2.38f,1.8f,0.1f,0.38f,{0.07f,0.07f,0.09f});
  box(0,0.16f,-2.42f,1.85f,0.3f,0.35f,{0.07f,0.07f,0.09f});
  for(int i=-2;i<=2;i++)box(i*0.34f,0.12f,-2.55f,0.06f,0.3f,0.28f,{0.16f,0.16f,0.18f});
  // wheel arches (dark discs behind wheels)
  for(int a=0;a<2;a++)for(int s=-1;s<=1;s+=2)
    discX(s*1.08f,0.46f,a? -1.58f:1.58f,0.54f,{0.04f,0.04f,0.05f},20);
  // grille + intake + headlights
  box(0,0.40f,2.50f,1.05f,0.22f,0.07f,{0.05f,0.05f,0.07f});
  for(int i=0;i<4;i++)box(0,0.33f+i*0.05f,2.545f,0.95f,0.02f,0.02f,{0.5f,0.53f,0.57f});
  for(int s=-1;s<=1;s+=2){
    glPushMatrix();glTranslatef(s*0.66f,0.62f,2.44f);glRotatef(s*-14,0,1,0);
    box(0,0,0,0.52f,0.17f,0.1f,{0.75f,0.85f,0.95f});
    box(0,0.01f,0.055f,0.46f,0.06f,0.02f,{1,0.97f,0.8f});      // DRL strip
    sphere(-0.13f,-0.02f,0.05f,0.075f,{0.95f,0.98f,1});
    sphere(0.13f,-0.02f,0.05f,0.075f,{0.95f,0.98f,1});
    glPopMatrix();
    // mirrors
    box(s*0.9f,1.0f,0.95f,0.18f,0.04f,0.05f,paint);
    box(s*1.02f,1.03f,0.95f,0.07f,0.15f,0.24f,paint);
    box(s*1.06f,1.03f,0.95f,0.02f,0.12f,0.2f,{0.6f,0.75f,0.9f});
    // door handle + side intake
    box(s*1.03f,0.78f,-0.15f,0.03f,0.05f,0.34f,{0.1f,0.1f,0.12f});
    box(s*1.02f,0.52f,-0.95f,0.04f,0.3f,0.62f,{0.06f,0.06f,0.08f});
    // number roundel
    discX(s*1.035f,0.62f,0.35f,0.30f,{0.97f,0.97f,0.97f},20);
    drawGlyphPlane(s*1.045f,0.62f,0.35f,0.42f,(char)('0'+number),{0.08f,0.08f,0.1f},s);
    // quad exhausts (two per side)
    for(int e=0;e<2;e++){
      glPushMatrix();glTranslatef(s*(0.34f+e*0.32f),0.33f,-2.56f);glRotatef(90,0,1,0);
      cylX(0,0,0,0.10f,0.32f,{0.66f,0.69f,0.74f},14);
      discX(0.17f,0,0,0.075f,{0.04f,0.04f,0.05f},12);
      glPopMatrix();
    }
  }
  // full-width taillight bar (brighter when braking)
  float tb=c.braking?1.0f:0.55f;
  box(0,0.72f,-2.45f,1.72f,0.15f,0.07f,{0.95f*tb,0.08f*tb,0.1f*tb});
  box(0,0.72f,-2.49f,1.6f,0.05f,0.02f,{1,0.25f*tb,0.25f*tb});
  // number plate
  box(0,0.50f,-2.52f,0.86f,0.24f,0.045f,{0.96f,0.96f,0.94f});
  drawRearText(0,0.50f,-2.55f,0.20f,c.isPlayer?"PORAG 1":"PORAG",{0.06f,0.08f,0.16f});
  // huge rear wing on tall struts (reference hypercar)
  box(-0.58f,1.02f,-2.30f,0.10f,0.62f,0.34f,{0.07f,0.07f,0.09f});
  box(0.58f,1.02f,-2.30f,0.10f,0.62f,0.34f,{0.07f,0.07f,0.09f});
  glPushMatrix();glTranslatef(0,1.42f,-2.38f);glRotatef(-10,1,0,0);
  box(0,0,0,2.72f,0.075f,0.70f,{0.07f,0.07f,0.09f});
  box(0,0.055f,0.18f,2.72f,0.04f,0.30f,{0.16f,0.17f,0.20f});
  box(-1.36f,-0.02f,0,0.04f,0.38f,0.72f,{0.07f,0.07f,0.09f});
  box(1.36f,-0.02f,0,0.04f,0.38f,0.72f,{0.07f,0.07f,0.09f});
  glPopMatrix();
  // driver helmet + visor
  sphere(0,1.02f,0.3f,0.25f,{0.98f,0.8f,0.1f});
  box(0,1.05f,0.52f,0.38f,0.11f,0.1f,{0.06f,0.08f,0.12f});
  box(0,1.26f,0.3f,0.14f,0.04f,0.44f,paint);
  // wheels
  drawWheel(-1.04f,0.44f,1.58f,c.wheelSpin,c.steerVis,true,1.05f,1.0f);
  drawWheel(1.04f,0.44f,1.58f,c.wheelSpin,c.steerVis,true,1.05f,1.0f);
  drawWheel(-1.05f,0.47f,-1.58f,c.wheelSpin,0,false,1.45f,1.09f);
  drawWheel(1.05f,0.47f,-1.58f,c.wheelSpin,0,false,1.45f,1.09f);
  // nitro flames (layered additive cones)
  if(c.boosting){
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    for(int s=-1;s<=1;s+=2){
      float fl=1.5f+frand()*1.1f;
      softQuad(s*0.48f,0.34f,-2.7f-fl*0.4f,0.85f,0.85f,{1,0.5f,0.08f},0.75f);
      glBegin(GL_TRIANGLES);
      glColor4f(0.4f,0.7f,1,0.9f);
      glVertex3f(s*0.48f-0.14f,0.34f,-2.68f);glVertex3f(s*0.48f+0.14f,0.34f,-2.68f);
      glVertex3f(s*0.48f,0.34f,-2.68f-fl);
      glColor4f(1,0.85f,0.4f,0.85f);
      glVertex3f(s*0.48f-0.08f,0.34f,-2.68f);glVertex3f(s*0.48f+0.08f,0.34f,-2.68f);
      glVertex3f(s*0.48f,0.34f,-2.68f-fl*0.55f);
      glEnd();
    }
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  }
  if(c.crashT>0.4f)for(int i=0;i<3;i++){
    float a=g_time*6+i*2.1f;
    sphere(cosf(a)*1.1f,1.95f+sinf(g_time*9+i)*0.15f,sinf(a)*1.1f,0.17f,{1,0.85f,0.15f});
  }
  glPopMatrix();
  // headlight glow sprites
  float fx=sinf(c.heading),fz=cosf(c.heading),rx=fz,rz=-fx;
  glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
  for(int s=-1;s<=1;s+=2)
    softQuad(c.x+fx*2.55f+rx*s*0.66f,c.y+0.72f,c.z+fz*2.55f+rz*s*0.66f,0.9f,0.9f,{1,0.95f,0.75f},0.35f);
  softQuad(c.x-fx*2.65f,c.y+0.78f,c.z-fz*2.65f,2.5f,0.85f,{1,0.12f,0.12f},c.braking?0.5f:0.22f);
  glDepthMask(GL_TRUE);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}

// ---------------- environment ----------------
static void drawTree(float x,float y,float z,float s,int seed){
  cylY(x,y,z,0.34f*s,0.2f*s,2.6f*s,{0.36f,0.25f,0.16f},8);
  // branches
  for(int i=0;i<3;i++){
    float a=seed*1.3f+i*2.1f;
    glPushMatrix();glTranslatef(x,y+2.2f*s,z);glRotatef(cosf(a)*38,sinf(a),0,-cosf(a));
    cylY(0,0,0,0.13f*s,0.06f*s,1.7f*s,{0.36f,0.25f,0.16f},6);
    glPopMatrix();
  }
  Col greens[3]={{0.55f,0.95f,0.55f},{0.65f,1.05f,0.6f},{0.48f,0.88f,0.5f}};
  if(g_trackId==2){greens[0]={0.20f,0.38f,0.23f};greens[1]={0.25f,0.44f,0.26f};greens[2]={0.17f,0.34f,0.21f};}
  sphere(x,y+4.3f*s,z,2.15f*s,greens[seed%3],0.88f,true);
  sphere(x+1.25f*s,y+3.4f*s,z+0.5f*s,1.45f*s,greens[(seed+1)%3],0.9f,true);
  sphere(x-1.2f*s,y+3.6f*s,z-0.4f*s,1.35f*s,greens[(seed+2)%3],0.9f,true);
  sphere(x+0.3f*s,y+5.5f*s,z-0.3f*s,1.5f*s,greens[(seed+1)%3],0.9f,true);
}
static void drawPine(float x,float y,float z,float s){
  cylY(x,y,z,0.3f*s,0.18f*s,2.0f*s,{0.34f,0.23f,0.15f},8);
  cone(x,y+1.5f*s,z,2.0f*s,3.4f*s,{0.1f,0.38f,0.18f});
  cone(x,y+3.4f*s,z,1.55f*s,3.0f*s,{0.13f,0.45f,0.21f});
  cone(x,y+5.2f*s,z,1.05f*s,2.6f*s,{0.16f,0.52f,0.24f});
}
static void drawHouse(float x,float y,float z,float rot,Col wall){
  glPushMatrix();glTranslatef(x,y,z);glRotatef(rot,0,1,0);
  float Wd=8,Ht=4.6f,Dp=7;
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_BUILD.id);
  glBegin(GL_QUADS);
  quadTex(-Wd/2,0,Dp/2,Wd/2,0,Dp/2,Wd/2,Ht,Dp/2,-Wd/2,Ht,Dp/2,0,0,1.1f,0.8f,wall);
  quadTex(Wd/2,0,-Dp/2,-Wd/2,0,-Dp/2,-Wd/2,Ht,-Dp/2,Wd/2,Ht,-Dp/2,0,0,1.1f,0.8f,wall);
  quadTex(-Wd/2,0,-Dp/2,-Wd/2,0,Dp/2,-Wd/2,Ht,Dp/2,-Wd/2,Ht,-Dp/2,0,0,1.0f,0.8f,wall);
  quadTex(Wd/2,0,Dp/2,Wd/2,0,-Dp/2,Wd/2,Ht,-Dp/2,Wd/2,Ht,Dp/2,0,0,1.0f,0.8f,wall);
  glEnd();
  glBindTexture(GL_TEXTURE_2D,T_ROOF.id);
  glBegin(GL_QUADS);
  quadTex(-Wd/2-0.7f,Ht,-Dp/2-0.7f,0,Ht+2.7f,-Dp/2-0.7f,0,Ht+2.7f,Dp/2+0.7f,-Wd/2-0.7f,Ht,Dp/2+0.7f,0,0,2,2,{1,1,1});
  quadTex(0,Ht+2.7f,-Dp/2-0.7f,Wd/2+0.7f,Ht,-Dp/2-0.7f,Wd/2+0.7f,Ht,Dp/2+0.7f,0,Ht+2.7f,Dp/2+0.7f,0,0,2,2,{1,1,1});
  glEnd();glDisable(GL_TEXTURE_2D);
  glBegin(GL_TRIANGLES);
  quad3(-Wd/2,Ht,Dp/2,Wd/2,Ht,Dp/2,0,Ht+2.7f,Dp/2,0,Ht+2.7f,Dp/2,wall); // gable (degenerate quad ok)
  glEnd();
  box(0,0,Dp/2+0.06f,1.4f,2.8f,0.12f,{0.32f,0.18f,0.1f});
  box(2.6f,Ht+1.2f,-1.5f,0.8f,2.2f,0.8f,{0.6f,0.35f,0.28f}); // chimney
  glPopMatrix();
}
static void drawBillboard(float x,float y,float z,float rot,int kind){
  glPushMatrix();glTranslatef(x,y,z);glRotatef(rot,0,1,0);
  cylY(-3.4f,0,0,0.22f,0.22f,5.2f,{0.4f,0.42f,0.46f},8);
  cylY(3.4f,0,0,0.22f,0.22f,5.2f,{0.4f,0.42f,0.46f},8);
  box(0,4.6f,-0.18f,10.6f,5.0f,0.3f,{0.16f,0.17f,0.2f});
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_BOARD[kind%4].id);
  glBegin(GL_QUADS);
  quadTex(-5.1f,2.3f,0.0f,5.1f,2.3f,0.0f,5.1f,7.0f,0.0f,-5.1f,7.0f,0.0f,0,0,1,1,{1,1,1});
  glEnd();glDisable(GL_TEXTURE_2D);
  glPopMatrix();
}
static void drawStand(float x,float y,float z,float rot,int side){
  glPushMatrix();glTranslatef(x,y,z);glRotatef(rot,0,1,0);
  // stepped tiers with crowd texture on risers
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_CROWD.id);
  for(int row=0;row<5;row++){
    float ry=row*1.25f,rz=-row*1.7f*side;
    glBegin(GL_QUADS);
    // crowd riser facing track (+side direction)
    if(side>0)quadTex(-19,ry,rz+0.85f,19,ry,rz+0.85f,19,ry+1.25f,rz+0.85f,-19,ry+1.25f,rz+0.85f,0,0,7,0.55f,{1,1,1});
    else quadTex(19,ry,rz-0.85f,-19,ry,rz-0.85f,-19,ry+1.25f,rz-0.85f,19,ry+1.25f,rz-0.85f,0,0,7,0.55f,{1,1,1});
    glEnd();
    box(0,ry-0.15f,rz,38,0.3f,1.8f,{0.5f,0.53f,0.6f});
  }
  glDisable(GL_TEXTURE_2D);
  // roof on pillars + fascia banner
  for(int i=-2;i<=2;i++)cylY(i*8.5f,0,-7.5f*side,0.28f,0.28f,10.5f,{0.45f,0.48f,0.53f},8);
  glPushMatrix();glTranslatef(0,10.6f,-3.6f*side);glRotatef(side*9,1,0,0);
  box(0,0,0,40,0.35f,11,{0.75f,0.2f,0.16f});
  glPopMatrix();
  glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_BOARD[3].id);
  glBegin(GL_QUADS);
  if(side>0)quadTex(-19,8.6f,1.2f,19,8.6f,1.2f,19,10.2f,1.2f,-19,10.2f,1.2f,0,0,3,1,{1,1,1});
  else quadTex(19,8.6f,-1.2f,-19,8.6f,-1.2f,-19,10.2f,-1.2f,19,10.2f,-1.2f,0,0,3,1,{1,1,1});
  glEnd();glDisable(GL_TEXTURE_2D);
  glPopMatrix();
}
static GLuint g_staticList=0;
static int g_staticTrack=-1;
static void buildStaticScene(){
  if(g_staticList)glDeleteLists(g_staticList,1);
  g_staticList=glGenLists(1);
  glNewList(g_staticList,GL_COMPILE);
  int m=g_track.size();
  const bool mountain=(g_trackId==2);
  // far ground, textured grass to horizon
  glDisable(GL_FOG);
  if(!mountain){glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_GRASS.id);}
  glBegin(GL_QUADS);vcol(mountain?Col{0.34f,0.50f,0.59f}:Col{0.5f,0.85f,0.5f},1.0f);
  float gy=mountain?-17.0f:-1.4f;
  glTexCoord2f(0,0);glVertex3f(-900,gy,-900);
  glTexCoord2f(90,0);glVertex3f(900,gy,-900);
  glTexCoord2f(90,90);glVertex3f(900,gy,900);
  glTexCoord2f(0,90);glVertex3f(-900,gy,900);
  glEnd();glDisable(GL_TEXTURE_2D);glEnable(GL_FOG);
  if(mountain){ // sea sparkle streaks far below
    glBegin(GL_QUADS);
    for(int i=0;i<130;i++){
      float sx=-820+((i*197)%1640),sz=-820+((i*311)%1640);
      quad3(sx,-16.7f,sz,sx+26+((i*37)%50),-16.7f,sz,sx+26+((i*37)%50),-16.7f,sz+1.6f,sx,-16.7f,sz+1.6f,
            {0.85f,0.92f,0.97f},0.35f);
    }
    glEnd();
  }
  // mountains ring with snow caps
  for(int i=0;i<26;i++){
    float a=i*2*PI/26+0.12f;
    float dist=560+((i*73)%160);
    float mx=cosf(a)*dist,mz=sinf(a)*dist;
    float h=90+((i*47)%90),r=120+((i*31)%70);
    if(mountain){
      for(int layer=0;layer<2;layer++){
        float bx=mx+layer*r*0.35f,bz=mz+layer*r*0.2f,br=r*(layer?0.7f:1.0f),bh=(h+8)*(layer?0.72f:1.0f);
        Col mc=layer?Col{0.33f,0.44f,0.47f}:Col{0.28f,0.39f,0.44f};
        glBegin(GL_TRIANGLES);
        for(int k=0;k<14;k++){
          float a0=2*PI*k/14,a1=2*PI*(k+1)/14;
          float r0=br*(0.90f+((hash2(i*31+layer,k)%18)/100.0f));
          float r1=br*(0.90f+((hash2(i*31+layer,k+1)%18)/100.0f));
          float px=bx+((int)(hash2(i,k)%11)-5),pz=bz+((int)(hash2(k,i)%11)-5);
          vcol(mc,lightShade(cosf((a0+a1)/2),0.45f,sinf((a0+a1)/2)));
          glVertex3f(bx+r0*cosf(a0),-18,bz+r0*sinf(a0));
          glVertex3f(bx+r1*cosf(a1),-18,bz+r1*sinf(a1));
          glVertex3f(px,-18+bh,pz);
        }
        glEnd();
      }
    }else{
      cone(mx,-4,mz,r,h,{0.3f,0.38f,0.52f});
      cone(mx,-4+h*0.68f,mz,r*0.34f,h*0.34f,{0.94f,0.96f,1});
    }
  }
  // track ribbons
  for(int i=0;i<m;i+=2){
    Sample&a=g_track[i];Sample&b=g_track[(i+2)%m];
    float gw=ROAD_HALF+20;
    float gwL=mountain?ROAD_HALF+4.0f:gw; // screen-left apron stops at valley edge
    // grass apron with mow stripes
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_GRASS.id);
    Col gtint=mountain?((i/16)%2?Col{0.52f,0.66f,0.55f}:Col{0.46f,0.60f,0.50f}):((i/16)%2?Col{1.05f,1.08f,1.0f}:Col{0.88f,0.95f,0.88f});
    glBegin(GL_QUADS);
    quadTex(a.x-a.nx*gw,a.y-0.10f,a.z-a.nz*gw,a.x+a.nx*gwL,a.y-0.10f,a.z+a.nz*gwL,
            b.x+b.nx*gwL,b.y-0.10f,b.z+b.nz*gwL,b.x-b.nx*gw,b.y-0.10f,b.z-b.nz*gw,
            0,a.cum/9.0f,(gw+gwL)/9.0f,b.cum/9.0f,gtint);
    glEnd();glDisable(GL_TEXTURE_2D);
    // gravel runoff
    glBegin(GL_QUADS);
    Col gravel={0.62f,0.56f,0.46f};
    quad3(a.x-a.nx*(ROAD_HALF+2.6f),a.y-0.02f,a.z-a.nz*(ROAD_HALF+2.6f),a.x-a.nx*(ROAD_HALF+0.85f),a.y-0.02f,a.z-a.nz*(ROAD_HALF+0.85f),
          b.x-b.nx*(ROAD_HALF+0.85f),b.y-0.02f,b.z-b.nz*(ROAD_HALF+0.85f),b.x-b.nx*(ROAD_HALF+2.6f),b.y-0.02f,b.z-b.nz*(ROAD_HALF+2.6f),gravel);
    quad3(a.x+a.nx*(ROAD_HALF+0.85f),a.y-0.02f,a.z+a.nz*(ROAD_HALF+0.85f),a.x+a.nx*(ROAD_HALF+2.6f),a.y-0.02f,a.z+a.nz*(ROAD_HALF+2.6f),
          b.x+b.nx*(ROAD_HALF+2.6f),b.y-0.02f,b.z+b.nz*(ROAD_HALF+2.6f),b.x+b.nx*(ROAD_HALF+0.85f),b.y-0.02f,b.z+b.nz*(ROAD_HALF+0.85f),gravel);
    // red/white kerbs, slightly raised
    Col kerb=mountain?((i/4)%2?Col{0.82f,0.83f,0.84f}:Col{0.55f,0.56f,0.58f}):((i/4)%2?Col{0.94f,0.94f,0.94f}:Col{0.86f,0.16f,0.16f});
    quad3(a.x-a.nx*(ROAD_HALF+0.85f),a.y+0.045f,a.z-a.nz*(ROAD_HALF+0.85f),a.x-a.nx*ROAD_HALF,a.y+0.045f,a.z-a.nz*ROAD_HALF,
          b.x-b.nx*ROAD_HALF,b.y+0.045f,b.z-b.nz*ROAD_HALF,b.x-b.nx*(ROAD_HALF+0.85f),b.y+0.045f,b.z-b.nz*(ROAD_HALF+0.85f),kerb);
    quad3(a.x+a.nx*ROAD_HALF,a.y+0.045f,a.z+a.nz*ROAD_HALF,a.x+a.nx*(ROAD_HALF+0.85f),a.y+0.045f,a.z+a.nz*(ROAD_HALF+0.85f),
          b.x+b.nx*(ROAD_HALF+0.85f),b.y+0.045f,b.z+b.nz*(ROAD_HALF+0.85f),b.x+b.nx*ROAD_HALF,b.y+0.045f,b.z+b.nz*ROAD_HALF,kerb);
    glEnd();
    // asphalt
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_ASPHALT.id);
    glBegin(GL_QUADS);
    quadTex(a.x-a.nx*ROAD_HALF,a.y+0.02f,a.z-a.nz*ROAD_HALF,a.x+a.nx*ROAD_HALF,a.y+0.02f,a.z+a.nz*ROAD_HALF,
            b.x+b.nx*ROAD_HALF,b.y+0.02f,b.z+b.nz*ROAD_HALF,b.x-b.nx*ROAD_HALF,b.y+0.02f,b.z-b.nz*ROAD_HALF,
            0,a.cum/11.0f,(2*ROAD_HALF)/11.0f,b.cum/11.0f,mountain?Col{0.78f,0.86f,1.02f}:Col{1.35f,1.35f,1.42f});
    glEnd();glDisable(GL_TEXTURE_2D);
    // dark tire-polish strips where cars run
    glBegin(GL_QUADS);
    for(int s=-1;s<=1;s+=2){
      float c0=s*3.1f;
      quad3(a.x+a.nx*(c0-0.85f),a.y+0.032f,a.z+a.nz*(c0-0.85f),a.x+a.nx*(c0+0.85f),a.y+0.032f,a.z+a.nz*(c0+0.85f),
            b.x+b.nx*(c0+0.85f),b.y+0.032f,b.z+b.nz*(c0+0.85f),b.x+b.nx*(c0-0.85f),b.y+0.032f,b.z+b.nz*(c0-0.85f),
            {0.05f,0.05f,0.06f},0.34f);
    }
    // edge lines + center dashes
    Col line={0.96f,0.96f,0.96f};
    quad3(a.x-a.nx*(ROAD_HALF-0.32f),a.y+0.04f,a.z-a.nz*(ROAD_HALF-0.32f),a.x-a.nx*(ROAD_HALF-0.62f),a.y+0.04f,a.z-a.nz*(ROAD_HALF-0.62f),
          b.x-b.nx*(ROAD_HALF-0.62f),b.y+0.04f,b.z-b.nz*(ROAD_HALF-0.62f),b.x-b.nx*(ROAD_HALF-0.32f),b.y+0.04f,b.z-b.nz*(ROAD_HALF-0.32f),line);
    quad3(a.x+a.nx*(ROAD_HALF-0.62f),a.y+0.04f,a.z+a.nz*(ROAD_HALF-0.62f),a.x+a.nx*(ROAD_HALF-0.32f),a.y+0.04f,a.z+a.nz*(ROAD_HALF-0.32f),
          b.x+b.nx*(ROAD_HALF-0.32f),b.y+0.04f,b.z+b.nz*(ROAD_HALF-0.32f),b.x+b.nx*(ROAD_HALF-0.62f),b.y+0.04f,b.z+b.nz*(ROAD_HALF-0.62f),line);
    if((i/4)%2==0)
      quad3(a.x-a.nx*0.13f,a.y+0.04f,a.z-a.nz*0.2f,a.x+a.nx*0.13f,a.y+0.04f,a.z+a.nz*0.13f,
            b.x+b.nx*0.13f,b.y+0.04f,b.z+b.nz*0.13f,b.x-b.nx*0.13f,b.y+0.04f,b.z-b.nz*0.2f,{0.92f,0.92f,0.9f});
    glEnd();
    if(mountain){
      // wet reflective sheen: pale sky streaks along wheel lines + puddle patches
      glBegin(GL_QUADS);
      for(int sd=-1;sd<=1;sd+=2){
        float c0=sd*3.1f;
        quad3(a.x+a.nx*(c0-0.55f),a.y+0.045f,a.z+a.nz*(c0-0.55f),a.x+a.nx*(c0+0.55f),a.y+0.045f,a.z+a.nz*(c0+0.55f),
              b.x+b.nx*(c0+0.55f),b.y+0.045f,b.z+b.nz*(c0+0.55f),b.x+b.nx*(c0-0.55f),b.y+0.045f,b.z+b.nz*(c0-0.55f),
              {0.72f,0.82f,0.92f},0.12f);
      }
      if((i/6)%3==0){
        float pc=((i*29)%9)-4.0f;
        quad3(a.x+a.nx*(pc-1.5f),a.y+0.05f,a.z+a.nz*(pc-1.5f),a.x+a.nx*(pc+1.5f),a.y+0.05f,a.z+a.nz*(pc+1.5f),
              b.x+b.nx*(pc+1.5f),b.y+0.05f,b.z+b.nz*(pc+1.5f),b.x+b.nx*(pc-1.5f),b.y+0.05f,b.z+b.nz*(pc-1.5f),
              {0.80f,0.89f,0.97f},0.22f);
      }
      // rock cliff rising on screen-right (-normal), strata bands + ribs
      float h1=13+((i*37)%9),h2=13+(((i+2)*37)%9);
      Col rock=(i/4)%2?Col{0.44f,0.41f,0.38f}:Col{0.34f,0.33f,0.32f};
      quad3(a.x-a.nx*(ROAD_HALF+4.5f),a.y-0.3f,a.z-a.nz*(ROAD_HALF+4.5f),
            b.x-b.nx*(ROAD_HALF+4.5f),b.y-0.3f,b.z-b.nz*(ROAD_HALF+4.5f),
            b.x-b.nx*(ROAD_HALF+13),b.y+h2,b.z-b.nz*(ROAD_HALF+13),
            a.x-a.nx*(ROAD_HALF+13),a.y+h1,a.z-a.nz*(ROAD_HALF+13),rock);
      if(i%4==0) // dark rock rib
        quad3(a.x-a.nx*(ROAD_HALF+4.4f),a.y-0.2f,a.z-a.nz*(ROAD_HALF+4.4f),
              a.x-a.nx*(ROAD_HALF+5.4f),a.y-0.2f,a.z-a.nz*(ROAD_HALF+5.4f),
              a.x-a.nx*(ROAD_HALF+13.4f),a.y+h1+0.4f,a.z-a.nz*(ROAD_HALF+13.4f),
              a.x-a.nx*(ROAD_HALF+12.6f),a.y+h1+0.4f,a.z-a.nz*(ROAD_HALF+12.6f),{0.26f,0.25f,0.24f});
      quad3(a.x-a.nx*(ROAD_HALF+13),a.y+h1,a.z-a.nz*(ROAD_HALF+13),
            b.x-b.nx*(ROAD_HALF+13),b.y+h2,b.z-b.nz*(ROAD_HALF+13),
            b.x-b.nx*(ROAD_HALF+34),b.y+h2+7,b.z-b.nz*(ROAD_HALF+34),
            a.x-a.nx*(ROAD_HALF+34),a.y+h1+7,a.z-a.nz*(ROAD_HALF+34),{0.27f,0.39f,0.30f});
      // valley slope falling away on screen-left (+normal) toward the sea
      quad3(a.x+a.nx*(ROAD_HALF+3.6f),a.y-0.15f,a.z+a.nz*(ROAD_HALF+3.6f),
            b.x+b.nx*(ROAD_HALF+3.6f),b.y-0.15f,b.z+b.nz*(ROAD_HALF+3.6f),
            b.x+b.nx*(ROAD_HALF+38),b.y-19,b.z+b.nz*(ROAD_HALF+38),
            a.x+a.nx*(ROAD_HALF+38),a.y-19,a.z+a.nz*(ROAD_HALF+38),{0.30f,0.43f,0.34f});
      glEnd();
    }
    // guardrails both sides: posts + two metal ribbons
    for(int s=-1;s<=1;s+=2){
      float lat=s*(ROAD_HALF+3.1f);
      float ax=a.x+a.nx*lat,az=a.z+a.nz*lat,bx=b.x+b.nx*lat,bz=b.z+b.nz*lat;
      glBegin(GL_QUADS);
      Col rail={0.72f,0.75f,0.8f};
      quad3(ax,a.y+0.62f,az,bx,b.y+0.62f,bz,bx,b.y+0.88f,bz,ax,a.y+0.88f,az,rail);
      quad3(ax,a.y+0.34f,az,bx,b.y+0.34f,bz,bx,b.y+0.52f,bz,ax,a.y+0.52f,az,scalec(rail,0.85f));
      glEnd();
      if(i%8==0)box(ax,a.y,az,0.16f,0.9f,0.16f,{0.45f,0.47f,0.5f});
    }
  }
  // start/finish: checker line, gantry with banner, stands, cones
  {
    Sample&s=g_track[0];
    glPushMatrix();glTranslatef(s.x,s.y,s.z);glRotatef(atan2f(s.tx,s.tz)*180/PI,0,1,0);
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_CHECKER.id);
    glBegin(GL_QUADS);
    quadTex(-ROAD_HALF,0.055f,-0.8f,ROAD_HALF,0.055f,-0.8f,ROAD_HALF,0.055f,2.2f,-ROAD_HALF,0.055f,2.2f,
            0,0,3.5f,0.75f,{1,1,1});
    glEnd();glDisable(GL_TEXTURE_2D);
    // gantry truss
    for(int sd=-1;sd<=1;sd+=2){
      box(sd*(ROAD_HALF+1.8f),0,0,0.7f,9.2f,0.7f,{0.22f,0.24f,0.28f});
      box(sd*(ROAD_HALF+1.8f),0,1.4f,0.5f,9.2f,0.5f,{0.3f,0.32f,0.36f});
    }
    box(0,8.1f,0,(ROAD_HALF+1.8f)*2+0.8f,0.55f,0.55f,{0.22f,0.24f,0.28f});
    box(0,6.7f,0,(ROAD_HALF+1.8f)*2+0.8f,0.45f,0.45f,{0.3f,0.32f,0.36f});
    for(int i=0;i<16;i++){
      glPushMatrix();glTranslatef(-8.6f+i*1.15f,7.4f,0);glRotatef(i%2?38:-38,0,0,1);
      box(0,-0.75f,0,0.14f,1.6f,0.14f,{0.4f,0.42f,0.46f});glPopMatrix();
    }
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_BOARD[3].id);
    glBegin(GL_QUADS);
    quadTex(-7.6f,6.55f,0.42f,7.6f,6.55f,0.42f,7.6f,8.35f,0.42f,-7.6f,8.35f,0.42f,0,0,1,1,{1,1,1});
    quadTex(7.6f,6.55f,-0.42f,-7.6f,6.55f,-0.42f,-7.6f,8.35f,-0.42f,7.6f,8.35f,-0.42f,0,0,1,1,{1,1,1});
    glEnd();glDisable(GL_TEXTURE_2D);
    // start light housing on gantry
    box(0,5.9f,0.35f,3.4f,0.95f,0.4f,{0.08f,0.08f,0.1f});
    glPopMatrix();
    if(!mountain)for(int side=-1;side<=1;side+=2){
      float sx=s.x+s.nx*side*(ROAD_HALF+17),sz=s.z+s.nz*side*(ROAD_HALF+17);
      drawStand(sx,s.y-0.1f,sz,atan2f(s.tx,s.tz)*180/PI,side);
    }
    // cones along pit entry
    for(int i=0;i<8;i++){
      Sample&cs=g_track[(i*6)%m];
      float cx=cs.x+cs.nx*(ROAD_HALF+1.6f),cz=cs.z+cs.nz*(ROAD_HALF+1.6f);
      cone(cx,cs.y,cz,0.34f,0.85f,{0.96f,0.42f,0.08f});
      cylY(cx,cs.y+0.34f,cz,0.24f,0.19f,0.18f,{0.96f,0.96f,0.96f},10);
    }
  }
  // scenery placement
  Col walls[]={{0.98f,0.94f,0.86f},{0.9f,0.94f,0.99f},{0.99f,0.9f,0.84f},{0.92f,0.97f,0.9f}};
  for(int i=0;i<m;i+=7){
    Sample&s=g_track[i];
    float side=(i/7)%2?1:-1;
    float lat=side*(ROAD_HALF+15+((i*37)%17));
    float x=s.x+s.nx*lat,z=s.z+s.nz*lat;
    float rot=atan2f(s.tx,s.tz)*180/PI+(side>0?90:-90);
    if(mountain){
      // pines clinging to cliff top (right) and valley edge (left)
      float clat=ROAD_HALF+16+((i*31)%14);
      drawPine(s.x-s.nx*clat,s.y+11+((i*17)%6),s.z-s.nz*clat,1.0f+((i*13)%10)*0.09f);
      if(i%14==0)drawTree(s.x+s.nx*(ROAD_HALF+13),s.y-3.5f,s.z+s.nz*(ROAD_HALF+13),0.95f,i/7);
    }
    else if(i%77==0)drawHouse(x,s.y-0.15f,z,rot,walls[(i/77)%4]);
    else if(i%49==0)drawBillboard(x,s.y-0.1f,z,rot,(i/49)%4);
    else if(i%21==0)drawPine(x,s.y-0.1f,z,0.95f+((i*13)%10)*0.08f);
    else drawTree(x,s.y-0.1f,z,0.85f+((i*13)%10)*0.09f,i/7);
    // second row trees farther out
    if(i%14==0&&!mountain){
      float lat2=-side*(ROAD_HALF+26+((i*23)%20));
      drawTree(s.x+s.nx*lat2,s.y-0.2f,s.z+s.nz*lat2,1.15f+((i*7)%8)*0.1f,i/14+3);
    }
    // tire stacks at corners
    if(s.curve>0.15f&&i%14==0){
      float tx2=s.x+s.nx*side*(ROAD_HALF+2.0f),tz2=s.z+s.nz*side*(ROAD_HALF+2.0f);
      cylY(tx2,s.y,tz2,0.62f,0.62f,0.5f,{0.88f,0.18f,0.18f},14);
      cylY(tx2,s.y+0.5f,tz2,0.62f,0.62f,0.5f,{0.95f,0.95f,0.95f},14);
      cylY(tx2,s.y+1.0f,tz2,0.62f,0.62f,0.5f,{0.88f,0.18f,0.18f},14);
    }
    // lamp posts (mountain: frequent, sea side, like the reference)
    if(mountain?(i%28==0):(i%56==0)){
      float lside=mountain?1.0f:side;
      float lx=s.x+s.nx*lside*(ROAD_HALF+4.2f),lz=s.z+s.nz*lside*(ROAD_HALF+4.2f);
      cylY(lx,s.y,lz,0.14f,0.1f,7.2f,{0.35f,0.37f,0.4f},8);
      glPushMatrix();glTranslatef(lx,s.y+7.2f,lz);glRotatef(atan2f(s.nx*-lside,s.nz*-lside)*180/PI,0,1,0);
      box(0,0,1.3f,0.14f,0.14f,2.8f,{0.35f,0.37f,0.4f});
      box(0,-0.12f,2.6f,0.55f,0.18f,1.1f,{0.2f,0.2f,0.24f});
      box(0,-0.24f,2.6f,0.42f,0.05f,0.9f,{1,0.95f,0.75f});
      sphere(0,-0.42f,2.6f,0.30f,{1,0.93f,0.70f});
      glPopMatrix();
    }
  }
  glEndList();
  g_staticTrack=g_trackId;
}
static void drawChicken(float x,float y,float z,float heading){
  glPushMatrix();glTranslatef(x,y+0.5f+sinf(g_time*14)*0.07f,z);glRotatef(heading*180/PI,0,1,0);
  sphere(0,0,0,0.44f,{1,1,1},0.92f);
  sphere(0,0.42f,0.44f,0.27f,{1,1,1});
  cone(0,0.4f,0.66f,0.13f,0.32f,{1,0.6f,0.1f});
  sphere(0,0.72f,0.42f,0.15f,{0.95f,0.15f,0.15f});
  sphere(-0.16f,0.5f,0.6f,0.055f,{0.05f,0.05f,0.05f});
  sphere(0.16f,0.5f,0.6f,0.055f,{0.05f,0.05f,0.05f});
  for(int s=-1;s<=1;s+=2){
    glPushMatrix();glTranslatef(s*0.42f,0.08f,0);glRotatef(s*(28+sinf(g_time*16)*22),0,0,1);
    sphere(0,0,0,0.3f,{0.94f,0.94f,0.96f},0.55f);
    glPopMatrix();
    cylY(s*0.16f,-0.62f,0,0.035f,0.035f,0.34f,{1,0.65f,0.12f},6);
  }
  box(0,0.22f,-0.48f,0.36f,0.44f,0.14f,{0.92f,0.92f,0.95f});
  glPopMatrix();
}
static void drawSky(){
  const bool mountain=(g_trackId==2);
  glDisable(GL_FOG);glDepthMask(GL_FALSE);
  // gradient dome (cylinder around camera)
  const int n=28;
  glBegin(GL_QUAD_STRIP);
  for(int i=0;i<=n;i++){
    float a=2*PI*i/n;
    float x=g_camX+cosf(a)*820,z=g_camZ+sinf(a)*820;
    if(mountain)glColor3f(0.76f,0.81f,0.85f);else glColor3f(0.78f,0.87f,0.96f);
    glVertex3f(x,g_camY-60,z);
    if(mountain)glColor3f(0.52f,0.60f,0.68f);else glColor3f(0.24f,0.52f,0.9f);
    glVertex3f(x,g_camY+420,z);
  }
  glEnd();
  glBegin(GL_TRIANGLE_FAN);if(mountain)glColor3f(0.52f,0.60f,0.68f);else glColor3f(0.24f,0.52f,0.9f);
  glVertex3f(g_camX,g_camY+420,g_camZ);
  for(int i=0;i<=n;i++){float a=2*PI*i/n;
    glVertex3f(g_camX+cosf(a)*820,g_camY+420,g_camZ+sinf(a)*820);}
  glEnd();
  // sun glow + disc
  float sx=g_camX+SUNX*760,sy=g_camY+SUNY*760,sz=g_camZ+SUNZ*760;
  glBlendFunc(GL_SRC_ALPHA,GL_ONE);
  softQuad(sx,sy,sz,340,340,{1,0.9f,0.6f},mountain?0.18f:0.55f);
  softQuad(sx,sy,sz,130,130,{1,0.97f,0.85f},mountain?0.30f:0.95f);
  glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  // clouds: soft sprite clusters
  for(int i=0;i<11;i++){
    float cx=-520+i*105+sinf(g_time*0.7f+i*2.2f)*6;
    float cz=-480+((i*173)%880),cy=125+((i*37)%45);
    float drift=fmodf(g_time*1.6f+i*90,1100)-550;
    cx=drift;
    Col cloudC=mountain?Col{0.82f,0.85f,0.88f}:Col{1,1,1};
    softQuad(cx,cy,cz,150,42,cloudC,mountain?0.65f:0.5f);
    softQuad(cx+34,cy+7,cz,95,34,cloudC,mountain?0.6f:0.45f);
    softQuad(cx-38,cy+5,cz,85,30,cloudC,mountain?0.55f:0.4f);
  }
  glDepthMask(GL_TRUE);glEnable(GL_FOG);
}
static void drawScene(){
  if(g_staticTrack!=g_trackId)buildStaticScene();
  if(g_trackId==2)glClearColor(0.74f,0.79f,0.83f,1);else glClearColor(0.72f,0.83f,0.94f,1);
  glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  drawSky();
  glCallList(g_staticList);
  int m=g_track.size();
  // skid marks
  glBegin(GL_QUADS);
  for(auto&sk:g_skids){
    float a=clampf(sk.life/14.0f,0,1)*0.55f;
    float dx=sk.x2-sk.x1,dz=sk.z2-sk.z1;float l=sqrtf(dx*dx+dz*dz)+1e-5f;
    float px=-dz/l*0.17f,pz=dx/l*0.17f;
    glColor4f(0.04f,0.04f,0.05f,a);
    glVertex3f(sk.x1-px,sk.y1,sk.z1-pz);glVertex3f(sk.x1+px,sk.y1,sk.z1+pz);
    glVertex3f(sk.x2+px,sk.y2,sk.z2+pz);glVertex3f(sk.x2-px,sk.y2,sk.z2-pz);
  }
  glEnd();
  // items
  for(auto&it:g_items){if(it.cool>0)continue;
    Sample&s=g_track[it.idx%m];
    float x=s.x+s.nx*it.lat,z=s.z+s.nz*it.lat;
    if(it.type==0){
      for(int k=0;k<4;k++){float a=k*PI/2+g_time*0.6f;
        glPushMatrix();glTranslatef(x,s.y+0.14f,z);glRotatef(a*180/PI,0,1,0);glRotatef(-24,0,0,1);
        box(0.5f,0,0,1.0f,0.13f,0.32f,{1,0.84f,0.1f});glPopMatrix();}
      sphere(x,s.y+0.3f,z,0.25f,{1,0.9f,0.25f});
      glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
      softQuad(x,s.y+0.7f,z,2.2f,2.2f,{1,0.85f,0.2f},0.22f+0.1f*sinf(g_time*5));
      glDepthMask(GL_TRUE);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }else{
      glColor4f(0.04f,0.04f,0.08f,0.92f);glBegin(GL_TRIANGLE_FAN);
      glVertex3f(x,s.y+0.065f,z);
      for(int k=0;k<=16;k++){float a=2*PI*k/16;
        float rr=1.75f+0.35f*sinf(a*3+it.idx);
        glVertex3f(x+cosf(a)*rr,s.y+0.065f,z+sinf(a)*rr);}
      glEnd();
      glBlendFunc(GL_SRC_ALPHA,GL_ONE);glDepthMask(GL_FALSE);
      softQuad(x+0.4f,s.y+0.22f,z+0.3f,1.7f,0.7f,{0.45f,0.55f,0.95f},0.35f);
      glDepthMask(GL_TRUE);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }
  }
  for(auto&ch:g_chickens){
    Sample&s=g_track[ch.idx%m];
    float lat=sinf(g_time*0.55f+ch.phase)*(ROAD_HALF+3);
    float dir=cosf(g_time*0.55f+ch.phase)>0?1:-1;
    drawChicken(s.x+s.nx*lat,s.y,s.z+s.nz*lat,atan2f(s.nx*dir,s.nz*dir));
  }
  for(size_t i=0;i<g_cars.size();i++){if(g_state==MENU&&i>0)continue;drawCar(g_cars[i],(int)i+1);}
  // particles (soft sprites)
  glDepthMask(GL_FALSE);
  for(auto&p:g_parts){
    float t=p.life/p.maxLife;
    float sz=p.size*(1+(1-t)*p.grow*2.2f);
    if(p.additive)glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    else glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    softQuad(p.x,p.y,p.z,sz,sz,p.c,(p.additive?0.8f:0.42f)*t);
  }
  glDepthMask(GL_TRUE);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}

// ---------------- HUD / UI ----------------
static int W=1280,H=720;
static void roundedPanel(float x,float y,float w,float h,float rad,float r,float g,float b,float a){
  glColor4f(r,g,b,a);
  glBegin(GL_QUADS);
  glVertex2f(x+rad,y);glVertex2f(x+w-rad,y);glVertex2f(x+w-rad,y+h);glVertex2f(x+rad,y+h);
  glVertex2f(x,y+rad);glVertex2f(x+rad,y+rad);glVertex2f(x+rad,y+h-rad);glVertex2f(x,y+h-rad);
  glVertex2f(x+w-rad,y+rad);glVertex2f(x+w,y+rad);glVertex2f(x+w,y+h-rad);glVertex2f(x+w-rad,y+h-rad);
  glEnd();
  const int n=8;
  float corners[4][2]={{x+rad,y+rad},{x+w-rad,y+rad},{x+w-rad,y+h-rad},{x+rad,y+h-rad}};
  float starts[4]={PI,1.5f*PI,0,0.5f*PI};
  for(int cI=0;cI<4;cI++){
    glBegin(GL_TRIANGLE_FAN);glVertex2f(corners[cI][0],corners[cI][1]);
    for(int i=0;i<=n;i++){float t=starts[cI]+(PI/2)*i/n;
      glVertex2f(corners[cI][0]+cosf(t)*rad,corners[cI][1]+sinf(t)*rad);}
    glEnd();
  }
  // subtle top highlight line
  glColor4f(1,1,1,a*0.35f);glBegin(GL_QUADS);
  glVertex2f(x+rad,y+1);glVertex2f(x+w-rad,y+1);glVertex2f(x+w-rad,y+2.5f);glVertex2f(x+rad,y+2.5f);
  glEnd();
}
static std::string fmtTime(float t){
  if(t<0)return "--:--.-";
  int mi=(int)(t/60),se=(int)t%60,de=(int)((t-(int)t)*10);
  char b[32];snprintf(b,sizeof b,"%d:%02d.%d",mi,se,de);return b;
}
static const char* posSuffix(int p){return p==1?"ST":p==2?"ND":p==3?"RD":"TH";}
static void begin2D(){
  glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
  glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
  glDisable(GL_DEPTH_TEST);glDisable(GL_FOG);
  glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}
static void end2D(){
  glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);glEnable(GL_FOG);
  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
}
static void drawHUD(){
  begin2D();
  Car&p=g_cars[0];
  char buf[160];
  // position + lap, top-left glass panel
  roundedPanel(18,16,262,142,16,0.04f,0.06f,0.09f,0.55f);
  snprintf(buf,sizeof buf,"%d",p.position);
  drawTextShadow(36,26,64,buf,1,0.88f,0.25f);
  float pw=textW(buf,64);
  drawTextShadow(40+pw,30,26,posSuffix(p.position),1,0.88f,0.25f);
  drawTextShadow(150,34,24,"/ 8",0.85f,0.9f,0.95f);
  snprintf(buf,sizeof buf,"LAP %d / %d",(int)clampf(p.lap,1,TOTAL_LAPS),TOTAL_LAPS);
  drawTextShadow(38,92,26,buf,1,1,1);
  snprintf(buf,sizeof buf,"MODE: %s",modeName());
  drawTextShadow(38,120,20,buf,0.55f,1,0.75f);
  // lap progress dots
  for(int i=0;i<TOTAL_LAPS;i++){
    float cx=196+i*26,cy=104;
    glColor4f(1,1,1,i<p.lap-1?0.95f:0.3f);
    glBegin(GL_TRIANGLE_FAN);glVertex2f(cx,cy);
    for(int k=0;k<=14;k++){float a=2*PI*k/14;glVertex2f(cx+cosf(a)*8,cy+sinf(a)*8);}glEnd();
  }
  // time top-center
  roundedPanel(W/2-158,16,316,76,16,0.04f,0.06f,0.09f,0.55f);
  drawTextCShadow(W/2,24,32,"TIME  "+fmtTime(g_raceTime),1,1,1);
  drawTextC(W/2,60,20,"BEST  "+fmtTime(p.bestLap),0.7f,1,0.85f);
  // leaderboard right
  roundedPanel(W-262,16,244,224,16,0.04f,0.06f,0.09f,0.55f);
  std::vector<Car*> order;for(auto&c:g_cars)order.push_back(&c);
  std::sort(order.begin(),order.end(),[](Car*a,Car*b){return a->position<b->position;});
  for(int i=0;i<8;i++){
    float y=28+i*26;
    if(order[i]->isPlayer)roundedPanel(W-254,y-3,228,25,8,0.02f,0.5f,0.34f,0.8f);
    glColor3f(order[i]->col.r,order[i]->col.g,order[i]->col.b);
    glBegin(GL_QUADS);
    glVertex2f(W-246,y+3);glVertex2f(W-232,y+3);glVertex2f(W-232,y+17);glVertex2f(W-246,y+17);
    glEnd();
    snprintf(buf,sizeof buf,"%d  %s",i+1,order[i]->name.c_str());
    drawText(W-224,y,19,buf,1,1,1);
  }
  // speedometer dial bottom-right
  float scx=W-150,scy=H-118,sr=92;
  roundedPanel(W-272,H-232,254,216,20,0.04f,0.06f,0.09f,0.55f);
  int kmh=(int)fabsf(p.speed*3.6f);
  float frac=clampf(kmh/220.0f,0,1);
  // dial arc background + colored arc
  auto arc=[&](float f0,float f1,float r0,float r1,float cr,float cg,float cb,float a){
    glColor4f(cr,cg,cb,a);glBegin(GL_QUAD_STRIP);
    int steps=40;
    for(int i=0;i<=steps;i++){
      float f=lerpf(f0,f1,i/(float)steps);
      float ang=(135+f*270)*PI/180.0f;
      glVertex2f(scx+cosf(ang)*r0,scy+sinf(ang)*r0);
      glVertex2f(scx+cosf(ang)*r1,scy+sinf(ang)*r1);
    }
    glEnd();
  };
  arc(0,1,sr-13,sr,1,1,1,0.18f);
  Col arcCol=frac<0.55f?Col{0.2f,0.85f,0.55f}:(frac<0.8f?Col{1,0.8f,0.2f}:Col{1,0.3f,0.2f});
  arc(0,frac,sr-13,sr,arcCol.r,arcCol.g,arcCol.b,0.95f);
  // ticks + numbers
  for(int v=0;v<=220;v+=20){
    float ang=(135+v/220.0f*270)*PI/180.0f;
    float x0=scx+cosf(ang)*(sr-20),y0=scy+sinf(ang)*(sr-20);
    float x1=scx+cosf(ang)*(sr-15),y1=scy+sinf(ang)*(sr-15);
    glColor4f(1,1,1,0.8f);glLineWidth(2);glBegin(GL_LINES);glVertex2f(x0,y0);glVertex2f(x1,y1);glEnd();glLineWidth(1);
    if(v%40==0){
      snprintf(buf,sizeof buf,"%d",v);
      drawTextC(scx+cosf(ang)*(sr-34),scy+sinf(ang)*(sr-34)-8,14,buf,0.85f,0.9f,0.95f);
    }
  }
  // needle
  float nang=(135+frac*270)*PI/180.0f;
  glColor4f(1,0.25f,0.2f,1);glBegin(GL_TRIANGLES);
  glVertex2f(scx+cosf(nang+PI/2)*5,scy+sinf(nang+PI/2)*5);
  glVertex2f(scx+cosf(nang-PI/2)*5,scy+sinf(nang-PI/2)*5);
  glVertex2f(scx+cosf(nang)*(sr-24),scy+sinf(nang)*(sr-24));
  glEnd();
  glColor3f(0.9f,0.92f,0.95f);glBegin(GL_TRIANGLE_FAN);glVertex2f(scx,scy);
  for(int k=0;k<=16;k++){float a=2*PI*k/16;glVertex2f(scx+cosf(a)*9,scy+sinf(a)*9);}glEnd();
  snprintf(buf,sizeof buf,"%d",kmh);
  drawTextCShadow(scx,scy+22,40,buf,1,1,1);
  drawTextC(scx,scy+64,16,"KM/H",0.75f,0.85f,0.95f);
  // nitro bar under dial panel
  roundedPanel(W-272,H-44,254,28,12,0.04f,0.06f,0.09f,0.6f);
  float nw=238*p.nitro/100.0f;
  if(nw>4)roundedPanel(W-264,H-38,nw,16,8,p.boosting?1:0.1f,p.boosting?0.5f:0.65f,1,0.95f);
  drawTextC(W-145,H-41,17,"NITRO",1,1,1);
  // minimap bottom-left
  float mx=30,my=H-212,ms=176;
  roundedPanel(mx-12,my-12,ms+24,ms+24,18,0.04f,0.06f,0.09f,0.55f);
  float minx=1e9,maxx=-1e9,minz=1e9,maxz=-1e9;
  for(auto&s:g_track){minx=std::min(minx,s.x);maxx=std::max(maxx,s.x);minz=std::min(minz,s.z);maxz=std::max(maxz,s.z);}
  auto mapX=[&](float x){return mx+(x-minx)/(maxx-minx)*ms;};
  auto mapY=[&](float z){return my+(z-minz)/(maxz-minz)*ms;};
  glColor4f(0,0,0,0.55f);glLineWidth(9);glBegin(GL_LINE_LOOP);
  for(size_t i=0;i<g_track.size();i+=5)glVertex2f(mapX(g_track[i].x),mapY(g_track[i].z));
  glEnd();
  glColor4f(0.92f,0.94f,0.97f,0.95f);glLineWidth(5);glBegin(GL_LINE_LOOP);
  for(size_t i=0;i<g_track.size();i+=5)glVertex2f(mapX(g_track[i].x),mapY(g_track[i].z));
  glEnd();glLineWidth(1);
  // start marker
  glColor3f(1,0.85f,0.2f);
  glBegin(GL_QUADS);
  float sx0=mapX(g_track[0].x),sy0=mapY(g_track[0].z);
  glVertex2f(sx0-5,sy0-5);glVertex2f(sx0+5,sy0-5);glVertex2f(sx0+5,sy0+5);glVertex2f(sx0-5,sy0+5);
  glEnd();
  for(auto&c:g_cars){
    float px=mapX(c.x),py=mapY(c.z),r=c.isPlayer?7:5;
    glColor4f(0,0,0,0.6f);glBegin(GL_TRIANGLE_FAN);glVertex2f(px,py);
    for(int k=0;k<=14;k++){float a=2*PI*k/14;glVertex2f(px+cosf(a)*(r+2),py+sinf(a)*(r+2));}glEnd();
    if(c.isPlayer)glColor3f(0.15f,1,0.5f);
    else glColor3f(c.col.r,c.col.g,c.col.b);
    glBegin(GL_TRIANGLE_FAN);glVertex2f(px,py);
    for(int k=0;k<=14;k++){float a=2*PI*k/14;glVertex2f(px+cosf(a)*r,py+sinf(a)*r);}glEnd();
  }
  // countdown / banner
  if(g_state==COUNTDOWN){
    int n=(int)ceilf(g_countT-0.6f);
    roundedPanel(W/2-330,H/2-196,660,300,26,0.03f,0.05f,0.08f,0.5f);
    // start lights in housing
    roundedPanel(W/2-128,H/2-172,256,84,20,0.05f,0.05f,0.07f,0.92f);
    for(int i=0;i<3;i++){
      float cx=W/2-76+i*76,cy=H/2-130;
      bool on=(3-n)>=i;
      if(on){ // glow
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_SOFT.id);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE);glColor4f(1,0.15f,0.1f,0.55f);
        glBegin(GL_QUADS);
        glTexCoord2f(0,1);glVertex2f(cx-52,cy-52);
        glTexCoord2f(1,1);glVertex2f(cx+52,cy-52);
        glTexCoord2f(1,0);glVertex2f(cx+52,cy+52);
        glTexCoord2f(0,0);glVertex2f(cx-52,cy+52);
        glEnd();glDisable(GL_TEXTURE_2D);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
      }
      glColor3f(on?0.96f:0.28f,on?0.14f:0.1f,0.12f);
      glBegin(GL_TRIANGLE_FAN);glVertex2f(cx,cy);
      for(int k=0;k<=22;k++){float a=2*PI*k/22;glVertex2f(cx+cosf(a)*30,cy+sinf(a)*30);}glEnd();
      glColor4f(1,1,1,on?0.5f:0.12f);
      glBegin(GL_TRIANGLE_FAN);glVertex2f(cx-10,cy-12);
      for(int k=0;k<=14;k++){float a=2*PI*k/14;glVertex2f(cx-10+cosf(a)*10,cy-12+sinf(a)*10);}glEnd();
    }
    if(n>=1){snprintf(buf,sizeof buf,"%d",n);drawTextCShadow(W/2,H/2-74,110,buf,1,0.86f,0.22f);}
    drawTextCShadow(W/2,H/2+52,27,"GET READY... WATCH FOR BANANAS AND CHICKENS!",1,1,1);
  }else if(g_bannerT>0&&!g_banner.empty()){
    float bw=textW(g_banner,42)+56;
    roundedPanel(W/2-bw/2,104,bw,64,18,0.03f,0.05f,0.08f,0.55f);
    drawTextCShadow(W/2,114,42,g_banner,1,0.9f,0.3f);
  }
  if(p.offroad&&g_state==RACE){
    roundedPanel(W/2-150,H-92,300,48,14,0.25f,0.08f,0.03f,0.6f);
    drawTextCShadow(W/2,H-82,28,"OFF ROAD! SLOW!",1,0.62f,0.35f);
  }
  // speed vignette lines at nitro / high speed
  float spdF=clampf((fabsf(p.speed)-24)/16.0f,0,1)+(p.boosting?0.5f:0);
  if(spdF>0.05f&&g_state==RACE){
    glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,T_SOFT.id);
    glColor4f(0,0,0,0.30f*clampf(spdF,0,1));
    auto corner=[&](float x,float y){
      glBegin(GL_QUADS);
      glTexCoord2f(0,1);glVertex2f(x-320,y-320);
      glTexCoord2f(1,1);glVertex2f(x+320,y-320);
      glTexCoord2f(1,0);glVertex2f(x+320,y+320);
      glTexCoord2f(0,0);glVertex2f(x-320,y+320);
      glEnd();
    };
    corner(0,0);corner(W,0);corner(0,H);corner(W,H);
    glDisable(GL_TEXTURE_2D);
  }
  drawTextShadow(20,H-32,17,"WASD DRIVE   SHIFT NITRO   SPACE DRIFT   H HORN   C CAMERA   R RESET   P PAUSE",0.92f,0.95f,0.95f);
  end2D();
}
static void drawMenuOrFinish(){
  begin2D();
  char buf[200];
  if(g_state==MENU){
    // top title block with gradient band
    glBegin(GL_QUADS);
    glColor4f(0.02f,0.1f,0.16f,0.62f);glVertex2f(0,0);glVertex2f(W,0);
    glColor4f(0.02f,0.1f,0.16f,0.0f);glVertex2f(W,240);glVertex2f(0,240);
    glEnd();
    drawTextCShadow(W/2,26,86,"PORAG CAR RACE",1,0.88f,0.24f);
    drawTextCShadow(W/2,124,27,"FUNNY 3D RACING  -  8 CARS  -  BANANAS  -  CHICKENS  -  NITRO!",1,1,1);
    // bottom glass menu card
    roundedPanel(W/2-380,H-316,760,298,24,0.03f,0.06f,0.1f,0.50f);
    float pulse=0.75f+0.25f*sinf(g_time*4);
    drawTextCShadow(W/2,H-296,44,"ENTER  -  START RACE",0.45f*pulse+0.3f,1,0.62f);
    snprintf(buf,sizeof buf,"M  -  MODE:  <  %s  >%s",modeName(),g_mode==1?"  (SOJA RASTA)":"  (WINDING)");
    drawTextCShadow(W/2,H-246,32,buf,0.55f,1,0.75f);
    snprintf(buf,sizeof buf,"D  -  DIFFICULTY:  %s",g_diff==0?"EASY":g_diff==1?"NORMAL":"HARD");
    drawTextCShadow(W/2,H-206,30,buf,1,0.9f,0.45f);
    if(g_mode==1)snprintf(buf,sizeof buf,"T  -  TRACK:  STRAIGHT HIGHWAY");
    else snprintf(buf,sizeof buf,"T  -  TRACK:  %s",trackName(g_trackId));
    drawTextCShadow(W/2,H-168,30,buf,1,1,1);
    drawTextC(W/2,H-120,23,"WASD / ARROWS DRIVE     SHIFT NITRO     SPACE DRIFT",0.88f,0.93f,1);
    drawTextC(W/2,H-92,23,"H HORN     C CAMERA     R RESET     P PAUSE     ESC QUIT",0.88f,0.93f,1);
    drawTextCShadow(W/2,H-56,24,"3 LAPS - BEAT TURBO TUKTU AND BANANA BABLU!",1,0.84f,0.5f);
    drawText(W-150,H-34,17,"v1.3.0",1,1,1,0.75f);
  }else if(g_state==FINISH){
    Car&p=g_cars[0];
    roundedPanel(W/2-390,52,780,596,26,0.03f,0.06f,0.1f,0.68f);
    drawTextCShadow(W/2,88,58,"RACE FINISHED!",1,0.88f,0.24f);
    snprintf(buf,sizeof buf,"YOU ARE %d%s!   (%s MODE)",p.position,posSuffix(p.position),modeName());
    drawTextCShadow(W/2,158,46,buf,p.position==1?0.5f:1,p.position==1?1:0.85f,0.5f);
    // podium blocks for top 3
    std::vector<Car*> order;for(auto&c:g_cars)order.push_back(&c);
    std::sort(order.begin(),order.end(),[](Car*a,Car*b){return a->position<b->position;});
    float podX[3]={W/2-150,W/2,W/2+150};
    float podH[3]={64,92,46};
    int podIdx[3]={1,0,2};
    for(int i=0;i<3;i++){
      Car*cc=order[podIdx[i]];
      roundedPanel(podX[i]-64,336-podH[i],128,podH[i],10,cc->col.r,cc->col.g,cc->col.b,0.9f);
      snprintf(buf,sizeof buf,"%d",podIdx[i]+1);
      drawTextCShadow(podX[i],336-podH[i]+8,40,buf,1,1,1);
      drawTextC(podX[i],306-podH[i],17,cc->name,1,1,1);
    }
    for(int i=0;i<8;i++){
      float y=350+i*27;
      if(order[i]->isPlayer)roundedPanel(W/2-340,y-4,680,29,9,0.02f,0.5f,0.34f,0.85f);
      glColor3f(order[i]->col.r,order[i]->col.g,order[i]->col.b);
      glBegin(GL_QUADS);
      glVertex2f(W/2-322,y+4);glVertex2f(W/2-304,y+4);glVertex2f(W/2-304,y+20);glVertex2f(W/2-322,y+20);
      glEnd();
      snprintf(buf,sizeof buf,"%d.  %s",i+1,order[i]->name.c_str());
      drawText(W/2-292,y,23,buf,1,1,1);
      std::string tm=order[i]->finishTime>0?fmtTime(order[i]->finishTime):"RACING...";
      drawText(W/2+330-textW(tm,23),y,23,tm,0.9f,0.95f,1);
    }
    snprintf(buf,sizeof buf,"YOUR BEST LAP:  %s",fmtTime(p.bestLap).c_str());
    drawTextCShadow(W/2,574,26,buf,0.75f,1,0.88f);
    float pulse=0.75f+0.25f*sinf(g_time*4);
    drawTextCShadow(W/2,606,27,"ENTER - RACE AGAIN        Q - MENU",pulse,pulse,pulse);
  }else if(g_state==PAUSED){
    roundedPanel(W/2-280,H/2-120,560,220,26,0.03f,0.06f,0.1f,0.65f);
    drawTextCShadow(W/2,H/2-92,64,"PAUSED",1,1,1);
    drawTextCShadow(W/2,H/2+6,29,"P - RESUME        Q - MENU",1,1,1);
  }
  end2D();
}
static void renderFrame(){
  Car&p=g_cars[0];
  float fx=sinf(p.heading),fz=cosf(p.heading);
  float lx,ly,lz,fov=62;
  if(g_state==MENU){
    // stage the hypercar at a scenic Mountain Coast spot, rear view like reference
    trackPoint(g_trackId==3?120:215,0,p.x,p.y,p.z,p.heading);
    fx=sinf(p.heading);fz=cosf(p.heading);
    float rx=fz,rz=-fx;
    float sway=sinf(g_time*0.35f)*1.2f;
    g_camX=p.x-fx*8.2f+rx*sway;g_camZ=p.z-fz*8.2f+rz*sway;g_camY=p.y+2.55f;
    lx=p.x+fx*5;ly=p.y+0.55f;lz=p.z+fz*5;fov=56;
  }else if(g_state==FINISH){
    float a=g_time*0.35f;
    g_camX=p.x+sinf(a)*11;g_camZ=p.z+cosf(a)*11;g_camY=p.y+4.2f;
    lx=p.x;ly=p.y+1.0f;lz=p.z;fov=58;
  }else{
    float back=g_camMode==0?8.5f:(g_camMode==1?6.6f:0.1f);
    float up=g_camMode==0?2.5f:(g_camMode==1?2.0f:36.0f);
    float tx,tz,ty;
    if(g_camMode==2){tx=p.x-fx*2;tz=p.z-fz*2;ty=p.y+up;}
    else{tx=p.x-fx*back;tz=p.z-fz*back;ty=p.y+up;}
    float k=1-powf(0.0001f,1.0f/60.0f);
    float camDist=sqrtf((tx-g_camX)*(tx-g_camX)+(tz-g_camZ)*(tz-g_camZ));
    if(g_state==COUNTDOWN||camDist>28){g_camX=tx;g_camY=ty;g_camZ=tz;}
    else{g_camX=lerpf(g_camX,tx,k*0.55f);g_camY=lerpf(g_camY,ty,k*0.55f);g_camZ=lerpf(g_camZ,tz,k*0.55f);}
    lx=p.x+fx*11;lz=p.z+fz*11;ly=p.y+1.15f;
    if(g_camMode==2){lx=p.x+fx*4;lz=p.z+fz*4;ly=p.y;}
    fov=62+clampf(fabsf(p.speed)/40.0f,0,1)*13+(p.boosting?6:0);
    // subtle speed shake
    if(g_state==RACE&&fabsf(p.speed)>26){
      float sh=(fabsf(p.speed)-26)*0.0016f;
      g_camY+=sinf(g_time*47)*sh;g_camX+=sinf(g_time*39)*sh;
    }
  }
  glViewport(0,0,W,H);
  glMatrixMode(GL_PROJECTION);glLoadIdentity();
  float aspect=(float)W/H;float t=tanf(fov*PI/360.0f);
  glFrustum(-t*aspect*0.1f,t*aspect*0.1f,-t*0.1f,t*0.1f,0.1f,1600.0f);
  glMatrixMode(GL_MODELVIEW);glLoadIdentity();
  float ex=g_camX,ey=g_camY,ez=g_camZ;
  float zx=ex-lx,zy=ey-ly,zz=ez-lz;float zl=sqrtf(zx*zx+zy*zy+zz*zz)+1e-5f;zx/=zl;zy/=zl;zz/=zl;
  float xx=zz,xy=0,xz=-zx;float xl=sqrtf(xx*xx+xz*xz)+1e-5f;xx/=xl;xz/=xl;
  float yx=zy*xz-zz*xy,yy=zz*xx-zx*xz,yz=zx*xy-zy*xx;
  float m[16]={xx,yx,zx,0, xy,yy,zy,0, xz,yz,zz,0, 0,0,0,1};
  glMultMatrixf(m);
  glTranslatef(-ex,-ey,-ez);
  glEnable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_LINEAR);
  float fogCol[4]={0.74f,0.79f,0.83f,1};
  if(g_trackId!=2){fogCol[0]=0.72f;fogCol[1]=0.83f;fogCol[2]=0.94f;}
  glFogfv(GL_FOG_COLOR,fogCol);glFogf(GL_FOG_START,g_trackId==2?170:320);glFogf(GL_FOG_END,g_trackId==2?780:1250);
  glHint(GL_FOG_HINT,GL_NICEST);
  drawScene();
  if(g_state==MENU||g_state==FINISH||g_state==PAUSED)drawMenuOrFinish();
  if(g_state==COUNTDOWN||g_state==RACE||g_state==PAUSED)drawHUD();
}
static bool saveShot(const char* path){
  std::vector<unsigned char> px(W*H*3);
  glReadPixels(0,0,W,H,GL_RGB,GL_UNSIGNED_BYTE,px.data());
  FILE* f=fopen(path,"wb");if(!f)return false;
  fprintf(f,"P6\n%d %d\n255\n",W,H);
  for(int y=H-1;y>=0;y--)fwrite(&px[y*W*3],1,W*3,f);
  fclose(f);return true;
}
static int runTest(){
  srand(12345);
  g_mode=0;g_diff=0;g_trackId=0;resetRace();
  printf("track_len=%.0f samples=%zu cars=%zu items=%zu chickens=%zu\n",g_trackLen,g_track.size(),g_cars.size(),g_items.size(),g_chickens.size());
  Input none;
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  bool ok=g_state==RACE;
  printf("countdown_to_race=%d\n",ok?1:0);
  Car&p=g_cars[0];p.speed=10;p.vx=sinf(p.heading)*10;p.vz=cosf(p.heading)*10;p.nitro=100;
  Input ni;ni.up=true;ni.nitro=true;float n0=p.nitro;
  driveCar(p,ni,0.5f,false);
  bool nitroOk=p.nitro<n0&&p.boosting;
  printf("nitro=%d (%.0f->%.0f)\n",nitroOk?1:0,n0,p.nitro);
  g_cars[1].x=p.x+1.0f;g_cars[1].z=p.z;g_cars[1].vx=-8;g_cars[1].vz=0;p.vx=8;p.vz=0;
  float before=fabsf(g_cars[1].x-p.x);
  carCollisions();
  float after=fabsf(g_cars[1].x-p.x);
  bool colOk=after>before;
  printf("collision_push=%d (%.2f->%.2f)\n",colOk?1:0,before,after);
  // drift + skid marks
  resetRace();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  Input drift;drift.up=true;drift.hand=true;drift.left=true;
  for(int i=0;i<90;i++){g_time+=1/30.0f;updateRace(1/30.0f,drift,false);}
  bool skidOk=g_skids.size()>0;
  printf("drift_skidmarks=%d count=%zu\n",skidOk?1:0,g_skids.size());
  resetRace();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  float simT=0;int maxLap=1;
  while(g_state==RACE&&simT<720){
    g_time+=1/30.0f;updateRace(1/30.0f,none,true);simT+=1/30.0f;
    maxLap=std::max(maxLap,g_cars[0].lap);
  }
  bool finishOk=g_state==FINISH&&g_cars[0].finished;
  int aiFinished=0;for(auto&c:g_cars)if(!c.isPlayer&&c.finished)aiFinished++;
  bool posOk=true;bool seen[9]={};
  for(auto&c:g_cars){if(c.position<1||c.position>8||seen[c.position])posOk=false;seen[c.position]=true;}
  printf("race_finish=%d sim_time=%.1f player_pos=%d player_bestlap=%.1f ai_finished=%d positions_ok=%d laps_seen=%d\n",
         finishOk?1:0,simT,g_cars[0].position,g_cars[0].bestLap,aiFinished,posOk?1:0,maxLap);
  g_trackId=1;resetRace();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  float prog0=g_cars[1].progress;
  for(int i=0;i<1800;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  bool track2Ok=g_cars[1].progress>prog0+400;
  printf("track2_ai_progress=%d (%.0f->%.0f)\n",track2Ok?1:0,prog0,g_cars[1].progress);
  g_trackId=2;resetRace();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  float progM=g_cars[1].progress;
  for(int i=0;i<1800;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  bool mountainOk=g_cars[1].progress>progM+400;
  printf("mountain_coast_ai_progress=%d (%.0f->%.0f) track_len=%.0f\n",mountainOk?1:0,progM,g_cars[1].progress,g_trackLen);
  // SIMPLE mode: straight highway, fewer hazards, slower AI, full race finish
  g_mode=1;g_trackId=3;g_diff=0;resetRace();
  bool simpleSetup=g_trackLen>1200&&g_items.size()<=3&&g_chickens.size()<=2&&ROAD_HALF>9;
  float simpleAiTop=diffAiTop();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  float simS=0;while(g_state==RACE&&simS<720){g_time+=1/30.0f;updateRace(1/30.0f,none,true);simS+=1/30.0f;}
  bool simpleOk=simpleSetup&&g_state==FINISH&&g_cars[0].finished;
  printf("simple_mode=%d track_len=%.0f items=%zu chickens=%zu road_half=%.1f ai_top=%.1f finish=%d sim_time=%.1f player_pos=%d\n",
         simpleOk?1:0,g_trackLen,g_items.size(),g_chickens.size(),ROAD_HALF,simpleAiTop,(g_state==FINISH&&g_cars[0].finished)?1:0,simS,g_cars[0].position);
  // HARD mode back to mountain, hazards restored, AI faster than simple
  g_mode=0;g_trackId=2;resetRace();
  bool hardOk=g_items.size()==14&&g_chickens.size()==5&&diffAiTop()>simpleAiTop&&ROAD_HALF<8;
  printf("hard_mode=%d items=%zu chickens=%zu ai_top=%.1f\n",hardOk?1:0,g_items.size(),g_chickens.size(),diffAiTop());
  bool all=ok&&nitroOk&&colOk&&skidOk&&finishOk&&posOk&&track2Ok&&mountainOk&&simpleOk&&hardOk;
  printf(all?"ALL TESTS PASS\n":"TESTS FAILED\n");
  return all?0:1;
}
int main(int argc,char** argv){
  srand((unsigned)time(nullptr));
  bool test=false;std::string shotMode,shotPath;
  for(int i=1;i<argc;i++){
    if(!strcmp(argv[i],"--test"))test=true;
    else if(!strcmp(argv[i],"--shot")&&i+2<argc){shotMode=argv[++i];shotPath=argv[++i];}
    else if(!strcmp(argv[i],"--help")){printf("Porag Car Race 1.3.0\nUsage: porag-car-race [--test] [--shot menu|menusimple|simple|closeup|rear|start|race|finish file.ppm]\nMenu: M mode HARD/SIMPLE (simple = straight road), D difficulty, T track, Enter start\nControls: WASD/arrows drive, Shift nitro, Space drift, H horn, C camera, R reset, P pause, Esc quit\n");return 0;}
  }
  if(test)return runTest();
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO)!=0){fprintf(stderr,"SDL init failed: %s\n",SDL_GetError());return 1;}
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS,1);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES,4);
  SDL_Window* win=SDL_CreateWindow("Porag Car Race",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE);
  if(!win){ // fallback: no MSAA (older iGPU / virtual displays)
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS,0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES,0);
    win=SDL_CreateWindow("Porag Car Race",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE);
  }
  if(!win){fprintf(stderr,"Window failed: %s\n",SDL_GetError());return 1;}
  SDL_GLContext ctx=SDL_GL_CreateContext(win);
  if(!ctx){fprintf(stderr,"GL context failed: %s\n",SDL_GetError());return 1;}
  glEnable(GL_MULTISAMPLE);
  buildFontTexture();
  buildTextures();
  initAudio();
  loadMode();
  resetRace();g_state=MENU;
  if(!shotMode.empty()){
    srand(777);
    if(shotMode=="menusimple"){g_mode=1;g_trackId=3;resetRace();g_state=MENU;g_time=2.6f;renderFrame();}
    else if(shotMode=="menu"){g_time=2.6f;renderFrame();}
    else if(shotMode=="closeup"){
      g_state=MENU;g_time=1.2f;
      // staged 3/4 front closeup of player car on grid
      Car&p=g_cars[0];
      float fx=sinf(p.heading),fz=cosf(p.heading),rx=fz,rz=-fx;
      renderFrame(); // builds static scene
      g_state=RACE; // avoid menu overlay; camera set manually below via countdown path trick
      g_state=COUNTDOWN;g_countT=3.0f;
      g_camX=p.x+fx*7.5f+rx*5.2f;g_camZ=p.z+fz*7.5f+rz*5.2f;g_camY=p.y+2.4f;
      // render with manual camera: temporarily place a dummy state
      // (renderFrame recomputes camera, so draw scene directly)
      glViewport(0,0,W,H);
      glMatrixMode(GL_PROJECTION);glLoadIdentity();
      float aspect=(float)W/H;float t=tanf(50*PI/360.0f);
      glFrustum(-t*aspect*0.1f,t*aspect*0.1f,-t*0.1f,t*0.1f,0.1f,1600.0f);
      glMatrixMode(GL_MODELVIEW);glLoadIdentity();
      float lx=p.x,ly=p.y+0.8f,lz=p.z;
      float zx=g_camX-lx,zy=g_camY-ly,zz=g_camZ-lz;float zl=sqrtf(zx*zx+zy*zy+zz*zz)+1e-5f;zx/=zl;zy/=zl;zz/=zl;
      float xx=zz,xz=-zx;float xl=sqrtf(xx*xx+xz*xz)+1e-5f;xx/=xl;xz/=xl;
      float yx=zy*xz,yy=zz*xx-zx*xz,yz=-zy*xx;
      float mm[16]={xx,yx,zx,0, 0,yy,zy,0, xz,yz,zz,0, 0,0,0,1};
      glMultMatrixf(mm);glTranslatef(-g_camX,-g_camY,-g_camZ);
      glEnable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
      glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_LINEAR);
      float fogCol[4]={0.74f,0.79f,0.83f,1};
      if(g_trackId!=2){fogCol[0]=0.72f;fogCol[1]=0.83f;fogCol[2]=0.94f;}
      glFogfv(GL_FOG_COLOR,fogCol);glFogf(GL_FOG_START,g_trackId==2?170:320);glFogf(GL_FOG_END,g_trackId==2?780:1250);
      drawScene();
    }
    else{
      if(shotMode=="simple"){g_mode=1;g_trackId=3;}
      resetRace();
      Input none;
      for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
      if(shotMode=="top")g_camMode=2;
      int frames=shotMode=="start"?30:(shotMode=="rear"?1050:((shotMode=="race"||shotMode=="top"||shotMode=="simple")?1500:100000));
      for(int i=0;i<frames&&g_state==RACE;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
      if(shotMode=="race"){g_cars[0].nitro=80;banner("OVERTAKE! NOW 3RD!",2);}
      for(int i=0;i<90;i++)renderFrame();
    }
    bool ok=saveShot(shotPath.c_str());
    printf("shot %s -> %s %s state=%d pos=%d lap=%d\n",shotMode.c_str(),shotPath.c_str(),ok?"OK":"FAIL",(int)g_state,g_cars[0].position,g_cars[0].lap);
    return ok?0:1;
  }
  bool running=true;
  Uint32 last=SDL_GetTicks();
  float skidCool=0;
  while(running){
    SDL_Event e;
    while(SDL_PollEvent(&e)){
      if(e.type==SDL_QUIT)running=false;
      if(e.type==SDL_WINDOWEVENT&&e.window.event==SDL_WINDOWEVENT_SIZE_CHANGED){W=e.window.data1;H=e.window.data2;}
      if(e.type==SDL_KEYDOWN&&!e.key.repeat){
        SDL_Keycode k=e.key.keysym.sym;
        if(k==SDLK_ESCAPE){if(g_state==MENU)running=false;else g_state=MENU;}
        if(g_state==MENU){
          if(k==SDLK_RETURN||k==SDLK_KP_ENTER)resetRace();
          if(k==SDLK_d)g_diff=(g_diff+1)%3;
          if(k==SDLK_m||k==SDLK_LEFT||k==SDLK_RIGHT){
            g_mode=1-g_mode;
            g_trackId=(g_mode==1)?3:2;
            saveMode();resetRace();g_state=MENU;
          }
          if(k==SDLK_t&&g_mode==0){g_trackId=(g_trackId+1)%3;saveMode();resetRace();g_state=MENU;}
        }else if(g_state==FINISH){
          if(k==SDLK_RETURN||k==SDLK_KP_ENTER)resetRace();
          if(k==SDLK_q)g_state=MENU;
        }else if(g_state==PAUSED){
          if(k==SDLK_p)g_state=RACE;
          if(k==SDLK_q)g_state=MENU;
        }else{
          if(k==SDLK_p&&g_state==RACE)g_state=PAUSED;
          if(k==SDLK_c)g_camMode=(g_camMode+1)%3;
          if(k==SDLK_h)playSnd("horn",0.9f);
          if(k==SDLK_r&&g_state==RACE){
            Car&p=g_cars[0];Sample&s=g_track[p.idx];
            p.x=s.x;p.z=s.z;p.y=s.y;p.heading=atan2f(s.tx,s.tz);p.vx=p.vz=0;p.spinT=0;
            banner("BACK ON TRACK!",1.2f);
          }
        }
      }
    }
    Uint32 now=SDL_GetTicks();
    float dt=clampf((now-last)/1000.0f,0,0.05f);last=now;
    g_time+=dt;
    const Uint8* ks=SDL_GetKeyboardState(nullptr);
    Input in;
    in.up=ks[SDL_SCANCODE_W]||ks[SDL_SCANCODE_UP];
    in.down=ks[SDL_SCANCODE_S]||ks[SDL_SCANCODE_DOWN];
    in.left=ks[SDL_SCANCODE_A]||ks[SDL_SCANCODE_LEFT];
    in.right=ks[SDL_SCANCODE_D]||ks[SDL_SCANCODE_RIGHT];
    in.nitro=ks[SDL_SCANCODE_LSHIFT]||ks[SDL_SCANCODE_RSHIFT]||ks[SDL_SCANCODE_N];
    in.hand=ks[SDL_SCANCODE_SPACE];
    if(g_state==COUNTDOWN||g_state==RACE){
      int steps=2;for(int i=0;i<steps;i++)updateRace(dt/steps,in);
      Car&p=g_cars[0];
      g_engineFreq=55+fabsf(p.speed)*4.2f+(in.up?28:0);
      g_engineGain=g_state==RACE?0.16f:0.08f;
      if(in.hand&&fabsf(p.speed)>9){skidCool-=dt;if(skidCool<=0){playSnd("skid",0.35f);skidCool=0.7f;}}
    }else g_engineGain=0;
    renderFrame();
    SDL_GL_SwapWindow(win);
  }
  SDL_GL_DeleteContext(ctx);SDL_DestroyWindow(win);SDL_Quit();
  return 0;
}
