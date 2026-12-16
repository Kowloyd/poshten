#include "../ToolInstrument.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
using namespace poshten;
static long rssKB(){ std::ifstream f("/proc/self/status"); std::string l; while(std::getline(f,l)) if(l.rfind("VmRSS:",0)==0) return std::stol(l.substr(6)); return 0; }
// scenario: n notes held with sustain, piano/synth on/off; returns % of one core realtime
double run(double fs,int nNotes,bool piano,bool synth,int block,float* peakOut){
  AllParams p; p.pianoLevel=piano?1.f:0.f; p.synth.level[0]=synth?0.6f:0; p.synth.level[1]=synth?0.4f:0;
  p.synth.wave[0]=(int)OscWave::SuperSaw; p.synth.wave[1]=(int)OscWave::Strings; p.reverbMix=0.2f;
  Instrument e; e.setParams(p); e.prepare(fs);
  std::vector<float> L(block),R(block); e.setSustain(1);
  const int total=(int)(fs*6); int pos=0; float pk=0;
  auto t0=std::chrono::steady_clock::now();
  int k=0;
  while(pos<total){
    if(k<nNotes && pos>=k*(int)(fs*0.05)){ e.noteOn(24+(k*29)%80, 0.5f+0.4f*((k*13)%10)/10.f); k++; }
    e.process(L.data(),R.data(),block); for(int i=0;i<block;i++) pk=std::max(pk,std::max(std::fabs(L[i]),std::fabs(R[i])));
    pos+=block;
  }
  double t=std::chrono::duration<double>(std::chrono::steady_clock::now()-t0).count();
  if(peakOut)*peakOut=pk;
  return 100.0*t/6.0;
}
int main(){
  long r0=rssKB();
  { Instrument* e=new Instrument(); AllParams p; e->setParams(p); long a=rssKB(); e->prepare(48000); long b=rssKB(); printf("RAM: engine object %.1f MB, after prepare(48k) +%.1f MB\n",(a-r0)/1024.0,(b-a)/1024.0); e->prepare(96000); printf("RAM after prepare(96k) total %.1f MB\n",(rssKB()-r0)/1024.0); e->prepare(192000); printf("RAM after prepare(192k) total %.1f MB\n",(rssKB()-r0)/1024.0); delete e; }
  struct S{const char* n; double fs; int notes; bool pi,sy; int blk;} sc[]={
   {"piano 8 nota 48k",48000,8,1,0,256},{"piano 32 nota 48k",48000,32,1,0,256},{"piano 64 nota 48k",48000,64,1,0,256},
   {"osc 32 nota 48k",48000,32,0,1,256},{"piano+osc 32 nota 48k",48000,32,1,1,256},{"piano+osc 64 nota 48k",48000,64,1,1,256},
   {"piano+osc 32 nota 96k",96000,32,1,1,256},{"piano 32 nota 48k blok 32",48000,32,1,0,32},{"piano 32 nota 48k blok 2048",48000,32,1,0,2048}};
  for(auto& s:sc){ float pk; double c=run(s.fs,s.notes,s.pi,s.sy,s.blk,&pk); printf("CPU %-28s %6.1f %% jednog jezgra   peak %.2f%s\n",s.n,c,pk,pk>0.9f?"  <-- soft clip":""); }
}
