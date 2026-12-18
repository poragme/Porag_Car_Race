// Porag Car Race 1.0.0 - funny 3D car racing game in C++ (SDL2 + OpenGL)
// Stylised low-poly 3D that runs smoothly on weak PCs / integrated graphics.
#include <SDL2/SDL.h>
#include <GL/gl.h>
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

static const float PI=3.14159265f;
static float clampf(float v,float a,float b){return v<a?a:(v>b?b:v);}
static float lerpf(float a,float b,float t){return a+(b-a)*t;}
static float angDiff(float a,float b){float d=a-b;while(d>PI)d-=2*PI;while(d<-PI)d+=2*PI;return d;}
static float frand(){return rand()/(float)RAND_MAX;}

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

// ---------------- tiny 5x7 font ----------------
static const std::map<char,std::vector<std::string>> FONT={
{'A',{"01110","10001","10001","11111","10001","10001","10001"}},{'B',{"11110","10001","10001","11110","10001","10001","11110"}},
{'C',{"01110","10001","10000","10000","10000","10001","01110"}},{'D',{"11100","10010","10001","10001","10001","10010","11100"}},
{'E',{"11111","10000","10000","11110","10000","10000","11111"}},{'F',{"11111","10000","10000","11110","10000","10000","10000"}},
{'G',{"01110","10001","10000","10111","10001","10001","01111"}},{'H',{"10001","10001","10001","11111","10001","10001","10001"}},
{'I',{"01110","00100","00100","00100","00100","00100","01110"}},{'J',{"00111","00010","00010","00010","00010","10010","01100"}},
{'K',{"10001","10010","10100","11000","10100","10010","10001"}},{'L',{"10000","10000","10000","10000","10000","10000","11111"}},
{'M',{"10001","11011","10101","10101","10001","10001","10001"}},{'N',{"10001","11001","10101","10011","10001","10001","10001"}},
{'O',{"01110","10001","10001","10001","10001","10001","01110"}},{'P',{"11110","10001","10001","11110","10000","10000","10000"}},
{'Q',{"01110","10001","10001","10001","10101","10010","01101"}},{'R',{"11110","10001","10001","11110","10100","10010","10001"}},
{'S',{"01111","10000","10000","01110","00001","00001","11110"}},{'T',{"11111","00100","00100","00100","00100","00100","00100"}},
{'U',{"10001","10001","10001","10001","10001","10001","01110"}},{'V',{"10001","10001","10001","10001","10001","01010","00100"}},
{'W',{"10001","10001","10001","10101","10101","10101","01010"}},{'X',{"10001","01010","00100","00100","00100","01010","10001"}},
{'Y',{"10001","10001","01010","00100","00100","00100","00100"}},{'Z',{"11111","00001","00010","00100","01000","10000","11111"}},
{'0',{"01110","10001","10011","10101","11001","10001","01110"}},{'1',{"00100","01100","00100","00100","00100","00100","01110"}},
{'2',{"01110","10001","00001","00110","01000","10000","11111"}},{'3',{"11111","00010","00100","00010","00001","10001","01110"}},
{'4',{"00010","00110","01010","10010","11111","00010","00010"}},{'5',{"11111","10000","11110","00001","00001","10001","01110"}},
{'6',{"00110","01000","10000","11110","10001","10001","01110"}},{'7',{"11111","00001","00010","00100","01000","01000","01000"}},
{'8',{"01110","10001","10001","01110","10001","10001","01110"}},{'9',{"01110","10001","10001","01111","00001","00010","01100"}},
{' ',{"00000","00000","00000","00000","00000","00000","00000"}},{':',{"00000","00100","00100","00000","00100","00100","00000"}},
{'.',{"00000","00000","00000","00000","00000","00110","00110"}},{'!',{"00100","00100","00100","00100","00100","00000","00100"}},
{'-',{"00000","00000","00000","01110","00000","00000","00000"}},{'/',{"00001","00010","00010","00100","01000","01000","10000"}},
{'+',{"00000","00100","00100","01110","00100","00100","00000"}},{'%',{"11001","11010","00010","00100","01000","01011","10011"}},
{'(',{"00010","00100","01000","01000","01000","00100","00010"}},{')',{"01000","00100","00010","00010","00010","00100","01000"}},
};
static int textW(const std::string& t,float s){return (int)(t.size()*6*s);}
static void drawText(float x,float y,float s,const std::string& t,float r,float g,float b){
  glColor3f(r,g,b);glBegin(GL_QUADS);float cx=x;
  for(char ch0:t){char ch=toupper((unsigned char)ch0);auto it=FONT.find(ch);
    if(it!=FONT.end())for(int row=0;row<7;row++)for(int col=0;col<5;col++)if(it->second[row][col]=='1'){
      float px=cx+col*s,py=y+row*s;
      glVertex2f(px,py);glVertex2f(px+s*0.92f,py);glVertex2f(px+s*0.92f,py+s*0.92f);glVertex2f(px,py+s*0.92f);}
    cx+=6*s;}
  glEnd();
}
static void drawTextC(float cx,float y,float s,const std::string& t,float r,float g,float b){
  drawText(cx-textW(t,s)/2.0f,y,s,t,r,g,b);
}
static void drawTextShadow(float x,float y,float s,const std::string& t,float r,float g,float b){
  drawText(x+2,y+2,s,t,0,0,0);drawText(x,y,s,t,r,g,b);
}

// ---------------- 3D helpers ----------------
struct Col{float r,g,b;};
static void quad3(float ax,float ay,float az,float bx,float by,float bz,float cx,float cy,float cz,float dx,float dy,float dz,Col c,float sh=1){
  glColor3f(c.r*sh,c.g*sh,c.b*sh);
  glVertex3f(ax,ay,az);glVertex3f(bx,by,bz);glVertex3f(cx,cy,cz);glVertex3f(dx,dy,dz);
}
// box: centered x,z ; base y ; sizes sx,sy,sz (local space, caller transforms)
static void box(float x,float y,float z,float sx,float sy,float sz,Col c){
  float x0=x-sx/2,x1=x+sx/2,z0=z-sz/2,z1=z+sz/2,y1=y+sy;
  glBegin(GL_QUADS);
  quad3(x0,y1,z0,x1,y1,z0,x1,y1,z1,x0,y1,z1,c,1.0f);
  quad3(x0,y,z1,x1,y,z1,x1,y1,z1,x0,y1,z1,c,0.85f);
  quad3(x1,y,z0,x0,y,z0,x0,y1,z0,x1,y1,z0,c,0.6f);
  quad3(x0,y,z0,x0,y,z1,x0,y1,z1,x0,y1,z0,c,0.72f);
  quad3(x1,y,z1,x1,y,z0,x1,y1,z0,x1,y1,z1,c,0.92f);
  glEnd();
}
static void sphere(float x,float y,float z,float rad,Col c){
  const int lat=9,lon=13;
  for(int i=0;i<lat;i++){float t0=PI*i/lat,t1=PI*(i+1)/lat;
    glBegin(GL_QUAD_STRIP);
    for(int j=0;j<=lon;j++){float p=2*PI*j/lon;
      float sh=0.65f+0.35f*sinf(t0);
      glColor3f(c.r*sh,c.g*sh,c.b*sh);
      glVertex3f(x+rad*sinf(t0)*cosf(p),y+rad*cosf(t0),z+rad*sinf(t0)*sinf(p));
      glVertex3f(x+rad*sinf(t1)*cosf(p),y+rad*cosf(t1),z+rad*sinf(t1)*sinf(p));}
    glEnd();}
}
static void cone(float x,float y,float z,float rad,float h,Col c){
  const int n=10;glBegin(GL_TRIANGLES);
  for(int i=0;i<n;i++){float a0=2*PI*i/n,a1=2*PI*(i+1)/n;float sh=0.7f+0.3f*cosf(a0);
    glColor3f(c.r*sh,c.g*sh,c.b*sh);
    glVertex3f(x+rad*cosf(a0),y,z+rad*sinf(a0));
    glVertex3f(x+rad*cosf(a1),y,z+rad*sinf(a1));
    glVertex3f(x,y+h,z);}
  glEnd();
}
static void cylinderX(float x,float y,float z,float rad,float w,Col c){
  const int n=12;glBegin(GL_QUADS);
  for(int i=0;i<n;i++){float a0=2*PI*i/n,a1=2*PI*(i+1)/n;float sh=0.55f+0.45f*fabsf(cosf(a0));
    quad3(x-w/2,y+rad*cosf(a0),z+rad*sinf(a0),x+w/2,y+rad*cosf(a0),z+rad*sinf(a0),
          x+w/2,y+rad*cosf(a1),z+rad*sinf(a1),x-w/2,y+rad*cosf(a1),z+rad*sinf(a1),c,sh);}
  glEnd();
  // hub caps
  glBegin(GL_TRIANGLE_FAN);glColor3f(0.85f,0.85f,0.88f);glVertex3f(x-w/2-0.01f,y,z);
  for(int i=0;i<=n;i++){float a=2*PI*i/n;glVertex3f(x-w/2-0.01f,y+rad*0.55f*cosf(a),z+rad*0.55f*sinf(a));}glEnd();
  glBegin(GL_TRIANGLE_FAN);glColor3f(0.85f,0.85f,0.88f);glVertex3f(x+w/2+0.01f,y,z);
  for(int i=0;i<=n;i++){float a=2*PI*i/n;glVertex3f(x+w/2+0.01f,y+rad*0.55f*cosf(a),z+rad*0.55f*sinf(a));}glEnd();
}

