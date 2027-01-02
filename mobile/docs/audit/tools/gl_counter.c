#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>
typedef void (*V)();
static const char* now; static long c[12];
enum{DE,DA,DEI,DAI,TRI,INST,UNI,PROG,TEX,FBO,BUF,BYT};
static void out(){ if(now&&(c[DE]+c[DA]+c[DEI]+c[DAI]+c[FBO]+c[BUF])) printf("GL %s | elements %ld arrays %ld instanced %ld | ktris %.1f | uniforms %ld programs %ld textures %ld fbo %ld | buffer %ld calls %.1f kB\n",now,c[DE],c[DA],c[DEI]+c[DAI],c[TRI]/1000.0,c[UNI],c[PROG],c[TEX],c[FBO],c[BUF],c[BYT]/1000.0); memset(c,0,sizeof c);}
void rr_section(const char*n){ out(); now=n; }
#define R(n) static V f; if(!f) f=(V)dlsym(RTLD_NEXT,#n)
static long t(unsigned m,long n){return m==4?n/3:m==5||m==6?n-2:0;}
void glDrawElements(unsigned m,int n,unsigned ty,const void*p){R(glDrawElements);c[DE]++;c[TRI]+=t(m,n);((void(*)(unsigned,int,unsigned,const void*))f)(m,n,ty,p);}
void glDrawArrays(unsigned m,int a,int n){R(glDrawArrays);c[DA]++;c[TRI]+=t(m,n);((void(*)(unsigned,int,int))f)(m,a,n);}
void glDrawElementsInstanced(unsigned m,int n,unsigned ty,const void*p,int k){R(glDrawElementsInstanced);c[DEI]++;c[TRI]+=t(m,n)*k;((void(*)(unsigned,int,unsigned,const void*,int))f)(m,n,ty,p,k);}
void glDrawArraysInstanced(unsigned m,int a,int n,int k){R(glDrawArraysInstanced);c[DAI]++;c[TRI]+=t(m,n)*k;((void(*)(unsigned,int,int,int))f)(m,a,n,k);}
void glUseProgram(unsigned p){R(glUseProgram);c[PROG]++;((void(*)(unsigned))f)(p);}
void glBindTexture(unsigned a,unsigned b){R(glBindTexture);c[TEX]++;((void(*)(unsigned,unsigned))f)(a,b);}
void glBindFramebuffer(unsigned a,unsigned b){R(glBindFramebuffer);c[FBO]++;((void(*)(unsigned,unsigned))f)(a,b);}
void glBufferData(unsigned a,long n,const void*p,unsigned u){R(glBufferData);c[BUF]++;c[BYT]+=n;((void(*)(unsigned,long,const void*,unsigned))f)(a,n,p,u);}
void glBufferSubData(unsigned a,long o,long n,const void*p){R(glBufferSubData);c[BUF]++;c[BYT]+=n;((void(*)(unsigned,long,long,const void*))f)(a,o,n,p);}
#define U(n) void n(int l,int k,const void*p){R(n);c[UNI]++;((void(*)(int,int,const void*))f)(l,k,p);}
U(glUniform1fv)U(glUniform2fv)U(glUniform3fv)U(glUniform4fv)U(glUniform1iv)
void glUniform1i(int l,int k){R(glUniform1i);c[UNI]++;((void(*)(int,int))f)(l,k);}
void glUniformMatrix4fv(int l,int k,unsigned char t,const void*p){R(glUniformMatrix4fv);c[UNI]++;((void(*)(int,int,unsigned char,const void*))f)(l,k,t,p);}
