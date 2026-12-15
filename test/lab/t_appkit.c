/* SPDX-License-Identifier: BSD-2-Clause: step N of Reef AppKit: ./t_appkit 0 classes, 1 sharedApplication, 2 NSWindow, 3 NSTextField, 4 show and display */
int dprintf(int,const char*,...);
#include <dlfcn.h>
typedef void *id; typedef struct{double x,y,w,h;} R;
static id (*gc)(const char*); static void*(*sel)(const char*); static id (*send)(id,void*,...);
#define S(x) sel(x)
static const char* D(id o){ return o?(const char*)send(send(o,S("description")),S("UTF8String")):"(nil)"; }
int main(int argc,char**argv){
  int step=argc>1?argv[1][0]-'0':0;
  void*h=dlopen("/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit",RTLD_LAZY|RTLD_GLOBAL); if(!h){dprintf(2,"dlopen: %s\n",dlerror());return 1;}
  void *oc=dlopen("/usr/lib/libobjc.A.dylib",RTLD_NOW);
  gc=dlsym(oc,"objc_getClass"); sel=dlsym(oc,"sel_registerName"); send=dlsym(oc,"objc_msgSend");
  dprintf(2,"classes: NSApplication=%p NSWindow=%p NSTextField=%p NSButton=%p NSView=%p\n",gc("NSApplication"),gc("NSWindow"),gc("NSTextField"),gc("NSButton"),gc("NSView"));
  if(step<1) return 0;
  id pool=0;
  id app=send(gc("NSApplication"),S("sharedApplication")); dprintf(2,"NSApp=%p\n",app);
  if(step<2) return 0;
  id (*initw)(id,void*,R,unsigned long,unsigned long,char)=(void*)dlsym(oc,"objc_msgSend");
  R r={100,100,400,300};
  id w=initw(send(gc("NSWindow"),S("alloc")),S("initWithContentRect:styleMask:backing:defer:"),r,15,2,0); dprintf(2,"NSWindow=%p\n",w);
  if(step<3) return 0;
  id (*initf)(id,void*,R)=(void*)dlsym(oc,"objc_msgSend"); R fr={20,200,200,24};
  id tf=initf(send(gc("NSTextField"),S("alloc")),S("initWithFrame:"),fr); dprintf(2,"NSTextField=%p\n",tf);
  send(tf,S("setStringValue:"),send(gc("NSString"),S("stringWithUTF8String:"),"Hello from reef AppKit on darwinator"));
  dprintf(2,"stringValue=%s\n",D(send(tf,S("stringValue"))));
  send(send(w,S("contentView")),S("addSubview:"),tf);
  if(step<4) return 0;
  send(w,S("makeKeyAndOrderFront:"),0); dprintf(2,"ordered front\n");
  send(w,S("displayIfNeeded")); dprintf(2,"displayed\n");
  { int (*run)(void*,double,unsigned char)=dlsym(RTLD_DEFAULT,"CFRunLoopRunInMode"); void **mode=dlsym(RTLD_DEFAULT,"kCFRunLoopDefaultMode");
    int secs=argc>2?argv[2][0]-'0':8; dprintf(2,"running the run loop for %d s\n",secs); int r=run(*mode,(double)secs,0); dprintf(2,"run loop returned %d\n",r); }
  return 0;}
