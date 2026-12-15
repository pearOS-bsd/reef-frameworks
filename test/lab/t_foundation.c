/* SPDX-License-Identifier: BSD-2-Clause: 15 small cases of Reef Foundation: ./t_foundation N (1 NSArray ... 15 NSTimeZone, 16 and up: see the switch) */
int dprintf(int,const char*,...);
#include <dlfcn.h>
typedef void *id;
static id (*gc)(const char*); static void*(*sel)(const char*); static id (*send)(id,void*,...);
#define S(x) sel(x)
static const char* D(id o){ return o?(const char*)send(send(o,S("description")),S("UTF8String")):"(nil)"; }
static id str(const char*c){ return send(gc("NSString"),S("stringWithUTF8String:"),c); }
int main(int argc,char**argv){
  int c=argc>1?(argv[1][1]?(argv[1][0]-48)*10+argv[1][1]-48:argv[1][0]-48):0;
  dlopen("/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation",RTLD_LAZY|RTLD_GLOBAL); if(!dlopen("/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation",RTLD_LAZY|RTLD_GLOBAL)){dprintf(2,"FN: %s\n",dlerror());return 3;}
  void *oc=dlopen("/usr/lib/libobjc.A.dylib",RTLD_NOW);
  gc=dlsym(oc,"objc_getClass"); sel=dlsym(oc,"sel_registerName"); send=dlsym(oc,"objc_msgSend");
  switch(c){
  case 1:{ id o[2]={str("a"),str("b")}; id a=send(gc("NSArray"),S("arrayWithObjects:count:"),o,(long)2); dprintf(2,"NSArray: %s count=%ld\n",D(a),(long)send(a,S("count"))); break;}
  case 2:{ id n=send(gc("NSNumber"),S("numberWithInt:"),42); dprintf(2,"NSNumber: %s\n",D(n)); break;}
  case 3:{ id d=send(gc("NSDictionary"),S("dictionaryWithObject:forKey:"),str("v"),str("k")); dprintf(2,"NSDictionary: %s\n",D(d)); break;}
  case 4:{ id o[2]={str("x"),str("y\xc3\xa9")}; id a=send(gc("NSArray"),S("arrayWithObjects:count:"),o,(long)2); id e=0; id data=send(gc("NSJSONSerialization"),S("dataWithJSONObject:options:error:"),a,0L,&e); dprintf(2,"JSON data=%p err=%s\n",data,D(e)); if(data){ id s=send(send(gc("NSString"),S("alloc")),S("initWithData:encoding:"),data,4L); dprintf(2,"JSON: %s\n",D(s)); } break;}
  case 5:{ id fm=send(gc("NSFileManager"),S("defaultManager")); dprintf(2,"cwd=%s exists(/etc/passwd)=%d exists(/nope)=%d\n",D(send(fm,S("currentDirectoryPath"))),(int)(long)send(fm,S("fileExistsAtPath:"),str("/etc/passwd")),(int)(long)send(fm,S("fileExistsAtPath:"),str("/nope"))); break;}
  case 6:{ id dt=send(gc("NSDate"),S("dateWithTimeIntervalSince1970:"),0.0); dprintf(2,"NSDate(0): %s\n",D(dt)); break;}
  case 7:{ id data=send(str("hello reef"),S("dataUsingEncoding:"),4L); dprintf(2,"base64: %s\n",D(send(data,S("base64EncodedStringWithOptions:"),0L))); break;}
  case 8:{ id d=send(gc("NSMutableDictionary"),S("dictionary")); send(d,S("setObject:forKey:"),str("v"),str("k")); dprintf(2,"NSMutableDictionary: %s\n",D(d)); break;}
  case 9:{ id rl=send(gc("NSRunLoop"),S("currentRunLoop")); dprintf(2,"runloop=%p\n",rl); break;}
  case 10:{ id u=send(gc("NSURL"),S("URLWithString:"),str("https://example.com/a/b?x=1")); dprintf(2,"NSURL host=%s path=%s\n",D(send(u,S("host"))),D(send(u,S("path")))); break;}
  case 11:{ id p=send(gc("NSPredicate"),S("predicateWithFormat:"),str("SELF == 1")); dprintf(2,"NSPredicate=%p\n",p); break;}
  case 12:{ id f=send(gc("NSNumberFormatter"),S("new")); dprintf(2,"NSNumberFormatter=%p\n",f); break;}
  case 13:{ id l=send(gc("NSLocale"),S("currentLocale")); dprintf(2,"locale=%s\n",D(l)); break;}
  case 14:{ id r=send(gc("NSRegularExpression"),S("regularExpressionWithPattern:options:error:"),str("a+"),0L,0L); dprintf(2,"regex=%p\n",r); break;}
  case 15:{ id t=send(gc("NSTimeZone"),S("systemTimeZone")); dprintf(2,"tz=%s\n",D(t)); break;}
  }
  return 0;}
