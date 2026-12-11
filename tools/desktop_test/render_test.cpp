#include "engine.h"
#include <EGL/egl.h>
#include <cstdio>
using namespace chv;
int main(int argc,char**argv){
  EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY); EGLint maj,min; if(!eglInitialize(d,&maj,&min)){printf("egl init fail\n");return 2;}
  eglBindAPI(EGL_OPENGL_ES_API);
  EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
  EGLConfig cfg; EGLint n; eglChooseConfig(d,ca,&cfg,1,&n); if(!n){printf("no cfg\n");return 3;}
  EGLint pa[]={EGL_WIDTH,800,EGL_HEIGHT,600,EGL_NONE}; EGLSurface s=eglCreatePbufferSurface(d,cfg,pa);
  EGLint xa[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE}; EGLContext c=eglCreateContext(d,cfg,EGL_NO_CONTEXT,xa);
  if(!eglMakeCurrent(d,s,s,c)){printf("makecurrent fail\n");return 4;}
  printf("GL: %s\n",glGetString(GL_VERSION));
  std::vector<int32_t> cps; std::vector<float> adv; for(int i=32;i<400;i++){cps.push_back(i);adv.push_back(0.55f);}
  int cols=20; int rows=(cps.size()+cols-1)/cols; std::vector<uint8_t> al(64*cols*64*rows,0);
  for(int g=0;g<(int)cps.size();g++){int cx=(g%cols)*64,cy=(g/cols)*64; for(int y=14;y<46;y++)for(int x=12;x<30;x++) al[(cy+y)*64*cols+cx+x]=255;}
  setFontAtlas(al.data(),64*cols,64*rows,64,10,46,40.f,0.72f,cols,cps.data(),adv.data(),(int)cps.size());
  Engine e; e.onSurfaceCreated(); e.onSurfaceChanged(800,600);
  std::string err; if(!e.load(argv[1],err)){printf("load fail %s\n",err.c_str());return 5;}
  e.setBackground(0,0,0); e.draw();
  printf("stats %s\n",e.stats().c_str());
  for(int mode=0;mode<3;mode++){
    e.setLineMode(mode,1.f); e.draw();
    std::vector<uint8_t> px(800*600*4); glReadPixels(0,0,800,600,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
    long lit=0; for(size_t i=0;i<px.size();i+=4) if(px[i]|px[i+1]|px[i+2]) lit++;
    printf("mode %d lit pixels=%ld err=%x\n",mode,lit,glGetError());
    if(mode==0){FILE*f=fopen("out.ppm","wb");fprintf(f,"P6\n800 600\n255\n");for(int y=599;y>=0;y--)for(int x=0;x<800;x++){fwrite(&px[(y*800+x)*4],1,3,f);}fclose(f);}
  }
  e.setDimTool(true); e.crosshair(400,300,true); e.dimCommit(); e.crosshair(500,350,true); printf("commit=%d\n",e.dimCommit()); e.draw(); printf("glerr=%x dims=%d\n",glGetError(),e.dimCount());
  return 0;
}