// ---------------- track ----------------
struct Sample{float x,y,z,tx,tz,nx,nz,cum,curve;};
static std::vector<Sample> g_track;
static float g_trackLen=1;
static const float ROAD_HALF=7.0f;
static int g_trackId=0;
static void buildTrack(int id){
  struct CP{float x,z,y;};
  std::vector<CP> cp;
  if(id==0){ // Porag Park Circuit
    cp={{0,-150,0},{70,-145,1},{125,-105,3},{140,-40,5},{105,5,7},{120,60,5},{80,110,2},{20,135,0},
        {-45,125,-1},{-95,90,1},{-70,35,4},{-115,-5,6},{-130,-65,3},{-80,-120,1}};
  }else{ // Banana Bay Circuit
    cp={{0,-160,0},{85,-150,2},{150,-95,6},{120,-25,9},{155,45,6},{105,105,3},{35,150,0},
        {-40,140,2},{-105,110,5},{-85,45,8},{-140,-10,5},{-150,-85,2},{-85,-140,0}};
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
  int idx=0,lap=1,position=8;float progress=0,lastCum=0;
  float spinT=0,spinDir=1,crashT=0,nitro=100,finishTime=-1,lapStart=0,bestLap=-1,lastLap=-1;
  bool finished=false,offroad=false,boosting=false;
};
struct Item{int idx;float lat;int type;float cool=0;}; // 0 banana 1 oil
struct Chicken{int idx;float phase;float cool=0;};
struct Particle{float x,y,z,vx,vy,vz,life;Col c;float size;};
enum State{MENU,COUNTDOWN,RACE,FINISH,PAUSED};
static State g_state=MENU;
static std::vector<Car> g_cars;
static std::vector<Item> g_items;
static std::vector<Chicken> g_chickens;
static std::vector<Particle> g_parts;
static int g_diff=0; // 0 easy 1 normal 2 hard
static float g_raceTime=0,g_countT=0,g_bannerT=0,g_time=0;
static std::string g_banner;
static int g_camMode=0,g_prevPlayerPos=8;
static bool g_finalLapSaid=false,g_overtakeCool=false;
static float g_overtakeT=0;
static const int TOTAL_LAPS=3;
static void banner(const std::string& t,float dur=2.2f){g_banner=t;g_bannerT=dur;}
static void spawnParts(float x,float y,float z,int n,Col c,float spread,float up,float size=0.22f){
  for(int i=0;i<n;i++){Particle p;p.x=x;p.y=y;p.z=z;
    p.vx=(frand()-0.5f)*spread;p.vz=(frand()-0.5f)*spread;p.vy=frand()*up;
    p.life=0.7f+frand()*0.8f;p.c=c;p.size=size;g_parts.push_back(p);}
}
static void resetRace(){
  buildTrack(g_trackId);
  g_cars.clear();g_items.clear();g_chickens.clear();g_parts.clear();
  struct Def{const char* name;Col c;float skill;};
  std::vector<Def> defs={
    {"PORAG",{0.05f,0.55f,0.35f},1.0f},
    {"TURBO TUKTU",{0.9f,0.15f,0.15f},0.97f},
    {"BANANA BABLU",{0.98f,0.8f,0.1f},0.95f},
    {"CAPTAIN KOLA",{0.15f,0.35f,0.95f},0.99f},
    {"MISS MISTI",{0.95f,0.4f,0.75f},0.94f},
    {"ROCKET RAHIM",{0.95f,0.5f,0.1f},0.98f},
    {"SLOW SAGOR",{0.4f,0.4f,0.45f},0.90f},
    {"PRINCESS PINKY",{0.65f,0.3f,0.95f},0.96f},
  };
  // grid: player starts 4th row-ish (slot 6) so overtaking is fun; rivals shuffled slots
  int slots[8]={6,0,2,1,4,3,7,5};
  for(int i=0;i<8;i++){
    Car c;c.name=defs[i].name;c.col=defs[i].c;c.skill=defs[i].skill;c.isPlayer=(i==0);
    int slot=slots[i];int row=slot/2,colI=slot%2;
    float dist=-14.0f-row*9.0f,lat=(colI==0?-3.2f:3.2f);
    trackPoint(dist,lat,c.x,c.y,c.z,c.heading);
    c.lane=lat;c.idx=nearestIdx(c.x,c.z,0);
    // find idx near start properly: search all
    float bd=1e18f;for(int k=0;k<(int)g_track.size();k++){
      float dx=g_track[k].x-c.x,dz=g_track[k].z-c.z;float d=dx*dx+dz*dz;
      if(d<bd){bd=d;c.idx=k;}}
    c.lastCum=g_track[c.idx].cum;c.progress=dist;c.lap=1;c.lapStart=0;
    g_cars.push_back(c);
  }
  int m=g_track.size();
  for(int i=0;i<14;i++){Item it;it.idx=(int)((i+0.5f)*m/14)+ (i%3)*7;it.lat=(i%2? -3.4f:3.4f);it.type=i%2;g_items.push_back(it);}
  for(int i=0;i<5;i++){Chicken ch;ch.idx=(int)((i+0.35f)*m/5);ch.phase=i*1.7f;g_chickens.push_back(ch);}
  g_raceTime=0;g_countT=3.6f;g_state=COUNTDOWN;g_prevPlayerPos=8;g_finalLapSaid=false;
  g_engineGain=0;
}
static float diffAiTop(){return g_diff==0?30.0f:(g_diff==1?34.0f:37.5f);}
static void updateProgress(Car&c){
  c.idx=nearestIdx(c.x,c.z,c.idx);
  float cum=g_track[c.idx].cum;
  float dc=cum-c.lastCum;
  if(dc<-g_trackLen*0.5f){ // crossed start forward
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
  }else if(dc>g_trackLen*0.5f){ if(c.lap>1)c.lap--; }
  c.lastCum=cum;
  float lat=(c.x-g_track[c.idx].x)*g_track[c.idx].nx+(c.z-g_track[c.idx].z)*g_track[c.idx].nz;
  c.offroad=fabsf(lat)>ROAD_HALF+0.4f;
  c.y=g_track[c.idx].y;
  c.progress=(c.lap-1)*g_trackLen+cum;
  if(c.finished)c.progress=TOTAL_LAPS*g_trackLen+ (10000-c.finishTime);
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
  c.speed=fwd;
  float top=ai?diffAiTop()*c.skill:36.0f;
  if(c.offroad)top*=0.45f;
  c.boosting=false;
  if(c.spinT>0){
    c.spinT-=dt;c.heading+=c.spinDir*7.0f*dt;
    c.vx*=powf(0.25f,dt);c.vz*=powf(0.25f,dt);
  }else{
    float steer=0;
    if(in.left)steer+=1; if(in.right)steer-=1;
    c.steerVis=lerpf(c.steerVis,steer,dt*10);
    float steerPower=1.55f/(1.0f+fabsf(fwd)*0.028f);
    if(in.hand)steerPower*=1.7f;
    if(fabsf(fwd)>0.5f)c.heading+=steer*steerPower*dt*(fwd<0?-1:1)*clampf(fabsf(fwd)/6.0f,0,1);
    fx=sinf(c.heading);fz=cosf(c.heading);rx=fz;rz=-fx;
    fwd=c.vx*fx+c.vz*fz;latV=c.vx*rx+c.vz*rz;
    float accel=ai?17.0f:19.0f;
    if(in.up){ if(fwd<top){fwd+=accel*dt*(1.0f-clampf(fwd/top,0,1)*0.75f);} }
    if(in.down){ if(fwd>1)fwd-=30*dt; else if(fwd>-11)fwd-=13*dt; }
    if(in.nitro&&c.nitro>0&&fwd>2){
      c.boosting=true;c.nitro-=38*dt;fwd+=24*dt;
      if(c.isPlayer&&frand()<0.7f)spawnParts(c.x-fx*2.2f,c.y+0.55f,c.z-fz*2.2f,2,{1,0.55f,0.1f},1.5f,1.0f,0.34f);
    }
    if(!in.nitro&&c.nitro<100)c.nitro=clampf(c.nitro+5.5f*dt,0,100);
    // grip: kill lateral velocity (less when handbrake = drift)
    float grip=in.hand?2.2f:9.0f;
    latV*=powf(0.001f,dt*grip/9.0f);
    // drag / rolling
    fwd-=fwd*(c.offroad?0.55f:0.16f)*dt;
    if(!in.up&&!in.down)fwd-=fwd*0.35f*dt;
    if(in.hand)fwd-=fwd*0.9f*dt;
    c.vx=fx*fwd+rx*latV;c.vz=fz*fwd+rz*latV;
  }
  c.x+=c.vx*dt;c.z+=c.vz*dt;
  c.wheelSpin+=fwd*dt/0.42f;
  if(c.crashT>0)c.crashT-=dt;
  // barrier: keep within road+grass margin from centerline
  int idx=nearestIdx(c.x,c.z,c.idx);Sample&s=g_track[idx];
  float lat=(c.x-s.x)*s.nx+(c.z-s.z)*s.nz;
  float maxLat=ROAD_HALF+9.0f;
  if(fabsf(lat)>maxLat){
    float push=lat>0?maxLat:-maxLat;
    c.x=s.x+s.nx*push+(c.x-s.x)-s.nx*lat; // clamp lateral component only
    c.z=s.z+s.nz*push+(c.z-s.z)-s.nz*lat;
    float vn=c.vx*s.nx+c.vz*s.nz;
    if((lat>0&&vn>0)||(lat<0&&vn<0)){c.vx-=s.nx*vn*1.4f;c.vz-=s.nz*vn*1.4f;}
    c.vx*=0.72f;c.vz*=0.72f;
    if(c.isPlayer&&c.crashT<=0&&fabsf(c.speed)>6){playSnd("crash",0.8f);banner("OUCH! BARRIER!",1.2f);c.crashT=1.2f;
      spawnParts(c.x,c.y+1,c.z,10,{1,0.85f,0.2f},6,5);}
  }
}
static Input aiInput(Car&c,float dt){
  Input in;in.up=true;
  int m=g_track.size();
  float look=14.0f+fabsf(c.speed)*0.85f;
  int ahead=(c.idx+(int)(look/(g_trackLen/m)))%m;
  Sample&s=g_track[ahead];
  // lane wander + avoid car ahead
  float lane=c.lane+sinf(g_time*0.35f+c.skill*20)*1.6f;
  for(auto&o:g_cars){if(&o==&c)continue;
    float dx=o.x-c.x,dz=o.z-c.z;float d2=dx*dx+dz*dz;
    float fx=sinf(c.heading),fz=cosf(c.heading);
    if(d2<130&&dx*fx+dz*fz>0){lane+=(o.lane>=lane?-3.4f:3.4f);break;}}
  lane=clampf(lane,-4.6f,4.6f);
  float tx=s.x+s.nx*lane,tz=s.z+s.nz*lane;
  float want=atan2f(tx-c.x,tz-c.z);
  float diff=angDiff(want,c.heading);
  if(diff>0.045f)in.left=true; else if(diff<-0.045f)in.right=true;
  float curve=g_track[(c.idx+22)%m].curve;
  float target=diffAiTop()*c.skill*(1.0f-clampf(curve*1.15f,0,0.52f));
  // rubber band a little so race stays fun
  float gap=g_cars[0].progress-c.progress;
  target*=clampf(1.0f+gap*0.00045f,0.93f,1.07f);
  if(c.speed>target+2){in.up=false;in.down=c.speed>target+7;}
  if(fabsf(diff)<0.06f&&curve<0.12f&&c.nitro>55&&frand()<dt*0.25f)in.nitro=true;
  if(c.spinT>0){in.up=false;}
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
          spawnParts((a.x+b.x)/2,a.y+1,(a.z+b.z)/2,12,{1,0.85f,0.2f},7,6);}}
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
        spawnParts(ix,s.y+0.6f,iz,10,{1,0.9f,0.2f},5,5);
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
        spawnParts(cx,s.y+1,cz,14,{1,1,1},6,7,0.18f);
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
    if(c.finished){Input in;in.up=true;driveCar(c,aiInput(c,dt),dt,true);}
    else if(c.isPlayer&&!playerAI)driveCar(c,pin,dt,false);
    else driveCar(c,aiInput(c,dt),dt,true);
    updateProgress(c);
  }
  carCollisions();updateItems(dt);
  computePositions();
  Car&p=g_cars[0];
  if(g_overtakeT>0)g_overtakeT-=dt;
  if(p.position<g_prevPlayerPos&&g_raceTime>4&&g_overtakeT<=0&&!p.finished){
    playSnd("overtake",0.9f);char b[64];snprintf(b,sizeof b,"OVERTAKE! NOW %d%s!",p.position,p.position==1?"ST":p.position==2?"ND":p.position==3?"RD":"TH");
    banner(b,1.6f);g_overtakeT=6;
  }
  g_prevPlayerPos=p.position;
  if(p.finished){
    g_state=FINISH;g_engineGain=0;
    if(p.position==1){playSnd("win");playSnd("crowd");}
    else playSnd("lose");
    for(int i=0;i<5;i++)spawnParts(p.x+(frand()-0.5f)*14,p.y+7,p.z+(frand()-0.5f)*14,26,
      {frand(),frand(),frand()},7,2,0.26f);
  }
  for(auto&pt:g_parts){pt.life-=dt;pt.x+=pt.vx*dt;pt.z+=pt.vz*dt;pt.y+=pt.vy*dt;pt.vy-=11*dt;}
  g_parts.erase(std::remove_if(g_parts.begin(),g_parts.end(),[](Particle&p){return p.life<=0;}),g_parts.end());
  if(g_bannerT>0)g_bannerT-=dt;
}

