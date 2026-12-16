#include "../ToolInstrument.h"
#include <cstdio>
using namespace poshten;
struct R { bool nan=false; float pk=0; double dc=0; int clicks=0; };
R test(double fs, AllParams p, float bend, float vel){
  Instrument e; e.setParams(p); e.prepare(fs); e.setSustain(1);
  int n=(int)(fs*3); std::vector<float> L(n),Rr(n);
  for(int k=0;k<12;k++) e.noteOn(21+k*7, vel);
  int pos=0; while(pos<n){ int b=std::min(256,n-pos); if(pos>n/3) e.setPitchBend(bend); e.process(&L[pos],&Rr[pos],b); pos+=b; }
  R r; double s=0; float prev=0;
  for(int i=0;i<n;i++){ if(!std::isfinite(L[i])) r.nan=true; r.pk=std::max(r.pk,std::fabs(L[i])); s+=L[i]; if(std::fabs(L[i]-prev)>0.5f) r.clicks++; prev=L[i]; }
  r.dc=s/n; return r;
}
int main(){
  struct C{const char* name; void(*f)(AllParams&);} cs[]={
   {"default",[](AllParams&){}},
   {"hammer 100%, dyn 100%",[](AllParams& p){p.hammerHardness=1;p.dynamicRange=1;}},
   {"inharm 100%, strings 0%",[](AllParams& p){p.inharmonicity=1;p.stringCondition=0;}},
   {"age 100% imperf 100% tuning 0%",[](AllParams& p){p.age=1;p.imperfection=1;p.tuningStability=0;p.detuning=1;}},
   {"soundboard/cab/symp 100%",[](AllParams& p){p.soundboard=1;p.cabinet=1;p.sympathetic=1;}},
   {"harmonics 1",[](AllParams& p){p.harmonics=1;}},
   {"osc reso 100% drive 100%",[](AllParams& p){for(int o=0;o<2;o++){p.synth.level[o]=1;p.synth.resonance[o]=1;p.synth.drive[o]=1;p.synth.cutoff[o]=20000;}}},
   {"osc reso 100% cutoff 20Hz",[](AllParams& p){for(int o=0;o<2;o++){p.synth.level[o]=1;p.synth.resonance[o]=1;p.synth.cutoff[o]=20;}}},
   {"reverb cathedral 100%",[](AllParams& p){p.reverbMode=2;p.reverbMix=1;}},
   {"piano ADSR R=10s",[](AllParams& p){p.pianoR=10; p.pianoA=5;}},
  };
  for(double fs: {44100.0, 48000.0, 96000.0, 192000.0})
   for(auto& c: cs){ AllParams p; p.pitchBendRange=24; c.f(p);
     for(float bend: {0.f,1.f,-1.f}){ R r=test(fs,p,bend,1.0f);
       if(r.nan||r.pk>0.999f||std::fabs(r.dc)>0.01||r.clicks>0 || (fs==48000&&bend==0))
         printf("%6.0f %-32s bend %+2.0f  NaN:%s peak %.3f DC %+.4f skokovi %d\n",fs,c.name,bend*24,r.nan?"DA":"ne",r.pk,r.dc,r.clicks); } }
}
