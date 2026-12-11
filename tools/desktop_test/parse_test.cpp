#include "builder.h"
#include <cstdio>
using namespace chv;
int main(int argc,char**argv){
  std::vector<uint8_t> a(64*64*4,0); std::vector<int32_t> cps; std::vector<float> adv;
  for(int i=32;i<400;i++){cps.push_back(i);adv.push_back(0.55f);}
  int cols=20; int rows=(cps.size()+cols-1)/cols; std::vector<uint8_t> al(64*cols*64*rows,0);
  for(size_t i=0;i<al.size();i++) al[i]=((i/7)%3==0)?255:0;
  setFontAtlas(al.data(),64*cols,64*rows,64,10,46,40.f,0.72f,cols,cps.data(),adv.data(),(int)cps.size());
  Scene s; Progress p; std::string err;
  bool ok=loadDxfFile(argv[1],s,p,err);
  printf("ok=%d err=%s layers=%zu lines=%lu tris=%lu texts=%lu ents=%lu snaps=%zu\n",ok,err.c_str(),s.layers.size(),s.nLines,s.nTris,s.nTexts,s.nEntities,s.snaps.size());
  printf("origin %.2f %.2f ext %.2f %.2f %.2f %.2f\n",s.ox,s.oy,s.minx,s.miny,s.maxx,s.maxy);
  for(auto&l:s.layers){size_t n=0;for(auto&c:l.lineChunks)n+=c.data.size();size_t t=0;for(auto&c:l.textChunks)t+=c.data.size();size_t tr=0;for(auto&c:l.triChunks)tr+=c.data.size();printf(" layer %s lines=%zu texts=%zu triv=%zu\n",l.name.c_str(),n,t,tr);}
  return !ok;
}
