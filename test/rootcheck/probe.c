/* ROM Tools root check: asks AYN's PServerBinder to run a few read-only commands and reports. */
#include "android_decl.h"
#include <plat.h>
static JavaVM *vm; static char dir[256]; static ANativeActivity *act;
static char out[32768]; static int on;
static void add(const char *s){ int n=(int)strlen(s); if(on+n<(int)sizeof out-1){ memcpy(out+on,s,n); on+=n; out[on]=0; } }
static void save(void){ char p[300]; snprintf(p,sizeof p,"%s/result.txt",dir); int fd=open(p,O_WRONLY|O_CREAT|O_TRUNC,0644); if(fd>=0){ if(write(fd,out,on)<0){} close(fd);} }
static bool ok(JNIEnv *e,const char *w){ if((*e)->ExceptionCheck(e)){ (*e)->ExceptionDescribe(e); (*e)->ExceptionClear(e); add("exception at "); add(w); add("\n"); return false; } return true; }
static int run(JNIEnv *e,const char *cmd){
  jvalue v[4]; char t[200]; double t0=now_s();
  (*e)->PushLocalFrame(e,32);
  jclass sm=(*e)->FindClass(e,"android/os/ServiceManager"); if(!ok(e,"ServiceManager"))goto bad;
  jmethodID gs=(*e)->GetStaticMethodID(e,sm,"getService","(Ljava/lang/String;)Landroid/os/IBinder;"); if(!ok(e,"getService id"))goto bad;
  v[0].l=(*e)->NewStringUTF(e,"PServerBinder");
  jobject b=(*e)->CallStaticObjectMethodA(e,sm,gs,v); if(!ok(e,"getService"))goto bad;
  if(!b){ add("PServerBinder: not found\n"); goto bad; }
  jclass pc=(*e)->FindClass(e,"android/os/Parcel"), ib=(*e)->FindClass(e,"android/os/IBinder"), sc=(*e)->FindClass(e,"java/lang/String");
  jmethodID ob=(*e)->GetStaticMethodID(e,pc,"obtain","()Landroid/os/Parcel;");
  jmethodID ws=(*e)->GetMethodID(e,pc,"writeStringArray","([Ljava/lang/String;)V"), cb=(*e)->GetMethodID(e,pc,"createByteArray","()[B"), rc=(*e)->GetMethodID(e,pc,"recycle","()V");
  jmethodID tr=(*e)->GetMethodID(e,ib,"transact","(ILandroid/os/Parcel;Landroid/os/Parcel;I)Z"); if(!ok(e,"methods"))goto bad;
  jobject d=(*e)->CallStaticObjectMethodA(e,pc,ob,0), r=(*e)->CallStaticObjectMethodA(e,pc,ob,0);
  jobject (*noa)(JNIEnv*,jint,jclass,jobject)=((void*const*)*e)[172]; void (*soa)(JNIEnv*,jobject,jint,jobject)=((void*const*)*e)[174];
  jobject arr=noa(e,2,sc,0); soa(e,arr,0,(*e)->NewStringUTF(e,cmd)); soa(e,arr,1,(*e)->NewStringUTF(e,"1")); if(!ok(e,"array"))goto bad;
  v[0].l=arr; (*e)->CallVoidMethodA(e,d,ws,v);
  v[0].i=0; v[1].l=d; v[2].l=r; v[3].i=0;
  jboolean z=(*e)->CallBooleanMethodA(e,b,tr,v); if(!ok(e,"transact"))goto bad;
  jobject ba=(*e)->CallObjectMethodA(e,r,cb,0); if(!ok(e,"createByteArray"))goto bad;
  add("$ "); add(cmd); add("\n");
  if(!ba) add("(no reply data)\n"); else { static jbyte buf[8000]; int n=(*e)->GetArrayLength(e,ba); if(n>7999)n=7999; (*e)->GetByteArrayRegion(e,ba,0,n,buf); buf[n]=0; add((char*)buf); if(n==0||buf[n-1]!='\n')add("\n"); }
  snprintf(t,sizeof t,"[transact %d, %d ms]\n\n",z,(int)((now_s()-t0)*1000)); add(t);
  (*e)->PopLocalFrame(e,0); save(); return 0;
bad: (*e)->PopLocalFrame(e,0); save(); return -1;
}
static void *th(void *a){ JNIEnv *e; (*vm)->AttachCurrentThread(vm,&e,0); char c[700];
  add("ROM Tools root check 1\n\n");
  if(run(e,"id")==0){
    run(e,"id -u; id -Z; getenforce; getprop ro.build.display.id");
    run(e,"ls /data/data | wc -l; ls -ld /data/data/com.android.vending /data/media/0/Android/data | cut -c1-60");
    run(e,"df -k /data /mnt/media_rw/* /storage/*-*; ls -ld /mnt/media_rw/* /storage/*-*; mount | grep media_rw");
    run(e,"which tar sha256sum mkfifo setsid nohup dumpsys pm cmd sh; toybox --version; uname -r");
    run(e,"readlink /proc/self/ns/mnt /proc/1/ns/mnt; grep -i -e Cpus_allowed_list -e CapEff /proc/self/status; cat /proc/self/cgroup; ulimit -a | head -20");
    run(e,"sleep 4; echo waited; echo to-stderr >&2; false");
    snprintf(c,sizeof c,"setsid sh -c 'echo $$ started > %s/late.txt; sleep 40; id >> %s/late.txt' > /dev/null 2>&1 < /dev/null &",dir,dir); run(e,c);
  }
  add("END\n"); save();
  for(char *p=out;*p;){ char *q=strchr(p,'\n'); if(q)*q=0; __android_log_print(4,"RomToolsRootCheck","%s",p); if(!q)break; p=q+1; }
  (*vm)->DetachCurrentThread(vm); return 0; }
__attribute__((visibility("default"))) void ANativeActivity_onCreate(ANativeActivity *a,void *s,size_t n){
  act=a; vm=a->vm; snprintf(dir,sizeof dir,"%s",a->externalDataPath?a->externalDataPath:a->internalDataPath); static bool once; if(once)return; once=true; pthread_t t; pthread_create(&t,0,th,0); pthread_detach(t); }