// ---------------- rendering ----------------
static int W=1280,H=720;
static void drawCar(const Car&c){
  glPushMatrix();
  glTranslatef(c.x,c.y+0.12f,c.z);
  glRotatef(c.heading*180/PI,0,1,0);
  if(c.spinT>0)glRotatef(sinf(g_time*22)*4,0,0,1);
  Col col=c.col;
  // shadow
  glColor4f(0,0,0,0.30f);glBegin(GL_QUADS);
  glVertex3f(-1.25f,0.03f,-2.5f);glVertex3f(1.25f,0.03f,-2.5f);glVertex3f(1.25f,0.03f,2.5f);glVertex3f(-1.25f,0.03f,2.5f);glEnd();
  // body: main, nose, cabin, spoiler, stripe
  box(0,0.32f,0,2.0f,0.55f,4.5f,col);
  box(0,0.42f,1.95f,1.86f,0.38f,0.9f,col);
  box(0,0.82f,-0.25f,1.65f,0.55f,2.0f,{0.12f,0.16f,0.22f}); // glass cabin
  box(0,1.34f,-0.3f,1.7f,0.12f,1.7f,col); // roof
  box(0,0.88f,0.75f,0.55f,0.06f,2.6f,{1,1,1}); // racing stripe
  box(0,1.02f,-2.15f,2.15f,0.1f,0.55f,{0.08f,0.08f,0.1f}); // spoiler
  box(-0.75f,0.62f,-2.1f,0.14f,0.42f,0.3f,{0.08f,0.08f,0.1f});
  box(0.75f,0.62f,-2.1f,0.14f,0.42f,0.3f,{0.08f,0.08f,0.1f});
  // driver helmet
  sphere(0,1.18f,0.15f,0.34f,{1,0.85f,0.15f});
  // headlights / taillights / grille / exhaust
  box(-0.62f,0.55f,2.42f,0.5f,0.24f,0.08f,{1,0.95f,0.6f});
  box(0.62f,0.55f,2.42f,0.5f,0.24f,0.08f,{1,0.95f,0.6f});
  box(-0.62f,0.6f,-2.28f,0.55f,0.22f,0.08f,{0.95f,0.1f,0.1f});
  box(0.62f,0.6f,-2.28f,0.55f,0.22f,0.08f,{0.95f,0.1f,0.1f});
  box(0,0.38f,2.44f,1.1f,0.3f,0.06f,{0.1f,0.1f,0.12f});
  // wheels with steering + spin
  float wz[2]={1.55f,-1.55f};
  for(int a=0;a<2;a++)for(int s=-1;s<=1;s+=2){
    glPushMatrix();
    glTranslatef(s*1.02f,0.42f,wz[a]);
    if(a==0)glRotatef(c.steerVis*26,0,1,0);
    glRotatef(c.wheelSpin*180/PI,1,0,0);
    cylinderX(0,0,0,0.42f,0.34f,{0.07f,0.07f,0.08f});
    glPopMatrix();
  }
  // nitro flames
  if(c.boosting){
    for(int s=-1;s<=1;s+=2){
      float fl=1.1f+frand()*0.9f;
      glBegin(GL_TRIANGLES);
      glColor3f(1,0.55f,0.08f);
      glVertex3f(s*0.45f-0.2f,0.42f,-2.3f);glVertex3f(s*0.45f+0.2f,0.42f,-2.3f);glVertex3f(s*0.45f,0.42f,-2.3f-fl);
      glColor3f(0.35f,0.65f,1);
      glVertex3f(s*0.45f-0.11f,0.42f,-2.3f);glVertex3f(s*0.45f+0.11f,0.42f,-2.3f);glVertex3f(s*0.45f,0.42f,-2.3f-fl*0.6f);
      glEnd();
    }
  }
  // crash stars
  if(c.crashT>0.4f)for(int i=0;i<3;i++){
    float a=g_time*6+i*2.1f;
    sphere(cosf(a)*1.1f,1.9f+sinf(g_time*9+i)*0.15f,sinf(a)*1.1f,0.17f,{1,0.85f,0.15f});
  }
  glPopMatrix();
}
static void drawTree(float x,float y,float z,float s){
  box(x,y,z,0.45f*s,2.2f*s,0.45f*s,{0.42f,0.28f,0.16f});
  cone(x,y+1.7f*s,z,1.9f*s,3.6f*s,{0.12f,0.45f,0.18f});
  cone(x,y+3.4f*s,z,1.35f*s,2.8f*s,{0.16f,0.55f,0.22f});
}
static void drawHouse(float x,float y,float z,float rot,Col wall){
  glPushMatrix();glTranslatef(x,y,z);glRotatef(rot,0,1,0);
  box(0,0,0,7,4.2f,6,wall);
  glBegin(GL_TRIANGLES);glColor3f(0.72f,0.25f,0.18f);
  glVertex3f(-4,4.2f,-3.4f);glVertex3f(4,4.2f,-3.4f);glVertex3f(0,6.6f,-3.4f);
  glVertex3f(4,4.2f,3.4f);glVertex3f(-4,4.2f,3.4f);glVertex3f(0,6.6f,3.4f);glEnd();
  glBegin(GL_QUADS);
  quad3(-4,4.2f,-3.4f,0,6.6f,-3.4f,0,6.6f,3.4f,-4,4.2f,3.4f,{0.78f,0.3f,0.2f});
  quad3(0,6.6f,-3.4f,4,4.2f,-3.4f,4,4.2f,3.4f,0,6.6f,3.4f,{0.65f,0.22f,0.16f});
  glEnd();
  box(-1.8f,1.6f,3.03f,1.4f,1.4f,0.08f,{0.65f,0.85f,0.95f});
  box(1.8f,1.6f,3.03f,1.4f,1.4f,0.08f,{0.65f,0.85f,0.95f});
  box(0,0,3.03f,1.3f,2.6f,0.08f,{0.35f,0.2f,0.12f});
  glPopMatrix();
}
static void drawBillboard(float x,float y,float z,float rot,Col c,int kind){
  glPushMatrix();glTranslatef(x,y,z);glRotatef(rot,0,1,0);
  box(-2.6f,0,0,0.35f,4.6f,0.35f,{0.35f,0.35f,0.38f});
  box(2.6f,0,0,0.35f,4.6f,0.35f,{0.35f,0.35f,0.38f});
  box(0,4.2f,0,8.4f,3.0f,0.3f,c);
  // simple funny picture: banana / car / star shapes
  if(kind==0){sphere(0,5.9f,0.25f,0.85f,{1,0.85f,0.15f});box(0,4.75f,0.25f,3.6f,0.5f,0.1f,{1,1,1});}
  else if(kind==1){box(0,5.35f,0.25f,3.8f,1.0f,0.12f,{0.1f,0.1f,0.12f});sphere(-1.2f,5.2f,0.3f,0.45f,{0.1f,0.1f,0.12f});sphere(1.2f,5.2f,0.3f,0.45f,{0.1f,0.1f,0.12f});box(0,6.35f,0.25f,4.4f,0.5f,0.1f,{1,1,1});}
  else{sphere(0,5.9f,0.25f,0.9f,{1,1,1});box(0,4.75f,0.25f,4.2f,0.5f,0.1f,{1,0.85f,0.15f});}
  glPopMatrix();
}
static void drawChicken(float x,float y,float z,float heading){
  glPushMatrix();glTranslatef(x,y+0.45f+sinf(g_time*14)*0.06f,z);glRotatef(heading*180/PI,0,1,0);
  sphere(0,0,0,0.42f,{1,1,1});
  sphere(0,0.38f,0.42f,0.26f,{1,1,1});
  cone(0,0.36f,0.62f,0.13f,0.3f,{1,0.6f,0.1f});
  sphere(0,0.66f,0.4f,0.14f,{0.95f,0.15f,0.15f});
  box(0,0.18f,-0.45f,0.34f,0.4f,0.14f,{0.92f,0.92f,0.95f});
  glPopMatrix();
}
static void drawScene(){
  // sky gradient via clear + big sun + clouds
  glClearColor(0.45f,0.72f,0.95f,1);
  glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
  int m=g_track.size();
  // far grass
  glBegin(GL_QUADS);glColor3f(0.28f,0.62f,0.28f);
  glVertex3f(-520,-2.5f,-520);glVertex3f(520,-2.5f,-520);glVertex3f(520,-2.5f,520);glVertex3f(-520,-2.5f,520);glEnd();
  // grass ribbon following hills + road + kerbs
  for(int i=0;i<m;i+=2){
    Sample&a=g_track[i];Sample&b=g_track[(i+2)%m];
    float gw=ROAD_HALF+16;
    glBegin(GL_QUADS);
    Col grass=(i/8)%2?Col{0.32f,0.66f,0.3f}:Col{0.27f,0.6f,0.27f};
    quad3(a.x-a.nx*gw,a.y-0.08f,a.z-a.nz*gw,a.x+a.nx*gw,a.y-0.08f,a.z+a.nz*gw,
          b.x+b.nx*gw,b.y-0.08f,b.z+b.nz*gw,b.x-b.nx*gw,b.y-0.08f,b.z-b.nz*gw,grass);
    // kerbs
    Col kerb=(i/4)%2?Col{0.92f,0.92f,0.92f}:Col{0.85f,0.18f,0.18f};
    quad3(a.x-a.nx*(ROAD_HALF+0.9f),a.y+0.01f,a.z-a.nz*(ROAD_HALF+0.9f),a.x-a.nx*ROAD_HALF,a.y+0.01f,a.z-a.nz*ROAD_HALF,
          b.x-b.nx*ROAD_HALF,b.y+0.01f,b.z-b.nz*ROAD_HALF,b.x-b.nx*(ROAD_HALF+0.9f),b.y+0.01f,b.z-b.nz*(ROAD_HALF+0.9f),kerb);
    quad3(a.x+a.nx*ROAD_HALF,a.y+0.01f,a.z+a.nz*ROAD_HALF,a.x+a.nx*(ROAD_HALF+0.9f),a.y+0.01f,a.z+a.nz*(ROAD_HALF+0.9f),
          b.x+b.nx*(ROAD_HALF+0.9f),b.y+0.01f,b.z+b.nz*(ROAD_HALF+0.9f),b.x+b.nx*ROAD_HALF,b.y+0.01f,b.z+b.nz*ROAD_HALF,kerb);
    // asphalt with subtle stripes
    Col road=(i/10)%2?Col{0.23f,0.23f,0.26f}:Col{0.26f,0.26f,0.29f};
    quad3(a.x-a.nx*ROAD_HALF,a.y+0.02f,a.z-a.nz*ROAD_HALF,a.x+a.nx*ROAD_HALF,a.y+0.02f,a.z+a.nz*ROAD_HALF,
          b.x+b.nx*ROAD_HALF,b.y+0.02f,b.z+b.nz*ROAD_HALF,b.x-b.nx*ROAD_HALF,b.y+0.02f,b.z-b.nz*ROAD_HALF,road);
    // edge lines
    quad3(a.x-a.nx*(ROAD_HALF-0.35f),a.y+0.04f,a.z-a.nz*(ROAD_HALF-0.35f),a.x-a.nx*(ROAD_HALF-0.65f),a.y+0.04f,a.z-a.nz*(ROAD_HALF-0.65f),
          b.x-b.nx*(ROAD_HALF-0.65f),b.y+0.04f,b.z-b.nz*(ROAD_HALF-0.65f),b.x-b.nx*(ROAD_HALF-0.35f),b.y+0.04f,b.z-b.nz*(ROAD_HALF-0.35f),{0.95f,0.95f,0.95f});
    quad3(a.x+a.nx*(ROAD_HALF-0.65f),a.y+0.04f,a.z+a.nz*(ROAD_HALF-0.65f),a.x+a.nx*(ROAD_HALF-0.35f),a.y+0.04f,a.z+a.nz*(ROAD_HALF-0.35f),
          b.x+b.nx*(ROAD_HALF-0.35f),b.y+0.04f,b.z+b.nz*(ROAD_HALF-0.35f),b.x+b.nx*(ROAD_HALF-0.65f),b.y+0.04f,b.z+b.nz*(ROAD_HALF-0.65f),{0.95f,0.95f,0.95f});
    // center dashes
    if((i/6)%2==0)
      quad3(a.x-a.nx*0.22f,a.y+0.04f,a.z-a.nz*0.22f,a.x+a.nx*0.22f,a.y+0.04f,a.z+a.nz*0.22f,
            b.x+b.nx*0.22f,b.y+0.04f,b.z+b.nz*0.22f,b.x-b.nx*0.22f,b.y+0.04f,b.z-b.nz*0.22f,{1,0.9f,0.3f});
    glEnd();
  }
  // start/finish checkered line + arch
  {
    Sample&s=g_track[0];
    for(int r=0;r<2;r++)for(int cI=0;cI<10;cI++){
      float lat=-ROAD_HALF+ (cI+0.5f)*(2*ROAD_HALF/10);
      float d=r*1.4f;
      float x=s.x+s.tx*d+s.nx*lat,z=s.z+s.tz*d+s.nz*lat;
      glPushMatrix();glTranslatef(x,s.y+0.06f,z);glRotatef(atan2f(s.tx,s.tz)*180/PI,0,1,0);
      box(0,0,0,2*ROAD_HALF/10,0.04f,1.4f,(r+cI)%2?Col{0.05f,0.05f,0.05f}:Col{1,1,1});
      glPopMatrix();
    }
    float hx=s.x,hz=s.z,hy=s.y;
    glPushMatrix();glTranslatef(hx,hy,hz);glRotatef(atan2f(s.tx,s.tz)*180/PI,0,1,0);
    box(-ROAD_HALF-1.6f,0,0,1.1f,8.5f,1.1f,{0.05f,0.45f,0.32f});
    box(ROAD_HALF+1.6f,0,0,1.1f,8.5f,1.1f,{0.05f,0.45f,0.32f});
    box(0,7.6f,0,(ROAD_HALF+1.6f)*2+1.2f,1.9f,1.0f,{0.05f,0.55f,0.38f});
    for(int i=0;i<12;i++)box(-8.8f+i*1.6f,8.55f,0.55f,1.55f,0.85f,0.08f,i%2?Col{0.05f,0.05f,0.05f}:Col{1,1,1});
    glPopMatrix();
    // crowd stands near start
    for(int side=-1;side<=1;side+=2){
      float sx=s.x+s.nx*side*(ROAD_HALF+15),sz=s.z+s.nz*side*(ROAD_HALF+15);
      glPushMatrix();glTranslatef(sx,s.y,sz);glRotatef(atan2f(s.tx,s.tz)*180/PI,0,1,0);
      for(int row=0;row<4;row++)box(0,row*1.1f,-row*1.4f*side,34,1.0f,1.5f,{0.55f,0.58f,0.65f});
      srand(42+side);
      for(int i=0;i<90;i++){
        int row=rand()%4;float px=-16+frand()*32;
        Col cc={0.3f+frand()*0.7f,0.3f+frand()*0.7f,0.3f+frand()*0.7f};
        sphere(px,row*1.1f+1.55f+sinf(g_time*6+i)*0.12f,-row*1.4f*side,0.42f,cc);
      }
      box(0,6.2f,-5.5f*side,36,0.4f,7,{0.8f,0.25f,0.2f});
      glPopMatrix();
    }
  }
  // scenery: trees, houses, billboards, barriers, tires
  Col walls[]={{0.95f,0.9f,0.8f},{0.85f,0.92f,0.98f},{0.98f,0.85f,0.8f},{0.88f,0.95f,0.85f}};
  Col boards[]={{0.95f,0.75f,0.1f},{0.1f,0.55f,0.85f},{0.9f,0.3f,0.45f},{0.1f,0.65f,0.4f}};
  for(int i=0;i<m;i+=9){
    Sample&s=g_track[i];
    float side=(i/9)%2?1:-1;
    float lat=side*(ROAD_HALF+13+((i*37)%14));
    float x=s.x+s.nx*lat,z=s.z+s.nz*lat;
    if(i%63==0)drawHouse(x,s.y-0.1f,z,atan2f(s.tx,s.tz)*180/PI+90,walls[(i/63)%4]);
    else if(i%45==0)drawBillboard(x,s.y-0.1f,z,atan2f(s.tx,s.tz)*180/PI+ (side>0?90:-90),boards[(i/45)%4],(i/45)%3);
    else drawTree(x,s.y-0.1f,z,0.9f+((i*13)%10)*0.09f);
    // tire stacks at corners
    if(s.curve>0.16f&&i%18==0){
      float tx2=s.x+s.nx*side*(ROAD_HALF+2.2f),tz2=s.z+s.nz*side*(ROAD_HALF+2.2f);
      cylinderX(tx2,s.y+0.45f,tz2,0.62f,0.5f,{0.9f,0.2f,0.2f});
      cylinderX(tx2,s.y+1.25f,tz2,0.62f,0.5f,{0.95f,0.95f,0.95f});
    }
  }
  // clouds + sun
  sphere(320,150,-430,24,{1,0.95f,0.55f});
  for(int i=0;i<9;i++){
    float cx=-380+i*95+sinf(g_time*0.05f+i)*8,cz=-380+((i*97)%700),cy=95+((i*31)%30);
    sphere(cx,cy,cz,11,{1,1,1});sphere(cx+10,cy-2,cz,8,{1,1,1});sphere(cx-10,cy-2,cz,8,{0.96f,0.98f,1});
  }
  // items
  for(auto&it:g_items){if(it.cool>0)continue;
    Sample&s=g_track[it.idx%m];
    float x=s.x+s.nx*it.lat,z=s.z+s.nz*it.lat;
    if(it.type==0){ // banana peel
      for(int k=0;k<4;k++){float a=k*PI/2+g_time*0.5f;
        glPushMatrix();glTranslatef(x,s.y+0.12f,z);glRotatef(a*180/PI,0,1,0);
        box(0.45f,0,0,0.9f,0.14f,0.3f,{1,0.85f,0.12f});glPopMatrix();}
      sphere(x,s.y+0.28f,z,0.24f,{1,0.9f,0.25f});
    }else{ // oil slick
      glColor4f(0.05f,0.05f,0.09f,0.9f);glBegin(GL_TRIANGLE_FAN);
      glVertex3f(x,s.y+0.07f,z);
      for(int k=0;k<=14;k++){float a=2*PI*k/14;glVertex3f(x+cosf(a)*1.7f,s.y+0.07f,z+sinf(a)*1.7f);}
      glEnd();
      sphere(x+0.5f,s.y+0.1f,z+0.3f,0.3f,{0.35f,0.4f,0.7f});
    }
  }
  // chickens
  for(auto&ch:g_chickens){
    Sample&s=g_track[ch.idx%m];
    float lat=sinf(g_time*0.55f+ch.phase)*(ROAD_HALF+3);
    float dir=cosf(g_time*0.55f+ch.phase)>0?1:-1;
    float x=s.x+s.nx*lat,z=s.z+s.nz*lat;
    float heading=atan2f(s.nx*dir,s.nz*dir);
    drawChicken(x,s.y,z,heading);
  }
  for(auto&c:g_cars)drawCar(c);
  // particles
  for(auto&p:g_parts){
    glPushMatrix();glTranslatef(p.x,p.y,p.z);glRotatef(g_time*260+p.x*40,1,1,0);
    box(0,0,0,p.size,p.size*0.4f,p.size,p.c);glPopMatrix();
  }
}
static void panel(float x,float y,float w,float h,float r,float g,float b,float a){
  glColor4f(r,g,b,a);glBegin(GL_QUADS);
  glVertex2f(x,y);glVertex2f(x+w,y);glVertex2f(x+w,y+h);glVertex2f(x,y+h);glEnd();
}
static std::string fmtTime(float t){
  if(t<0)return "--:--.-";
  int mi=(int)(t/60),se=(int)t%60,de=(int)((t-(int)t)*10);
  char b[32];snprintf(b,sizeof b,"%d:%02d.%d",mi,se,de);return b;
}
static const char* posSuffix(int p){return p==1?"ST":p==2?"ND":p==3?"RD":"TH";}
static void drawHUD(){
  glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
  glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
  glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  Car&p=g_cars[0];
  // top-left position + lap
  panel(16,14,250,104,0,0,0,0.45f);
  char buf[128];
  snprintf(buf,sizeof buf,"%d%s / 8",p.position,posSuffix(p.position));
  drawTextShadow(30,24,5.2f,buf,1,0.9f,0.25f);
  snprintf(buf,sizeof buf,"LAP %d/%d",(int)clampf(p.lap,1,TOTAL_LAPS),TOTAL_LAPS);
  drawTextShadow(30,72,3.2f,buf,1,1,1);
  // top-center time
  panel(W/2-150,14,300,66,0,0,0,0.45f);
  drawTextC(W/2,24,3.4f,"TIME "+fmtTime(g_raceTime),1,1,1);
  drawTextC(W/2,54,2.2f,"BEST "+fmtTime(p.bestLap),0.75f,1,0.85f);
  // leaderboard right
  panel(W-246,14,230,196,0,0,0,0.45f);
  std::vector<Car*> order;for(auto&c:g_cars)order.push_back(&c);
  std::sort(order.begin(),order.end(),[](Car*a,Car*b){return a->position<b->position;});
  for(int i=0;i<8;i++){
    float y=24+i*23;
    if(order[i]->isPlayer)panel(W-240,y-2,218,21,0.05f,0.5f,0.35f,0.75f);
    snprintf(buf,sizeof buf,"%d %s",i+1,order[i]->name.c_str());
    drawText(W-232,y,2.0f,buf,1,1,1);
  }
  // speedometer bottom-right
  panel(W-270,H-150,254,134,0,0,0,0.5f);
  int kmh=(int)fabsf(p.speed*3.6f);
  snprintf(buf,sizeof buf,"%d",kmh);
  drawTextShadow(W-248,H-132,8.5f,buf,1,1,1);
  drawText(W-118,H-78,2.6f,"KM/H",0.8f,0.9f,1);
  // nitro bar
  panel(W-248,H-46,210,20,0.15f,0.15f,0.2f,0.9f);
  panel(W-248,H-46,210*p.nitro/100.0f,20,p.boosting?1:0.15f,p.boosting?0.55f:0.65f,1,0.95f);
  drawTextC(W-143,H-43,1.9f,"NITRO",1,1,1);
  // minimap bottom-left
  float mx=26,my=H-196,ms=168;
  panel(mx-8,my-8,ms+16,ms+16,0,0,0,0.45f);
  float minx=1e9,maxx=-1e9,minz=1e9,maxz=-1e9;
  for(auto&s:g_track){minx=std::min(minx,s.x);maxx=std::max(maxx,s.x);minz=std::min(minz,s.z);maxz=std::max(maxz,s.z);}
  auto mapX=[&](float x){return mx+(x-minx)/(maxx-minx)*ms;};
  auto mapY=[&](float z){return my+(z-minz)/(maxz-minz)*ms;};
  glColor3f(0.9f,0.9f,0.9f);glLineWidth(3);glBegin(GL_LINE_LOOP);
  for(size_t i=0;i<g_track.size();i+=6)glVertex2f(mapX(g_track[i].x),mapY(g_track[i].z));
  glEnd();glLineWidth(1);
  for(auto&c:g_cars){
    if(c.isPlayer){glColor3f(0.2f,1,0.5f);}
    else glColor3f(c.col.r,c.col.g,c.col.b);
    float px=mapX(c.x),py=mapY(c.z),r=c.isPlayer?6:4.5f;
    glBegin(GL_QUADS);glVertex2f(px-r,py-r);glVertex2f(px+r,py-r);glVertex2f(px+r,py+r);glVertex2f(px-r,py+r);glEnd();
  }
  // banner / countdown
  if(g_state==COUNTDOWN){
    int n=(int)ceilf(g_countT-0.6f);
    panel(0,H/2-120,W,190,0,0,0,0.35f);
    if(n>=1){snprintf(buf,sizeof buf,"%d",n);drawTextC(W/2,H/2-95,15,buf,1,0.85f,0.2f);}
    drawTextC(W/2,H/2+28,3.4f,"GET READY... WATCH FOR BANANAS AND CHICKENS!",1,1,1);
    // start lights
    for(int i=0;i<3;i++){
      float cx=W/2-70+i*70,cy=H/2-150;
      bool on=(3-n)>=i;
      glColor3f(on?0.95f:0.3f,on?0.15f:0.3f,0.15f);
      glBegin(GL_TRIANGLE_FAN);glVertex2f(cx,cy);
      for(int k=0;k<=16;k++){float a=2*PI*k/16;glVertex2f(cx+cosf(a)*24,cy+sinf(a)*24);}glEnd();
    }
  }else if(g_bannerT>0&&!g_banner.empty()){
    drawTextC(W/2+2,102,4.6f,g_banner,0,0,0);
    drawTextC(W/2,100,4.6f,g_banner,1,0.9f,0.3f);
  }
  if(p.offroad&&g_state==RACE)drawTextC(W/2,H-64,2.8f,"OFF ROAD! SLOW!",1,0.55f,0.3f);
  drawText(18,H-30,2.0f,"WASD DRIVE  SHIFT NITRO  SPACE DRIFT  H HORN  C CAMERA  R RESET  P PAUSE",0.92f,0.95f,0.92f);
  glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);
  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
}
static void drawMenuOrFinish(){
  glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
  glOrtho(0,W,H,0,-1,1);glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
  glDisable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  char buf[160];
  if(g_state==MENU){
    panel(0,0,W,190,0,0,0,0.32f);
    drawTextC(W/2+3,43,11,"PORAG CAR RACE",0,0,0);
    drawTextC(W/2,40,11,"PORAG CAR RACE",1,0.9f,0.25f);
    drawTextC(W/2,132,3.2f,"FUNNY 3D RACING - 8 CARS - BANANAS - CHICKENS - NITRO!",1,1,1);
    panel(W/2-330,H-300,660,282,0,0,0,0.55f);
    drawTextC(W/2,H-282,4.6f,"ENTER - START RACE",0.55f,1,0.65f);
    snprintf(buf,sizeof buf,"D - DIFFICULTY: %s",g_diff==0?"EASY":g_diff==1?"NORMAL":"HARD");
    drawTextC(W/2,H-232,3.6f,buf,1,0.92f,0.45f);
    snprintf(buf,sizeof buf,"T - TRACK: %s",g_trackId==0?"PORAG PARK":"BANANA BAY");
    drawTextC(W/2,H-192,3.6f,buf,1,1,1);
    drawTextC(W/2,H-142,2.7f,"WASD / ARROWS DRIVE    SHIFT NITRO    SPACE DRIFT",0.9f,0.95f,1);
    drawTextC(W/2,H-108,2.7f,"H HORN    C CAMERA    R RESET    P PAUSE    ESC QUIT",0.9f,0.95f,1);
    drawTextC(W/2,H-66,2.7f,"3 LAPS - BEAT TURBO TUKTU AND BANANA BABLU!",1,0.85f,0.5f);
  }else if(g_state==FINISH){
    panel(W/2-360,86,720,520,0,0,0,0.62f);
    Car&p=g_cars[0];
    drawTextC(W/2,112,7,"RACE FINISHED!",1,0.9f,0.25f);
    snprintf(buf,sizeof buf,"YOU ARE %d%s!",p.position,posSuffix(p.position));
    drawTextC(W/2,182,5.4f,buf,p.position==1?0.55f:1,p.position==1?1:0.85f,0.5f);
    std::vector<Car*> order;for(auto&c:g_cars)order.push_back(&c);
    std::sort(order.begin(),order.end(),[](Car*a,Car*b){return a->position<b->position;});
    for(int i=0;i<8;i++){
      float y=252+i*34;
      if(order[i]->isPlayer)panel(W/2-320,y-3,640,30,0.05f,0.5f,0.35f,0.8f);
      snprintf(buf,sizeof buf,"%d. %-18s %s",i+1,order[i]->name.c_str(),
               order[i]->finishTime>0?fmtTime(order[i]->finishTime).c_str():"RACING...");
      drawText(W/2-300,y,3.0f,buf,1,1,1);
    }
    snprintf(buf,sizeof buf,"YOUR BEST LAP: %s",fmtTime(p.bestLap).c_str());
    drawTextC(W/2,536,3.0f,buf,0.8f,1,0.9f);
    drawTextC(W/2,566,3.2f,"ENTER - RACE AGAIN      Q - MENU",1,1,1);
  }else if(g_state==PAUSED){
    panel(0,H/2-110,W,190,0,0,0,0.5f);
    drawTextC(W/2,H/2-70,7,"PAUSED",1,1,1);
    drawTextC(W/2,H/2+18,3.2f,"P - RESUME      Q - MENU",1,1,1);
  }
  glDisable(GL_BLEND);glEnable(GL_DEPTH_TEST);
  glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);
}

static float g_camX=0,g_camY=8,g_camZ=0,g_camHeading=0;
static void renderFrame(){
  Car&p=g_cars[0];
  float fx=sinf(p.heading),fz=cosf(p.heading);
  float tx,ty,tz,lx,ly,lz,fov=62;
  if(g_state==MENU){
    float a=g_time*0.14f;
    tx=p.x+sinf(a)*13;tz=p.z+cosf(a)*13;ty=p.y+5.0f;
    lx=p.x;ly=p.y+1.2f;lz=p.z;
    g_camX=tx;g_camY=ty;g_camZ=tz;
  }else{
    float back=g_camMode==0?11.5f:(g_camMode==1?7.0f:0.1f);
    float up=g_camMode==0?4.6f:(g_camMode==1?2.8f:34.0f);
    if(g_camMode==2){tx=p.x-fx*2;tz=p.z-fz*2;ty=p.y+up;}
    else{tx=p.x-fx*back;tz=p.z-fz*back;ty=p.y+up;}
    float k=1-powf(0.0001f,1.0f/60.0f);
    float camDist=sqrtf((tx-g_camX)*(tx-g_camX)+(tz-g_camZ)*(tz-g_camZ));
    if(g_state==COUNTDOWN||camDist>28){g_camX=tx;g_camY=ty;g_camZ=tz;}
    else{g_camX=lerpf(g_camX,tx,k*0.55f);g_camY=lerpf(g_camY,ty,k*0.55f);g_camZ=lerpf(g_camZ,tz,k*0.55f);}
    lx=p.x+fx*9;lz=p.z+fz*9;ly=p.y+1.4f;
    if(g_camMode==2){lx=p.x+fx*4;lz=p.z+fz*4;ly=p.y;}
    fov=62+clampf(fabsf(p.speed)/40.0f,0,1)*13+(p.boosting?6:0);
  }
  glViewport(0,0,W,H);
  glMatrixMode(GL_PROJECTION);glLoadIdentity();
  float aspect=(float)W/H;float t=tanf(fov*PI/360.0f);
  glFrustum(-t*aspect*0.1f,t*aspect*0.1f,-t*0.1f,t*0.1f,0.1f,900.0f);
  glMatrixMode(GL_MODELVIEW);glLoadIdentity();
  // lookAt
  float ex=g_camX,ey=g_camY,ez=g_camZ;
  float zx=ex-lx,zy=ey-ly,zz=ez-lz;float zl=sqrtf(zx*zx+zy*zy+zz*zz)+1e-5f;zx/=zl;zy/=zl;zz/=zl;
  float xx=zz*0-1*zy,xy=0, xz=0; // cross(up(0,1,0), z) = (1*zz-0, 0, -zx) computed below properly
  xx=zz;xy=0;xz=-zx;float xl=sqrtf(xx*xx+xz*xz)+1e-5f;xx/=xl;xz/=xl;
  float yx=zy*xz-zz*xy,yy=zz*xx-zx*xz,yz=zx*xy-zy*xx;
  float m[16]={xx,yx,zx,0, xy,yy,zy,0, xz,yz,zz,0, 0,0,0,1};
  glMultMatrixf(m);
  glTranslatef(-ex,-ey,-ez);
  glEnable(GL_DEPTH_TEST);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
  drawScene();
  glDisable(GL_BLEND);
  if(g_state==MENU||g_state==FINISH||g_state==PAUSED)drawMenuOrFinish();
  if(g_state==COUNTDOWN||g_state==RACE||g_state==PAUSED)drawHUD();
  if(g_state==FINISH)drawHUD();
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
  g_diff=0;g_trackId=0;resetRace();
  printf("track_len=%.0f samples=%zu cars=%zu items=%zu chickens=%zu\n",g_trackLen,g_track.size(),g_cars.size(),g_items.size(),g_chickens.size());
  // countdown -> race
  Input none;
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  bool ok=g_state==RACE;
  printf("countdown_to_race=%d\n",ok?1:0);
  // nitro test
  Car&p=g_cars[0];p.speed=10;p.vx=sinf(p.heading)*10;p.vz=cosf(p.heading)*10;p.nitro=100;
  Input ni;ni.up=true;ni.nitro=true;float n0=p.nitro;
  driveCar(p,ni,0.5f,false);
  bool nitroOk=p.nitro<n0&&p.boosting;
  printf("nitro=%d (%.0f->%.0f)\n",nitroOk?1:0,n0,p.nitro);
  // collision test: place two cars overlapping
  g_cars[1].x=p.x+1.0f;g_cars[1].z=p.z;g_cars[1].vx=-8;g_cars[1].vz=0;p.vx=8;p.vz=0;
  float before=fabsf(g_cars[1].x-p.x);
  carCollisions();
  float after=fabsf(g_cars[1].x-p.x);
  bool colOk=after>before;
  printf("collision_push=%d (%.2f->%.2f)\n",colOk?1:0,before,after);
  // full race simulation, player on autopilot (same AI), max 12 min sim
  resetRace();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  float simT=0;int maxLap=1;
  while(g_state==RACE&&simT<720){
    g_time+=1/30.0f;updateRace(1/30.0f,none,true);simT+=1/30.0f;
    maxLap=std::max(maxLap,g_cars[0].lap);
  }
  bool finishOk=g_state==FINISH&&g_cars[0].finished;
  int aiFinished=0;for(auto&c:g_cars)if(!c.isPlayer&&c.finished)aiFinished++;
  // positions are a permutation 1..8
  bool posOk=true;bool seen[9]={};
  for(auto&c:g_cars){if(c.position<1||c.position>8||seen[c.position])posOk=false;seen[c.position]=true;}
  printf("race_finish=%d sim_time=%.1f player_pos=%d player_bestlap=%.1f ai_finished=%d positions_ok=%d laps_seen=%d\n",
         finishOk?1:0,simT,g_cars[0].position,g_cars[0].bestLap,aiFinished,posOk?1:0,maxLap);
  // second track builds + AI progresses
  g_trackId=1;resetRace();
  for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  float prog0=g_cars[1].progress;
  for(int i=0;i<1800;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
  bool track2Ok=g_cars[1].progress>prog0+400;
  printf("track2_ai_progress=%d (%.0f->%.0f)\n",track2Ok?1:0,prog0,g_cars[1].progress);
  bool all=ok&&nitroOk&&colOk&&finishOk&&posOk&&track2Ok;
  printf(all?"ALL TESTS PASS\n":"TESTS FAILED\n");
  return all?0:1;
}
int main(int argc,char** argv){
  srand((unsigned)time(nullptr));
  bool test=false;std::string shotMode,shotPath;
  for(int i=1;i<argc;i++){
    if(!strcmp(argv[i],"--test"))test=true;
    else if(!strcmp(argv[i],"--shot")&&i+2<argc){shotMode=argv[++i];shotPath=argv[++i];}
    else if(!strcmp(argv[i],"--help")){printf("Porag Car Race\nUsage: porag-car-race [--test] [--shot menu|start|race|finish file.ppm]\nControls: WASD/arrows drive, Shift nitro, Space drift, H horn, C camera, R reset, P pause, Esc quit\n");return 0;}
  }
  if(test)return runTest();
  if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO)!=0){fprintf(stderr,"SDL init failed: %s\n",SDL_GetError());return 1;}
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,24);
  SDL_Window* win=SDL_CreateWindow("Porag Car Race",SDL_WINDOWPOS_CENTERED,SDL_WINDOWPOS_CENTERED,W,H,SDL_WINDOW_OPENGL|SDL_WINDOW_RESIZABLE);
  if(!win){fprintf(stderr,"Window failed: %s\n",SDL_GetError());return 1;}
  SDL_GLContext ctx=SDL_GL_CreateContext(win);
  if(!ctx){fprintf(stderr,"GL context failed: %s\n",SDL_GetError());return 1;}
  initAudio();
  resetRace();g_state=MENU;
  if(!shotMode.empty()){
    // deterministic staged screenshots with simulated driving
    srand(777);
    if(shotMode=="menu"){g_time=2.0f;renderFrame();}
    else{
      resetRace();
      Input none;
      for(int i=0;i<300&&g_state==COUNTDOWN;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
      if(shotMode=="top")g_camMode=2;
      int frames=shotMode=="start"?30:((shotMode=="race"||shotMode=="top")?1500:100000);
      for(int i=0;i<frames&&g_state==RACE;i++){g_time+=1/30.0f;updateRace(1/30.0f,none,true);}
      if(shotMode=="race"){g_cars[0].nitro=80;banner("OVERTAKE! NOW 3RD!",2);}
      for(int i=0;i<90;i++)renderFrame(); // let chase camera settle like real play
    }
    bool ok=saveShot(shotPath.c_str());
    printf("shot %s -> %s %s state=%d pos=%d lap=%d player=%.1f,%.1f,%.1f heading=%.2f cam=%.1f,%.1f,%.1f\n",shotMode.c_str(),shotPath.c_str(),ok?"OK":"FAIL",(int)g_state,g_cars[0].position,g_cars[0].lap,g_cars[0].x,g_cars[0].y,g_cars[0].z,g_cars[0].heading,g_camX,g_camY,g_camZ);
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
          if(k==SDLK_RETURN||k==SDLK_KP_ENTER){resetRace();}
          if(k==SDLK_d)g_diff=(g_diff+1)%3;
          if(k==SDLK_t){g_trackId=(g_trackId+1)%2;resetRace();g_state=MENU;}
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
          if(k==SDLK_r&&(g_state==RACE)){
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
      // fixed-ish substeps for stable physics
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
