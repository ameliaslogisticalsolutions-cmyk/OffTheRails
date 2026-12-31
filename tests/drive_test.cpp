#include <sys/mman.h>
#include <ctime>
// Stand-in host and world: loads the built mod and plays scenarios through its real entry point.
#include <pengvin_mod.h>
#include <vise.h>
#include <unistd.h>
#include <set>
#include <dlfcn.h>
#include <ucontext.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
static std::map<int,double> cfg; static int next_id=1; static std::vector<std::string> logs,toasts;
static pengvin_action_desc_t act,menu_act; static bool keys[256];
struct V{float x=0,y=0,z=0;};
struct World{ bool train=true,blocked=false,driver=false,own=true; float v=0,cmd=0; bool stops=true; uint64_t in=0; int whistles=0; float dist=10; bool blockedW=false; uint64_t model=0x2B33B0680B745963;
 bool hidden=false,loco=false,vague=false,boneless=false,sitting=false,frozen=false,solid=true,stuck=false; std::map<uint64_t,V> crowd; std::map<uint64_t,uint64_t> sits,entering; std::map<uint64_t,int> seatof; std::set<uint64_t> held; float seatx=.6f; int chair=-1; int badseats=999; bool nonames=false,rolls=false; int seats=0; bool mixed=false,walks=false,tipped=false; bool out=false,deleted=false,stubborn=false,noseat=false,warponly=false,mission=false; V dp; V p{0,1,.5f}; float ph=0,h=0,along=0; int moves=0; float cruise=0; int forced=0; bool follows=false; float R=0,range=0; int tail=0; bool nolist=false; int base=0; int gives=0; bool loose=false,truck=false,gone=false,hid=false; V truckp; std::set<uint64_t> kept; int freed=0,posts=0,put=0; int post=-9;float hurt=0;int wrecks=0;bool rear=false;int flip=0; struct T{V p,v;float want=0,brake=0;bool obeys=true;int told=0,shoved=0;float creep=0;}; std::map<uint64_t,T> road; } W;
// entities: a=id b=7. 1 player, 2 lead, 3 carriage, 4 npc driver, 5 bystander, 6 ordinary car
static uint64_t arr[64];
static uint32_t jo(const char*t){uint32_t h=0;for(;*t;++t){h+=(uint8_t)*t;h+=h<<10;h^=h>>6;}h+=h<<3;h^=h>>11;return h+(h<<15);}
static float f(uint64_t c){uint32_t b=c;float r;memcpy(&r,&b,4);return r;}
static uint64_t fc(float v){uint32_t b;memcpy(&b,&v,4);return b;}
static void list(uint64_t dst,std::vector<uint64_t> ids){arr[2]=ids.size();for(size_t i=0;i<ids.size();i++){arr[5+2*i]=ids[i];arr[6+2*i]=7;}*(uint64_t*)dst=(uint64_t)arr;}
static V gpos[3];static std::map<uint64_t,int> glights,gvalue;static int gcolour=0,gasks=0;struct Lit{V p;float reach,power;};static std::vector<Lit> lits;static bool hidden_lamps=false,infsight=false;
static uint64_t gate_model=0xF4E2F709C3C8A837;  // the one with lamps
static bool isGate(uint64_t e){return e>=801&&e<804;}
static bool isT(uint64_t e){return e==2||e==3||(e>60&&e<80);}
static float back(uint64_t e){return e==3?0:e>60&&e<80?-15.f*float(e-60):15.f;}
static V rot(V v,float h){float c=std::cos(h),s=std::sin(h);return{v.x*c-v.y*s,v.x*s+v.y*c,v.z};}
static V add(V a,V b){return{a.x+b.x,a.y+b.y,a.z+b.z};}
static const V cab{.2f,9,.9f};
static V pos(uint64_t e){if(isGate(e))return gpos[e-801];if(e==50)return W.truckp;if(e==51)return{0,0,0};if(W.road.count(e))return W.road[e].p;if(W.R&&isT(e)){float a=(W.along+back(e))/W.R;return{W.R*(1-std::cos(a)),W.R*std::sin(a),0};}if(W.sits.count(e))return pos(W.sits[e]);if(W.crowd.count(e))return W.crowd[e];if(e==1&&W.in&&(W.chair>=0||W.in!=2))return pos(W.in);if(e==1&&W.in==2&&W.R)return pos(2);if(e==1&&W.in==2){V c=rot({0,W.along+15.f,0},W.h);c.x+=W.dist;return add(c,rot(cab,W.h));}if(e==1)return W.p;if(e==4&&W.out)return W.dp;V c=rot({0,W.along+back(e),0},W.h);c.x+=W.dist;if(e==4&&!W.vague)c=add(c,rot(cab,W.h));if(e==5)c.x+=30;return c;}
static float gap(V local,uint64_t car){V w=add(pos(car),rot(local,W.h));return std::sqrt((w.x-W.p.x)*(w.x-W.p.x)+(w.y-W.p.y)*(w.y-W.p.y)+(w.z-W.p.z)*(w.z-W.p.z));}
static V eye(){return{W.dist,W.along-25,5};}
static uint8_t*img;static uint8_t gobj[8*0x110],ggrp[2*0x110],grec[3][0x140],gmod[3][0x80];static uint32_t gfl[8];static struct{void*i;uint32_t s,c;uint8_t p[24];void*f;uint32_t m;}gpool;
static bool glock[3]={},glockable=true;static double gperiod=.9;static int locks=0;static float grat[3]={1,1,1},gwish[3]={1,1,1};static double gtime=0;static int asks=0,gn=0,gbroken=-1,gups=0;static bool grefuse=false;static const uint64_t gid[3]={0xABCDEF0102030405,0x77,0x1234560000000042};
template<class T>static void put(uint8_t*p,size_t o,T v){memcpy(p+o,&v,sizeof v);}
static uint16_t H16(float v){if(v==0)return 0;uint16_t s=v<0?0x8000:0;v=fabsf(v);int e;float m=frexpf(v,&e);return s|((e+14)<<10)|(int(roundf(m*2048))&1023);}
static void barriers(World&w,float R){w.R=R;if(R)w.dist=0;gn=3;memset(ggrp,0x80,sizeof ggrp);gpool={gobj,0x110,8,{},gfl,0x40000000};}
static void gate(int i,float y,float side,bool curve){V p{W.dist+side,y,0};if(curve){float a=y/W.R;p={W.R*(1-std::cos(a))+side*std::cos(a),W.R*std::sin(a)-side*std::sin(a),0};}
 gpos[i]=p;uint8_t*o=gobj+(i+2)*0x110;int sx=floorf(p.x/32),sy=floorf(p.y/32);put(o,0x70,p.x-32*sx);put(o,0x74,p.y-32*sy);put(o,0x78,0.f);put(o,0x7C,uint32_t(uint16_t(sx))|uint32_t(uint16_t(sy))<<16);put(o,0x20,(void*)gmod[i]);put(gmod[i],0x60,gate_model);gfl[i+2]=0x40000000|(i+5)<<17;
 put(grec[i],0x10,gid[i]);put(grec[i],0x2C,uint32_t((i+5)<<17|(i+2)));grat[i]=gwish[i]=1;glock[i]=false;uint8_t*G=ggrp+(i&1)*0x110;G[i*3]=gid[i]&0x7F;put(G,16+i*48,gid[i]);put(G,24+i*48,(void*)grec[i]);
 put(img,0x7C22880,2u);put(img,0x7C22888,(void*)ggrp);put(img,0xABBE2E8,(void*)&gpool);for(int k=0;k<3;k++){put(grec[k],0xEA,H16(1));put(grec[k],0xEE,H16(1));}}
static void gates_move(double dt){if(!gn)return;gtime+=dt;if(gtime>gperiod){gtime=0;for(int i=0;i<gn;i++)if(!glock[i]||!glockable)gwish[i]=1;}for(int i=0;i<gn;i++){float d=gwish[i]-grat[i],m=.7f*dt;grat[i]+=std::max(-m,std::min(m,d));put(grec[i],0xEA,H16(grat[i]));put(grec[i],0xEE,H16(gwish[i]));put(grec[i],0x34,(i==gbroken?0xF4000u:0x74000u)|glock[i]);if(i==gbroken)put(grec[i],0xEA,H16(.6f));}}
static bool infib_now();
static bool numb=false;  // traffic without a driver keeps its speed, whatever speed it is given
static bool pushy=false;  // drivers who brake creep on, also right after they were stopped
static int fl_set=0,fl_rate=5000,fl_asked=0,fl_id=0;static uint32_t fl_sky=0;
static bool ghost=false,jumpy=false,sticky=false;  // and goes on when it is frozen; and moves four times a second
static int nodriver=1000;  // from this vehicle on, the driver cannot be read
static bool beam=false;static int groups=0;
static int bad=0; static int rings=0,stops=0,lamps=0; static bool mute=false; static double left=0;static int hour=12,horns=0;static bool blowing=false;
struct Voice{float x,y,z,g;double ends;};static std::map<uint32_t,Voice> voices;static uint32_t last_voice=0;static double simtime=1,clock_ms=5000,struck=0;static float camturn=0;static bool stands=false;
// What the two ears get of the newest stroke.
static void ears(float&l,float&r){l=r=0;if(voices.empty())return;Voice v=voices.rbegin()->second;float d=std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z),pan=v.x/d,front=v.y/d,g=v.g*(front<0?1+.35f*front:1);if(d>2)g=0;l=g*std::cos((pan+1)*.785398f);r=g*std::sin((pan+1)*.785398f);}
static float loudness(){return voices.empty()?0:voices.rbegin()->second.g;}
static bool inv(uint64_t h,const uint64_t*a,size_t n,uint64_t*o,size_t){ if(!infib_now()){puts("  FAIL a game call off the launcher stack");exit(1);}
 uint64_t r0=0,r1=0; auto need=[&](size_t k){if(n!=k){printf("BAD ARG COUNT %llx: %zu want %zu\n",(unsigned long long)h,n,k);exit(1);}};
 switch(h){ case 0xD86113579EC79365: need(4);asks++;if(a[2]||a[3]!=2||(f(a[1])!=0&&f(a[1])!=1))puts("  FAIL door args");if(grefuse)return false;for(int i=0;i<3;i++)if(gid[i]==a[0]&&!(glock[i]&&glockable))gwish[i]=f(a[1]);break;
 case 0x395269F19E3F424E: need(5);locks++;if(a[1]!=1||a[2]!=1||a[3]>1||a[4])puts("  FAIL lock args");for(int i=0;i<3;i++)if(gid[i]==a[0])glock[i]=a[3];break;
 case 0x9408EC238C9C66B2: need(3);if(!isT(a[0])||(a[0]!=2&&W.model!=0x0D9CA116D9C1B64A)){printf("  FAIL lights of the wrong one: %d\n",(int)a[0]);bad++;}beam=a[2];break;
 case 0x322DBCF7D628E999: need(6);groups+=a[3]?1:-1;break;
 case 0xB3246CD32F04F6C5: need(3);if(a[0]!=2)puts("  FAIL asks the wrong car");{int n=int(a[2])-W.base;r0=W.nolist||n<0?0:n==0?2:n==1?3:n<2+W.tail?60+n-1:0;}r1=r0?7:0;break;
 case 0x6471F11FF69D8A77: need(0);r0=1;r1=7;break;
 case 0xD1F0E9882BD42914: need(2);r0=isGate(a[0])?W.posts&&int(a[0]-801)<gn:a[0]&&!(a[0]>=10&&a[0]<40&&!W.crowd.count(a[0])&&!W.sits.count(a[0]))&&!(a[0]>=40&&a[0]<60&&!W.road.count(a[0])&&!(a[0]==50&&W.truck)&&!(a[0]==51&&W.posts))&&(!isT(a[0])||W.train)&&(a[0]!=4||(W.driver&&!W.deleted));break;
 case 0x18AFB44582A4E077: need(2);break;
 case 0x6C660BB25792A0F9: need(3);{V c=pos(a[0]);r0=fc(c.x)|fc(c.y)<<32;r1=fc(c.z);}break;
 case 0x6DEF2C9A2589560C: need(2);r0=isGate(a[0])?gate_model:W.mixed&&a[0]==2?0xB93E52D4DD9036FF:a[0]==50?0xA8E5B3B75595F855:isT(a[0])||a[0]==59?W.model:0x1234;break;
 case 0x3E120E8B03F73707: need(1);r0=a[0]==W.model||(W.mixed&&a[0]==0xB93E52D4DD9036FF);break;
 case 0x4CC61ED63BD62311: need(6);if(!W.road.count(a[2])||a[0]!=a[2]+100||a[4]!=27){puts("  FAIL brakes the wrong one");exit(1);}W.road[a[2]].told++;if(W.road[a[2]].obeys)W.road[a[2]].brake=a[5]/1000.f;break;
 case 0x5ACC207E04945AEF: need(2);r0=fc(W.road.count(a[0])?std::hypot(W.road[a[0]].v.x,W.road[a[0]].v.y):std::fabs(W.v));break;
 case 0x2FAB58182347222A: need(3);{if((a[1]&15)||(a[2]&15)){puts("  FAIL not aligned");bad++;}float*lo=(float*)a[1],*hi=(float*)a[2];lo[0]=-1;lo[1]=-2.4f;lo[2]=-.5f;hi[0]=1;hi[1]=2.4f;hi[2]=1;if(a[0]==0xF4E2F709C3C8A837||a[0]==0xBDD70A07B5CBEAAF||a[0]==0x542481A9CAEF9406){lo[1]=hi[1]=0;lo[2]=-.2f;hi[2]=a[0]==0x542481A9CAEF9406?2.2f:5.5f;}}r0=1;break;
 case 0xE5D157829F6B52FE: need(3);if(W.sits.count(a[0])){r0=W.sits[a[0]];r1=7;break;}if(W.entering.count(a[0])){r0=W.entering[a[0]];r1=7;break;}if(a[0]==1&&W.in){r0=W.in;r1=7;}if(a[0]==4&&W.driver&&!W.out&&!W.deleted&&!W.loco){r0=2;r1=7;}break;
 case 0x05DEF27D30079634: need(3);if(a[0]==1){std::vector<uint64_t> l{6};if(W.own)l.push_back(3);V m=pos(1);for(auto&t:W.road)if(std::hypot(t.second.p.x-m.x,t.second.p.y-m.y)<60)l.push_back(t.first);if(W.truck)l.push_back(50);list(a[2],l);}else list(a[2],{3});break;
 case 0x8173B594DC070A03: need(4);{std::vector<uint64_t> l{5,4};V m=pos(a[0]);for(auto&c:W.crowd)if(!W.range||std::hypot(pos(c.first).x-m.x,pos(c.first).y-m.y)<W.range)l.push_back(c.first);list(a[2],l);}break;
 case 0x91D0AAF83DCF226A: need(2);r0=fc(ghost&&W.road.count(a[0])?std::atan2(-W.road[a[0]].v.x,W.road[a[0]].v.y):a[0]==1?W.ph:W.R&&isT(a[0])?-(W.along+back(a[0]))/W.R:W.flip&&a[0]==uint64_t(W.flip)?W.h+3.14159265f:W.h);break;
 case 0x37B27ED0E86B4B03: need(3);if(a[0]==50){W.hid=!a[2];break;}if(a[0]!=4){puts("  FAIL hides the wrong one");exit(1);}W.hidden=!a[2];break;
 case 0x8F49AC9944BF22DD: need(3);if((int)a[2]>=0){if(W.in==a[0]&&W.chair==(int)a[2]){r0=1;r1=7;break;}for(auto&k:W.sits)if(k.second==a[0]&&W.seatof[k.first]==(int)a[2]){r0=k.first;r1=7;}break;}if(W.road.count(a[0])){if(int(a[0])>=nodriver)break;r0=a[0]+100;r1=7;break;}if(W.driver&&!W.out&&!W.deleted&&!W.loco&&a[0]==2&&(int)a[2]==-1){r0=4;r1=7;}if(W.in==a[0]&&W.chair<0){r0=1;r1=7;}break;
 case 0x61E3F9C208A4F29D: case 0xEE3A097B6582F6EB: need(5);if(W.crowd.count(a[0])){W.entering.erase(a[0]);W.sits[a[0]]=a[2];W.seatof[a[0]]=a[4];break;}if(a[0]==1&&(int)a[4]>=0&&(int)a[4]<W.seats&&isT(a[2])&&!W.frozen&&!W.sitting){W.in=a[2];W.chair=a[4];break;}if(a[0]==1&&a[2]!=2&&isT(a[2])&&(int)a[4]==-1&&!W.frozen&&!W.sitting){if(!W.noseat){W.in=a[2];W.chair=-1;}break;}if(a[0]!=1||a[2]!=2||(int)a[4]!=-1||(W.driver&&!W.out&&!W.deleted&&!W.stubborn&&!W.loco)||W.frozen||W.sitting){puts("  FAIL seats into a taken seat, or while held");exit(1);}if(!W.noseat&&!(W.warponly&&h==0x61E3F9C208A4F29D))W.in=2;break;
 case 0x834CDF67555CB075: need(4);if(W.crowd.count(a[0])){W.entering.erase(a[0]);if(W.sits.count(a[0])){V q=pos(a[0]);W.crowd[a[0]]=q;W.sits.erase(a[0]);}break;}if(a[0]==1){if(W.in){W.p=pos(1);W.in=0;W.chair=-1;}}else if(a[0]==4){if(!W.stubborn){W.dp=pos(4);W.out=true;}}else{puts("  FAIL clears the wrong one");exit(1);}break;
 case 0xF7D1A79123E63D77: need(4);if(a[0]!=4){W.kept.insert(a[0]);break;}W.mission=true;break;
 case 0x066C9A3A33F10EBF: need(1);{uint64_t*e=(uint64_t*)a[0];if((a[0]&15)||e[0]!=4||!W.mission){puts("  FAIL deletes the wrong way");exit(1);}e[0]=e[1]=0;W.deleted=true;}break;
 case 0x5E32AF5A98E5F836: need(2);r0=a[0]==59?59:2;r1=7;break;
 case 0x0833504420459440: need(3);W.cmd=f(a[2]);W.forced++;if(!W.blocked)W.v=W.cmd;break;
 case 0x169486C3FEFDE14D: need(3);W.cruise=f(a[2]);break;
 case 0x55E0FF6EBE7D3FC8: need(3);W.stops=a[2];break;
 case 0x88B978908781BCB8: need(2);break;
 case 0x9CA33D4D301EDD13: need(5);W.whistles++;break;
 case 0x54F86920946442C7: puts("  FAIL attaches the player to a train: the real game faults here and freezes");exit(1);
 case 0x3893EDB145357016: need(3);if(isT(a[0])){puts("  FAIL asks a train for a bone");exit(1);}r0=uint32_t(a[2])==jo("SKEL_Pelvis")&&!W.nonames&&!(W.boneless&&a[0]==4)?12:uint64_t(uint32_t(-1));break;
 case 0xCB97E35A7D305AF1: need(3);{V c=pos(a[0]);if(W.sits.count(a[0]))c=add(c,rot({W.seatof[a[0]]>=W.badseats?.6f:W.seatx,2,a[2]==50?1.35f:1.9f},W.h));if(a[0]==1&&W.chair>=0)c=add(pos(W.in),rot({W.seatx,2,.6f},W.h));else if(a[0]==1)c=add(c,rot({0,-.1f,-.5f},W.ph));r0=fc(c.x)|fc(c.y)<<32;r1=fc(c.z);}break;
 case 0xF9F5FD94F97BC258: need(9);if(W.crowd.count(a[0])){if(W.sits.count(a[0])){puts("  FAIL moves a seated passenger");exit(1);}W.crowd[a[0]]={f(a[2]),f(a[2]>>32),f(a[3])+1};break;}if(a[0]==4&&W.out){W.dp={f(a[2]),f(a[2]>>32),f(a[3])+1};break;}if((ghost||pushy)&&W.road.count(a[0])){if(!sticky)W.road[a[0]].p={f(a[2]),f(a[2]>>32),f(a[3])+.6f};W.moves++;break;}if(a[0]!=1){puts("  FAIL moves the wrong one");exit(1);}W.moves++;if(!W.stuck)W.p={f(a[2]),f(a[2]>>32),f(a[3])+1};break; // the game puts a person a metre up
 case 0xBA3B9AE430D463F9: need(3);if(a[0]!=1)break;W.ph=f(a[2]);break;
 case 0xF6BAC47309907DF6: need(5);if(a[0]!=1)break;W.solid=a[2];break;
 case 0x294E68AB82610485: need(3);if(a[0]!=1){if(a[2])W.held.insert(a[0]);else W.held.erase(a[0]);break;}W.frozen=a[2];break;
 case 0xF206D80B2D261FB3: need(7);if(a[2]!=255||a[3]>255||a[4]>255||!(f(a[5])>0)||!(f(a[6])>0)){puts("  FAIL light args");bad++;}lamps++;if(a[3]==18&&a[4]==8)lits.push_back({{f(a[0]),f(a[0]>>32),f(a[1])},f(a[5]),f(a[6])});break;
 case 0x74B9AB107423A466: need(3);if(!isT(a[0])){puts("  FAIL wrecks the wrong one");bad++;}W.hurt=W.gives?1-f(a[2]):0;W.wrecks++;break;
 case 0xC26C7E69CF94CBB1: need(2);r0=fc(W.hurt);break;
 case 0x3090BE32D0316550: need(2);r0=W.hurt>=.8f;break;
 case 0x866F7F5FF81D1DE1: need(3);if(a[0]!=2){puts("  FAIL breaks up the wrong one");bad++;}W.loose=a[2];break;
 case 0x9DB903CF05D701C5: case 0xD742B065B5269106: need(1);break;
 case 0x622A2E49ED7C4747: need(1);r0=a[0]==0xA8E5B3B75595F855;break;
 case 0xC9AB631CDA6A22BD: need(1);{uint64_t*e=(uint64_t*)a[0];if((a[0]&15)||!W.kept.count(e[0])){puts("  FAIL gives back a stranger");bad++;}W.freed++;W.kept.erase(e[0]);e[0]=e[1]=0;}break;
 case 0x42E65B68B32C7387: need(1);{uint64_t*e=(uint64_t*)a[0];if((a[0]&15)||e[0]!=50||!W.truck||!W.kept.count(50)){puts("  FAIL deletes the wrong one");bad++;}W.truck=false;W.gone=true;e[0]=e[1]=0;}break;
 case 0xB47B9FED1E77D95E: need(3);if(!isGate(a[0])||a[2]>3){puts("  FAIL lights the wrong post");bad++;}gvalue[a[0]]=int(a[2]);gasks++;break;
 case 0xE2F865451423ED79: need(3);if(!isGate(a[0])||a[2]>1){puts("  FAIL lights the wrong post");bad++;}glights[a[0]]=int(a[2]);gasks++;break;
 case 0x9DD690B6913D5986: need(5);if(!isGate(a[0])||a[2]!=255||a[3]||a[4]){puts("  FAIL colours the wrong post");bad++;}gcolour++;break;
 case 0x53A80D1BF83F0785: need(3);if(!isGate(a[0])||!(f(a[2])>0)){puts("  FAIL strength");bad++;}break;
 case 0x5729033625EDA6F2: need(0);r0=0;break;case 0x9001C33C7F5C670E:case 0xECE1B51627A201A3: need(0);break;case 0x9D4A0F7F49EFE541: need(0);r0=0;break; case 0x04D21127C5AD3A60: need(4);fl_set++;hour=int(a[0]);if(a[3])puts("  FAIL skips time");break;case 0xB7253097FB1124C7: need(1);fl_rate=int(a[0]);break;case 0xD20E6BAF34F4CF18: need(0);fl_rate=5000;break;case 0x9AFE13AD1B3472ED: need(0);r0=fl_rate;break;case 0x01F6A4A5A6E8B0E5: need(7);fl_sky=a[1]&&a[2]?uint32_t(a[0]):0;break;case 0x0A2C87B322A9F541: need(2);*(uint32_t*)a[0]=fl_sky;*(uint32_t*)a[1]=0;break;case 0x09D5557CAEFDE2C9: need(0);r0=0x1234;break;
 case 0x3D4E6E6637D30DF7: need(0);r0=hour;break;case 0x47DC2440B1E9DDCE: need(0);break;
 case 0x582C0998B0981713: need(0);r0=uint32_t(clock_ms);break;
 case 0x7A22D9359FD97A42: need(1);if(a[0]!=2)puts("  FAIL rotation order");r1=fc(camturn);break;
 case 0x13D4BE90ACAD1FDA: need(0);{V e=eye();r0=fc(e.x)|fc(e.y)<<32;r1=fc(e.z);}break;
 case 0x3374F13934AF2850: need(4);{if((a[2]&15)||(a[3]&15)){puts("  FAIL not aligned");bad++;}V e=eye();float dx=f(a[0])-e.x,dy=f(a[0]>>32)-e.y,dz=f(a[1])-e.z;r0=dy>1&&std::fabs(dx/dy)<1&&std::fabs(dz/dy)<.56f;if(r0){*(float*)a[2]=.5f+dx/dy*.5f;*(float*)a[3]=.5f-dz/dy*.89f;}}break;
 case 0x91692E90E3664484: need(4);if(W.road.count(a[0])){auto&t=W.road[a[0]];if(!numb||int(a[0])<nodriver)t.v={f(a[2]),f(a[2]>>32),f(a[3])};t.shoved++;}break;
 case 0xEDD6EAB0ADB4ABC9: need(8);if(!W.frozen){puts("  FAIL sits without a seat");exit(1);}W.sitting=true;break;
 case 0xE9500D321E10C3ED: need(4);W.sitting=false;break;
 case 0xEA19D1F9563AA0E3: need(2);r0=W.seats;break;
 case 0x355B131B1FAD3E4E: need(3);r0=a[2]>=W.sits.size();break;
 case 0xB24B442EEC7E6F09: need(2);r0=a[0]==19;break;
 case 0x566D8862467FF9E2: need(2);r0=a[0]!=18;break;
 case 0xB92F63573DF1AF55: need(8);W.seatof[a[0]]=a[5];if(W.walks)W.sits[a[0]]=a[2];else W.entering[a[0]]=a[2];break;
 case 0xAE9F3C41A9C67419: need(2);r0=fc(W.tipped?.94f:1.f);break;
 default: {static const bool whole=getenv("DATA");if(whole)return false;}printf("UNKNOWN NATIVE %llx\n",(unsigned long long)h);exit(1);}
 o[0]=r0;o[1]=r1;return true;}
static ucontext_t hostc; static bool infib=false; struct Fib{ucontext_t c;bool live=false;pengvin_fiber_fn fn;char stk[1<<20];}; static Fib fibs[8],*cur=fibs;
static bool infib_now(){char c;return infib&&&c>=cur->stk&&&c<cur->stk+sizeof cur->stk;}
static void fmain(){cur->fn(0);cur->live=false;}
// stand-in VISE
static int64_t wallet=100; static bool vready=true,vlocked=false; static std::vector<std::string> subs; static vise_tick_fn vtick; static bool invise=false; static int offers=0;
static int made=0;static bool makes=true;static bool sets=true;static int openset=0;static std::vector<uint64_t> inset;static vise_status_t vinv(void*,uint64_t h,vise_native_ctx_v1*c){
 if(invise&&(h==0xCCDFF9A55E50E9F7||h==0xF9ACE1E1A64A83B4||h==0xF05489EDD8A5D1D3||h==0xE8C8E64C1A873751||h==0xEFAB646D8ED43960||h==0xAFE31A23E7FECC6D)){c->return_count=4;c->returns[0]=c->returns[1]=0;auto need=[&](uint32_t n){if(c->arg_count!=n){puts("  FAIL item set called wrongly");exit(1);}};
  if(h==0xCCDFF9A55E50E9F7){need(1);if(sets){if(openset){puts("  FAIL a second set");exit(1);}openset=1;inset.clear();c->returns[0]=9;}return VISE_OK;}
  if(h==0xEFAB646D8ED43960){need(1);if(c->args[0]!=9||!openset){puts("  FAIL wrong set");exit(1);}openset=0;return VISE_OK;}
  if(h==0xF9ACE1E1A64A83B4){need(5);if(c->args[3]!=9||(c->args[4]!=2&&c->args[4]!=3)){puts("  FAIL wrong search");exit(1);}if(c->args[4]==3){inset={6};for(int i=0;i<gn&&W.posts;i++)if(std::hypot(gpos[i].x-f(c->args[0]),gpos[i].y-f(c->args[0]>>32))<f(c->args[2]))inset.push_back(801+i);c->returns[0]=inset.size();return VISE_OK;}for(auto&t:W.road)if(std::hypot(t.second.p.x-f(c->args[0]),t.second.p.y-f(c->args[0]>>32))<f(c->args[2]))inset.push_back(t.first);if(f(c->args[2])>100)for(int e:{2,3,61,62,63})if((e<60||e<=60+W.tail)&&std::hypot(pos(e).x-f(c->args[0]),pos(e).y-f(c->args[0]>>32))<f(c->args[2]))inset.push_back(e);c->returns[0]=inset.size();return VISE_OK;}
  if(h==0xF05489EDD8A5D1D3){need(2);if(c->args[1]!=9||c->args[0]>=inset.size()){puts("  FAIL wrong item");exit(1);}c->returns[0]=500+inset[c->args[0]];return VISE_OK;}
  need(1);c->returns[0]=c->args[0]-500;c->returns[1]=7;return VISE_OK;}
 if(invise&&(h==0x9A94E2D4E005DF1F||h==0xEC63BA54940423B9)){c->return_count=1;c->returns[0]=h==0xEC63BA54940423B9;return VISE_OK;}
 if(h==0x5CE1AA79C886F927&&invise){if(c->arg_count!=8||!c->args[5]||c->args[4]!=(1|2|16|256)||c->args[7]!=5){puts("  FAIL probe");exit(1);}c->return_count=1;c->returns[0]=77;return VISE_OK;}
 if(h==0xAEF704E212175383&&invise){if(c->arg_count!=6||c->args[0]!=77||(c->args[1]&15)||(c->args[2]&15)||(c->args[3]&15)||(c->args[4]&15)){puts("  FAIL probe result");exit(1);}*(int*)c->args[1]=hidden_lamps;c->return_count=1;c->returns[0]=2;return VISE_OK;}
 if(h==444&&invise&&c->arg_count==4&&c->args[0]==0xA8E5B3B75595F855){static int busy=0;c->return_count=1;c->returns[0]=W.gives<0?uint64_t(-1):busy++%2;if(c->returns[0]==1){W.truck=true;W.truckp={f(c->args[1]),f(c->args[1]>>32),f(c->args[2])};}return VISE_OK;}if(h==333&&invise&&c->arg_count==4){c->return_count=1;c->returns[0]=makes;if(c->args[0]!=0x1234)puts("  FAIL makes a strange person");if(makes)W.crowd[20+made++%19]={f(c->args[1]),f(c->args[1]>>32),f(c->args[2])};return VISE_OK;}if(!invise||c->arg_count!=2||c->size!=sizeof*c){puts("  FAIL VISE called wrongly");exit(1);}c->return_count=1;
 if(h==111){if(c->args[0]!=0x96F2DE61){puts("  FAIL wrong wallet");exit(1);}c->returns[0]=vlocked?uint64_t(-1):uint64_t(wallet+=int64_t(c->args[1]));return VISE_OK;}
 if(h==222){subs.push_back((const char*)c->args[0]);c->returns[0]=1;return VISE_OK;}return VISE_ERR_INVALID_ARG;}
static std::string stations,scripts;
static bool emit(uintptr_t,pengvin_utf8_t n,pengvin_utf8_t p,uint32_t){std::string t((const char*)n.data,n.len),b((const char*)p.data,p.len);if(t=="vise:emit_event"){stations=b;return true;}if(t=="vise:register_scripts"){scripts=b;return true;}if(t!="vise:register_plugin"){puts("  FAIL event");exit(1);}offers++;printf("  event: %s\n",b.c_str());
 if(!vready||vtick)return true;auto at=b.find("\"init\":\"0x");auto fn=(vise_plugin_entry_fn)strtoull(b.c_str()+at+8,0,16);
 static vise_host_api_v1 v{};v.size=sizeof v;v.abi_major=1;v.abi_minor=9;v.invoke_native=vinv;
 v.resolve_native_name=[](void*,vise_str_view_t s,uint64_t*o){std::string x(s.data,s.len);*o=x=="VISE::_ADD_CASH"?111:x=="VISE::_SHOW_SUBTITLE"?222:x=="VISE::_CREATE_PED"?333:x=="VISE::_CREATE_VEHICLE"?444:0;return *o?VISE_OK:VISE_ERR_INVALID_ARG;};
 v.register_tick=[](void*,vise_tick_fn f,void*,vise_handle_t*){vtick=f;return VISE_OK;};
 vise_plugin_info_v1 i{};if(fn(&v,&i)!=VISE_OK||i.abi_minor>9){puts("  FAIL VISE start");exit(1);}return true;}
static pengvin_mod_callbacks_t cb; 
static void run(double s){for(int i=0;i<int(s*60+.5);i++){simtime+=1/60.;if(!stands)clock_ms+=1000/60.;for(auto q=voices.begin();q!=voices.end();)q=q->second.ends<=simtime?voices.erase(q):std::next(q);W.blockedW=false;for(Fib&q:fibs)if(q.live){cur=&q;infib=true;swapcontext(&hostc,&q.c);infib=false;}cb.tick(cb.user,i,1/60.,true);if(vtick){invise=true;vtick(0,1/60.);invise=false;}if(W.follows&&!W.blocked&&W.driver&&!W.out&&!W.deleted)W.v+=std::max(-1.f/60,std::min(1.f/60,W.cruise-W.v));gates_move(1/60.);if(W.rolls)W.v=std::copysign(std::max(0.f,std::fabs(W.v)-.2f/60),W.v);W.along+=(W.rear?-W.v:W.v)/60;for(auto&k:W.road){if(W.held.count(k.first)&&!ghost)continue;auto&t=k.second;float s=std::hypot(t.v.x,t.v.y),n=pushy&&t.brake>0&&s<=t.creep?t.creep:t.brake>0&&s>0?std::max(std::min(s,t.creep),s-5.f/60):std::min(t.want,s+3.f/60);t.brake-=1/60.f;static std::map<uint64_t,V> dir;if(s>.01f)dir[k.first]={t.v.x/s,t.v.y/s,0};V d=dir[k.first];t.v={d.x*n,d.y*n,0};{const float n=jumpy?(int(simtime*60)%15?0:15):1;t.p=add(t.p,{t.v.x*n/60,t.v.y*n/60,0});}}}}
static float nearest(uint64_t e){float b=1e9;V p=W.road[e].p;for(uint64_t c:{2,3}){V q=pos(c);float h=W.R?-(W.along+back(c))/W.R:W.h;V l=rot({p.x-q.x,p.y-q.y,0},-h);b=std::min(b,std::max(std::fabs(l.x)-1.6f,std::fabs(l.y)-9));}return b;}
static float drive_by(double s,uint64_t e){float b=1e9;for(int i=0;i<int(s*20);i++){run(.05);b=std::min(b,nearest(e));}return b;}
static void quick(const char*t){static const char*to=getenv("UNTIL");if(to&&!strcmp(to,t)){for(auto&l:logs)printf("  log: %s\n",l.c_str());exit(0);}}
static pengvin_action_desc_t svc;static void press(){act.callback(act.user,1);run(.05);}
#define CHECK(c) do{const bool passed_=(c);printf("  %s %s\n",passed_?"ok  ":"FAIL",#c);bad+=!passed_;}while(0)
enum{JOB=10,GS=14};
struct Glow{float x,y,w,a;};static std::vector<Glow> glows;static int canvases=0;
// How many things the mod draws in a frame, whatever they are.
static int drawn=0;
static int all_drawn(){drawn=0;pengvin_overlay_t o{};o.size=sizeof o;o.width=1920;o.height=1080;o.rect=[](uintptr_t,float,float,float,float,float,float,float,float,float){drawn++;};o.text=[](uintptr_t,float,float,pengvin_utf8_t,float,float,float,float,float,int32_t){drawn++;};o.measure=[](uintptr_t,pengvin_utf8_t,float,float*w,float*h){if(w)*w=100;if(h)*h=10;};o.triangle=[](uintptr_t,float,float,float,float,float,float,float,float,float,float){drawn++;};cb.overlay(cb.user,&o);return drawn;}
static void paint(){glows.clear();static pengvin_overlay_t o{};o.size=sizeof o;o.width=1920;o.height=1080;o.rect=[](uintptr_t,float,float,float,float,float,float,float,float,float){};o.text=[](uintptr_t,float,float,pengvin_utf8_t,float,float,float,float,float,int32_t){};o.measure=[](uintptr_t,pengvin_utf8_t,float,float*w,float*h){if(w)*w=100;if(h)*h=10;};
 o.canvas_create=[](uintptr_t,uint32_t,uint32_t)->uint32_t{return 5+canvases++;};o.canvas_update=[](uintptr_t,uint32_t id,const uint8_t*p,size_t n,uint32_t st)->int32_t{if((id!=5&&id!=6)||n!=64*64*4||st!=256||p[3]||p[(32*64+32)*4+3]<225){puts("  FAIL the picture of a lamp");bad++;}return 0;};
 o.canvas_draw=[](uintptr_t,uint32_t id,float x,float y,float w,float h,float,float,float,float a)->int32_t{if(id!=5||w>h+.01f||!(w>=2)||!(a>=0&&a<=1)){puts("  FAIL draws a lamp");bad++;}if(a>.5f)glows.push_back({x+w/2,y+h/2,h,a});return 0;};
 o.canvas_draw_add=[](uintptr_t,uint32_t id,float,float,float w,float h,float,float,float,float a)->int32_t{if(id!=6||w!=h||!(w>=12)||!(a>=0&&a<=1)){puts("  FAIL draws the light");bad++;}return 0;};cb.overlay(cb.user,&o);}
int main(int,char**v){
 static pengvin_host_api_t h{}; h.abi_version=1;h.size=sizeof h;h.mod_id=PENGVIN_UTF8_LIT("OffTheRails");static const std::string data_=getenv("DATA")?getenv("DATA"):"",mod_=getenv("MOD")?getenv("MOD"):"/game/mods/OffTheRails";h.mod_dir={reinterpret_cast<const uint8_t*>(mod_.data()),mod_.size()};h.data_dir={reinterpret_cast<const uint8_t*>(data_.data()),data_.size()};
 h.log=[](uintptr_t,uint8_t,pengvin_utf8_t m){logs.emplace_back((const char*)m.data,m.len);};
 h.toast=[](uintptr_t,pengvin_utf8_t m,uint32_t){toasts.emplace_back((const char*)m.data,m.len);};
 h.actions.register_action=[](uintptr_t,const pengvin_action_desc_t*d)->uint32_t{if(d->id.len==6&&!memcmp(d->id.data,"toggle",6))act=*d;if(d->id.len==4&&!memcmp(d->id.data,"menu",4))menu_act=*d;if(d->id.len==7&&!memcmp(d->id.data,"service",7))svc=*d;return 1;};
 h.config.register_float=[](uintptr_t,pengvin_utf8_t,pengvin_utf8_t,pengvin_utf8_t,double d,double,double,double,pengvin_config_float_fn,uintptr_t)->uint32_t{cfg[next_id]=d;return next_id++;};
 h.programs.run=[](uintptr_t,const pengvin_program_run_t*,pengvin_program_started_t*o){fl_asked++;int p[2],e[2];if(pipe(p)||pipe(e))return 5;time_t t=time(nullptr)-600;char b[99];tm g;gmtime_r(&t,&g);int n=(int)strftime(b,99,"METAR KMIA %d%H%MZ 09010KT 10SM -RA OVC020 20/18 A3000 RMK AO2",&g);if(write(p[1],b,n)<0)return 5;close(p[1]);close(e[1]);o->output=p[0];o->errors=e[0];return 0;};
 h.config.register_bool=[](uintptr_t,pengvin_utf8_t k,pengvin_utf8_t,pengvin_utf8_t,bool d,pengvin_config_bool_fn,uintptr_t)->uint32_t{if(k.len==7&&!memcmp(k.data,"florida",7))fl_id=next_id;if(k.len==7&&!memcmp(k.data,"unlocks",7))d=false;/* every train at once, */if(k.len==5&&!memcmp(k.data,"ranks",5))d=false;/* and the pay of the settings */cfg[next_id]=d;return next_id++;};
 h.config.get_float=[](uintptr_t,uint32_t i){return cfg.at(i);}; h.config.get_bool=[](uintptr_t,uint32_t i){return cfg.at(i)!=0;};
 h.config.set_float=[](uintptr_t,uint32_t i,double d){cfg.at(i)=d;return true;}; h.config.set_bool=[](uintptr_t,uint32_t i,bool d){cfg.at(i)=d;return true;};
 h.events.emit=emit; static pengvin_event_fn ready; h.events.subscribe=[](uintptr_t,pengvin_utf8_t,pengvin_event_fn f,uintptr_t)->uint64_t{ready=f;return 1;};
 vready=false;
 h.fibers.spawn=[](uintptr_t,pengvin_fiber_fn f,uintptr_t)->uint64_t{for(Fib&q:fibs)if(!q.live){q.fn=f;getcontext(&q.c);q.c.uc_stack.ss_sp=q.stk;q.c.uc_stack.ss_size=sizeof q.stk;q.c.uc_link=&hostc;makecontext(&q.c,fmain,0);q.live=true;return 1;}return 0;};
 h.fibers.wait=[](uintptr_t,double){if(!infib)return false;swapcontext(&cur->c,&hostc);return true;};
 img=(uint8_t*)mmap(0,0xB000000,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);h.title_base=(uintptr_t)img;h.title_image_size=0x5000000;{auto w=[](uint32_t at,std::initializer_list<int>b){for(int x:b)img[at++]=x;};auto rel=[](uint32_t at,uint32_t to){int32_t d=to-(at+4);memcpy(img+at,&d,4);};memset(img+0x4AA1700,0xCC,0x100);w(0x4AA1740,{0x88,0x0D});rel(0x4AA1742,0x4F00000);img[0x4AA1746]=0xC3;memset(img+0x1000000,0xCC,0x400);w(0x1000100,{0x48,0x83,0xEC,0x28,0x80,0x3D});rel(0x1000106,0x4EFFFFF);w(0x100010A,{0,0x75,0x10,0xC3});memset(img+0x2000000,0xCC,0x200);w(0x2000040,{0x90,0xE8});rel(0x2000042,0x1000100);img[0x2000046]=0xC3;}
 h.natives.exists=[](uint64_t){return true;};h.natives.invoke=inv;
 h.memory.read=[](uintptr_t a,uint8_t*o,size_t n){memcpy(o,(void*)a,n);return true;};
 h.audio.clip_play_pcm=[](uintptr_t,uint32_t slot,uint32_t rate,uint16_t ch,const float*d,size_t n,float g){if(mute)return false;if(slot!=6){puts("  FAIL a slot that is not the horn's");bad++;}{float top=0;for(size_t i=0;i<n;i++)top=std::max(top,std::fabs(d[i]));if(ch!=1||n<rate*2||top<.5f||top>1){puts("  FAIL the horn");bad++;}if(std::fabs(d[0])>.01||std::fabs(d[n-1])>.01){puts("  FAIL the horn clicks");bad++;}horns++;blowing=true;return true;}};
 h.audio.clip_set_volume=[](uintptr_t,uint32_t,float){};h.audio.clip_stop=[](uintptr_t,uint32_t){blowing=false;};h.audio.clip_is_playing=[](uintptr_t,uint32_t){return blowing;};
 // The bell: strokes in the launcher's mixer, whose panning and fading are worked out here as the launcher does.
 h.audio.spatial_set_listener=[](uintptr_t,float x,float y,float z,float yaw){if(x||y||z||yaw){puts("  FAIL the listener");bad++;}};
 h.audio.spatial_play_at=[](uintptr_t,const float*d,size_t n,uint32_t rate,uint16_t ch,float x,float y,float z,float near,float far,float g)->uint32_t{if(mute)return 0;float top=0;for(size_t i=0;i<n;i++)top=std::max(top,std::fabs(d[i]));if(ch!=1||n!=rate||top<.2f||top>1||voices.size()>=32||near>far){puts("  FAIL the bell");bad++;}rings++;struck=simtime;voices[++last_voice]={x,y,z,g,simtime+1};return last_voice;};
 h.audio.spatial_move_voice=[](uintptr_t,uint32_t v,float x,float y,float z){if(!voices.count(v))return false;auto&o=voices[v];o.x=x;o.y=y;o.z=z;return true;};
 h.audio.spatial_set_volume=[](uintptr_t,uint32_t v,float g){if(!voices.count(v))return false;voices[v].g=g;return true;};
 h.audio.spatial_stop_voice=[](uintptr_t,uint32_t v){stops++;return voices.erase(v)>0;};
 h.input.is_key_down=[](uint8_t k){return keys[k];};h.input.pad_state=[](uint32_t,pengvin_pad_t*){return false;};h.input.window_focused=[]{return true;};
 h.input_ext.focus_held=[](uintptr_t){return false;};h.input_ext.block_key=[](uintptr_t,uint8_t k){if(k=='W')W.blockedW=true;};
 void*l=dlopen(v[1],RTLD_NOW|RTLD_LOCAL);if(!l){puts(dlerror());return 1;}
 cb.size=sizeof cb; auto e=(pengvin_mod_entry_fn)dlsym(l,"pengvin_mod_entry"); if(!e(&h,&cb)){puts("refused");return 1;}
 if(getenv("OLD")){printf("old settings: top %.0f seat_side %.2f metric %.0f job %.0f\n",cfg[1],cfg[6],cfg[13],cfg[JOB]);for(auto&s:logs)puts(s.c_str());W.v=5;run(.2);toasts.clear();press();for(auto&t:toasts)puts(t.c_str());return 0;}
 puts("0 VISE starts after the mod");CHECK(offers==1&&!vtick);vready=true;ready(0,{},{});CHECK(vtick!=nullptr);
 CHECK(cfg[18]==1);run(.1);
 cfg[23]=0;puts("1 moving train, driven from on board");W.v=12;press();run(.5);
 CHECK(!W.stops);CHECK(std::fabs(W.v-12)<.5);CHECK(W.blockedW);
 keys['W']=1;run(60);CHECK(W.v>40&&W.v<=160/3.6f+.01);
 keys['W']=0;float b=W.v;run(5);CHECK(W.v<b&&W.v>b-1);
 keys['G']=1;run(1);keys['G']=0;CHECK(W.whistles==1);
 keys['S']=1;run(20);CHECK(W.v==0);keys['S']=0;run(.1);keys['S']=1;run(20);CHECK(W.v<-12&&W.v>=-16.67);
 keys['S']=0;keys['W']=1;run(20);CHECK(W.v==0);keys['W']=0;run(.1);keys['W']=1;run(5);CHECK(W.v>0);
 keys['W']=0;keys[0x20]=1;run(4);CHECK(W.v==0);keys[0x20]=0;
 keys['W']=1;run(10);keys['W']=0;press();run(.3);CHECK(!W.stops);run(8);CHECK(W.v==0&&!W.stops);run(10);CHECK(W.stops);CHECK(!W.blockedW);
 puts("2 no train");W=World{};W.train=false;toasts.clear();press();CHECK(toasts.size()==1&&W.stops);
 puts("3 train only in a bystander's list");W=World{};W.own=false;press();run(1);CHECK(!W.stops);press();run(5);press();run(1);CHECK(!W.stops&&W.blockedW);press();run(12);CHECK(W.stops);
 puts("4 already a passenger");W=World{};W.in=3;press();run(1);CHECK(!W.stops&&W.in==3&&W.moves==0);press();run(12);CHECK(W.stops&&W.in==3);
 puts("5 left behind, not seated");W=World{};cfg[5]=0;press();keys['W']=1;run(5);CHECK(W.v>3);keys['W']=0;W.dist=500;run(1);CHECK(W.stops);cfg[5]=1;
 puts("6 blocked train");W=World{};press();run(1);toasts.clear();W.blocked=true;keys['W']=1;run(8);CHECK(toasts.size()==1);CHECK(W.cmd<10);keys['W']=0;W.train=false;run(1);
 puts("7 out of reach");W=World{};W.dist=70;press();run(1);CHECK(W.stops);
 const V seat{.2f,9.1f,1.4f}; auto freed=[]{return !W.sitting&&!W.frozen&&W.solid&&!W.hidden;};
 cfg[GS]=0;
 puts("12 no driver: passenger seat");W=World{};press();run(4);CHECK(W.sitting&&!W.hidden);CHECK(gap({-.75f,1.1f,2.2f},3)<.05);press();run(12);CHECK(freed());CHECK(std::fabs(W.p.x-W.dist)<.05);
 puts("16 freight train without a driver in sight");W=World{};W.model=0x9C1EF98E53D915CF;W.v=12;press();run(1);CHECK(W.moves==0&&!W.stops);press();run(12);
  puts("77 a metro nobody drives: the cab is free");double gs=cfg[14];cfg[14]=1;auto has=[&](const char*t){for(auto&x:logs)if(x.find(t)!=std::string::npos)return true;return false;};for(int k:{2,0,1}){logs.clear();W=World{};W.v=0;W.flip=3;W.model=k==2?0x2B33B0680B745963:0x0D9CA116D9C1B64A;W.noseat=k==1;W.p.y=-34;press();run(1.5);bool cab=has("its cab is free"),held=has("sitting at -0.96 10.22 2.20"),game=has("asking the game for the driver's seat");printf("  %d %d %d\n",cab,game,held);CHECK(k==2?!cab&&!game:k==0?cab&&game&&!held:game&&held);press();run(30);}cfg[14]=gs;W=World{};W.driver=true;press();run(1);press();run(30);logs.clear();W=World{};
 puts("35 a passenger near the coupling is not the driver");W=World{};W.driver=W.loco=W.mixed=true;W.out=true;W.dp={W.dist,W.along-.5f,1};press();run(1);CHECK(!W.deleted&&std::fabs(W.dp.y+.5f)<.01f&&std::fabs(W.dp.x-W.dist)<.01f&&W.in==0);press();run(12);
 quick("35"); puts("8 the driver's place");W=World{};W.driver=true;press();run(4);CHECK(W.sitting&&W.frozen&&!W.solid&&W.out&&!W.hidden);CHECK(gap(seat,2)<.02);
 keys['W']=1;run(40);CHECK(W.v>30);CHECK(gap(seat,2)<.05);keys['W']=0;press();run(20);CHECK(freed());CHECK(std::fabs(gap({-10,W.p.y-pos(2).y,0},2))>1);CHECK(std::fabs(W.p.x-pos(3).x)>2.5f);run(15);CHECK(W.stops);
 puts("9 on a curve, train facing another way");W=World{};W.driver=true;W.h=2.2f;press();run(4);CHECK(gap(seat,2)<.02);CHECK(std::fabs(std::remainder(W.ph-W.h,6.2831853f))<.01);
 for(int k:{0x21,0x22,0x23,0x24,0x25,0x26}){keys[k]=1;run(.5);keys[k]=0;}CHECK(gap(seat,2)<.02&&!cfg[GS]);press();run(12);CHECK(freed());  // those keys are the game's
 for(int i=6;i<9;i++)cfg[i]=0;
 puts("10 the driver is kept at the middle of the car");W=World{};W.driver=W.vague=true;W.p.y=20;press();run(4);CHECK(gap({.5f,7.6f,1.4f},2)<.05);press();run(12);CHECK(freed());
 puts("11 same, no bones, other end");W=World{};W.driver=W.vague=W.boneless=true;W.p.y=8;press();run(4);CHECK(gap({-.5f,-7.6f,1.4f},2)<.05);press();run(12);CHECK(freed());
 puts("13 the game keeps moving the player away");W=World{};W.driver=true;W.stuck=true;press();run(2);CHECK(freed()&&!W.stops);press();run(12);
 puts("14 train vanishes while seated");W=World{};W.driver=true;press();run(1);W.train=false;run(1);CHECK(freed());
 puts("15 driver vanishes while seated");W=World{};W.driver=true;press();run(1);W.driver=false;run(3);CHECK(gap(seat,2)<.05);press();run(12);W.hidden=false;CHECK(W.stops&&freed());
 puts("17 engine driver without a seat entry");W=World{};W.driver=W.loco=true;W.model=0xB93E52D4DD9036FF;press();run(4);CHECK(gap(seat,2)<.02);press();run(12);CHECK(freed());
 puts("18 seat switched off");W=World{};W.driver=true;cfg[5]=0;press();run(1);CHECK(W.moves==0&&!W.stops);press();run(12);CHECK(W.stops);
 cfg[5]=1;cfg[GS]=1; auto from=[&](V a,V b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y));};
 puts("19 the game's own seat");W=World{};W.driver=true;press();run(2);CHECK(W.in==2&&W.out&&!W.frozen&&W.solid&&!W.sitting&&W.moves==0);CHECK(from(W.dp,{0,1,0})<.1&&std::fabs(W.dp.z-.5f)<.1);
 keys['W']=1;run(20);keys['W']=0;CHECK(W.v>20&&W.in==2&&W.moves==0);press();run(20);CHECK(W.in==0&&freed());CHECK(std::fabs(W.p.x-pos(3).x)>2.5f);
 puts("20 T again: back in the cab without a driver");W.p={pos(2).x-3,pos(2).y+7,.5f};press();run(2);CHECK(W.in==2);press();run(15);CHECK(W.in==0&&W.stops);
 puts("21 driver will not get out");W=World{};W.driver=W.stubborn=true;press();run(2);CHECK(W.deleted&&W.in==2);press();run(15);CHECK(W.in==0);
 puts("22 only the second way works");W=World{};W.driver=W.warponly=true;press();run(2);CHECK(W.in==2);press();run(15);
 puts("23 no game seat: held in place");W=World{};W.driver=W.noseat=true;press();run(4);CHECK(W.in==0&&W.sitting&&W.frozen);CHECK(gap(seat,2)<.02);press();run(15);CHECK(freed());
 puts("24 the seat is moved in the menu, and is remembered");{auto key=[&](uint8_t k,int n=1){for(;n--;){CHECK(cb.on_key(cb.user,k,true,0,0));cb.on_key(cb.user,k,false,0,0);run(.05);}run(.2);};const uint8_t up=0x26,down=0x28,left=0x25,right=0x27,enter=0x0D,back=0x08;
  W=World{};W.driver=true;press();run(2);CHECK(W.in==2);for(int k:{0x21,0x22,0x23,0x24}){keys[k]=1;run(.5);keys[k]=0;}CHECK(W.in==2&&cfg[GS]==1);
  if(getenv("DATA")){menu_act.callback(menu_act.user,1);run(.3);key(down,8);key(enter);key(right,6);run(1);CHECK(W.in==0&&W.sitting&&cfg[GS]==0&&std::fabs(cfg[8]-.3)<.01);printf("  %.2f higher\n",cfg[8]);CHECK(std::fabs(gap(seat,2)-.3f)<.05);
   key(left,6);CHECK(std::fabs(cfg[8])<.01&&gap(seat,2)<.05);key(down);key(right,5);CHECK(std::fabs(std::fabs(cfg[7])-.5)<.01&&std::fabs(gap(seat,2)-.5f)<.05);key(down);key(right,2);CHECK(std::fabs(std::fabs(cfg[6])-.1)<.01);
   key(down);key(enter);CHECK(cfg[9]);key(down,2);key(enter);CHECK(!cfg[9]&&!cfg[8]&&!cfg[7]&&!cfg[6]&&W.in==0);run(1);CHECK(gap(seat,2)<.05);key(up);key(right);run(1);CHECK(W.in==2&&!W.frozen&&W.solid&&!W.sitting&&cfg[GS]==1);
   key(enter);run(1);CHECK(W.in==0&&W.sitting&&cfg[GS]==0);key(enter);run(1);CHECK(W.in==2);press();run(15);CHECK(freed()&&W.in==0);toasts.clear();key(up,4);key(right);run(1);bool told=false;for(auto&x:toasts)told|=x.find("driver's seat")!=std::string::npos;printf("  told %d\n",told);CHECK(!cfg[8]&&cfg[GS]==1);key(back);key(up,8);menu_act.callback(menu_act.user,1);run(.3);
  }else{press();run(15);CHECK(freed()&&W.in==0);}}
 puts("25 the game lets the player out");W=World{};W.driver=true;press();run(2);W.p=pos(1);W.in=0;run(2);CHECK(freed()&&!W.stops);press();run(15);CHECK(W.stops);
 puts("26 train vanishes from under the game's seat");W=World{};W.driver=true;press();run(2);W.train=false;W.in=0;run(1);CHECK(freed());W=World{};press();run(1);CHECK(W.in==0||W.in==2);press();run(12);
 auto crowd=[&]{for(int k=0;k<4;k++)W.crowd[10+k]={W.dist-3,W.along-3+2.f*k,1.f};W.crowd[18]={W.dist-3,W.along,1};W.crowd[19]={W.dist-3,W.along,1};W.crowd[17]={W.dist-20,W.along,1};};
 puts("27 pay by the minute");W=World{};wallet=100;subs.clear();W.driver=true;press();run(1.3);keys['W']=1;run(60);keys['W']=0;CHECK(wallet==100);press();run(40);CHECK(wallet>=155&&wallet<=200);for(auto&x:subs)printf("  sub %s\n",x.c_str());CHECK(subs.size()>=2);printf("  wallet %lld\n",(long long)wallet);
 quick("27");puts("28 passengers walk on, and off at the next stop");W=World{};W.driver=W.walks=true;W.seats=20;crowd();wallet=0;press();run(3);CHECK(W.sits.size()==4&&!W.sits.count(18)&&!W.sits.count(19)&&!W.sits.count(17));CHECK(wallet==0);
 keys['W']=1;run(20);keys['W']=0;CHECK(W.sits.size()==4);keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;W.crowd[30]={W.dist-3,W.along,1};{int64_t b=wallet;run(4);CHECK(W.sits.size()==3&&W.sits.count(30));int down=0;for(int k=0;k<4;k++)if(!W.sits.count(10+k)){down++;printf("  %d: %.2f %.2f %.2f\n",k,W.crowd[10+k].x-W.dist,W.crowd[10+k].y-W.along,W.crowd[10+k].z);CHECK(std::fabs(W.crowd[10+k].x-(W.dist-2.6f))<.1&&std::fabs(W.crowd[10+k].z-1)<.1);}CHECK(down==2);CHECK(wallet==b);}
 run(3);CHECK(W.sits.size()==3);keys['W']=1;run(2);keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;run(5);CHECK(W.sits.size()==3);
 CHECK(wallet==0);press();while(W.in==2)run(.05);run(.1);CHECK(wallet>=60+45&&wallet<200);{auto w=wallet;run(12);CHECK(wallet==w);}
 puts("29 they do not walk: put in their seats");W=World{};W.driver=true;W.seats=20;crowd();wallet=0;press();run(3);CHECK(W.sits.empty());run(6);CHECK(W.sits.size()==4&&wallet==0);press();run(12);CHECK(wallet==60);
 puts("30 no seats: they stand inside");W=World{};W.driver=true;crowd();wallet=0;press();run(9);CHECK(W.sits.empty()&&wallet==0);CHECK(std::fabs(W.crowd[10].x-W.dist)<.5);press();run(12);CHECK(wallet==60);
 puts("31 leaving early");W=World{};W.driver=true;W.seats=20;crowd();wallet=0;press();run(3);keys['W']=1;run(3);keys['W']=0;CHECK(W.sits.empty()&&W.v>0);CHECK(wallet==0);press();run(15);
 puts("32 the inventory is not ready");W=World{};W.driver=W.walks=true;W.seats=20;crowd();wallet=0;vlocked=true;press();run(5);press();run(12);CHECK(wallet==0);vlocked=false;run(3);CHECK(wallet==60);
 puts("33 derailed");W=World{};W.driver=true;press();run(1);keys['W']=1;run(20);toasts.clear();wallet=0;W.blocked=W.tipped=true;W.v=0;run(4);keys['W']=0;CHECK(toasts.size()==1&&W.in==2&&wallet==0);press();run(1);CHECK(W.in==0&&freed());CHECK(wallet>0);CHECK(!W.stops);
 puts("34 job off");W=World{};W.driver=W.walks=true;W.seats=20;crowd();wallet=0;cfg[JOB]=0;press();run(5);CHECK(W.sits.empty());press();run(12);CHECK(wallet==0);cfg[JOB]=1;
 quick("35");puts("36 a truck would hit the train");
 auto fast=[&]{W=World{};W.driver=true;W.v=20;press();run(2);keys['W']=1;run(.5);keys['W']=0;};
 auto car=[&](float ahead,float side,float v,bool obeys=true){V q=pos(2);W.road[40]={{q.x+side,q.y+15+ahead,0},{side>0?-v:v,0,0},v,0,obeys};};
 cfg[16]=0;fast();car(50,45,15);{float g=drive_by(4,40);printf("  without: %.1f\n",g);CHECK(g<1);CHECK(!W.road[40].told);}press();run(25);
 cfg[16]=1;fast();car(50,45,15);{float g=drive_by(6,40);printf("  with: %.1f, told %d, x %.1f\n",g,W.road[40].told,W.road[40].p.x-W.dist);CHECK(g>2);CHECK(W.road[40].told>0);run(8);CHECK(W.road[40].p.x<W.dist-20);}press();run(25);
 puts("37 its brakes do nothing");fast();car(50,45,15,false);{float g=drive_by(5,40);printf("  %.1f, slowed %d\n",g,W.road[40].shoved);CHECK(g>2&&W.road[40].shoved>0);}press();run(25);
 puts("38 every meeting, from both sides");{int hits=0,n=0;for(float sp:{8.f,14.f,22.f})for(float side:{-55.f,-35.f,35.f,55.f})for(float a:{0.f,20.f,40.f,60.f}){fast();car(a,side,sp);float g=drive_by(7,40);n++;if(g<.5){hits++;printf("  hit: %.0f m/s side %.0f ahead %.0f\n",sp,side,a);}press();run(25);}printf("  %d of %d hit\n",hits,n);CHECK(hits==0);}
 cfg[16]=0;{int hits=0;for(float sp:{8.f,14.f,22.f})for(float side:{-55.f,-35.f,35.f,55.f})for(float a:{0.f,20.f,40.f,60.f}){fast();car(a,side,sp);hits+=drive_by(7,40)<.5;press();run(25);}printf("  %d of 48 hit when switched off\n",hits);CHECK(hits>5);}cfg[16]=1;
 puts("39 others are left alone");fast();car(58,12,12);{float g=drive_by(4,40);printf("  across in time: %.1f, told %d\n",g,W.road[40].told);CHECK(W.road[40].told==0&&g>1);}press();run(25);
 fast();car(30,14,0);W.road[40].v={0,18,0};W.road[40].want=18;drive_by(6,40);CHECK(W.road[40].told==0);press();run(25);
 fast();car(50,45,15);W.road[40].p.z=7;drive_by(5,40);CHECK(W.road[40].told==0);press();run(25);
 fast();car(50,2,0);W.road[40].v={-.1f,0,0};W.road[40].want=6;drive_by(4,40);CHECK(W.road[40].told==0);press();run(25);
 puts("40 in a curve");{int hits=0;for(float t:{40.f,60.f,80.f}){W=World{};W.driver=true;W.R=130;W.v=18;W.dist=0;press();run(3);float a=(W.along+15+t)/W.R;V o{W.R*(1-std::cos(a)),W.R*std::sin(a),0},d{-std::cos(a),std::sin(a),0};W.road[40]={{o.x+d.x*40,o.y+d.y*40,0},{-d.x*14,-d.y*14,0},14};float g=drive_by(6,40);printf("  %.0f ahead: %.1f, told %d\n",t,g,W.road[40].told);hits+=g<1;press();run(25);}CHECK(hits==0);}
 puts("41 derailed upright, leaning a few seconds after the hit");W=World{};W.driver=true;press();run(1);keys['W']=1;run(20);keys['W']=0;W.blocked=true;W.v=0;run(3);toasts.clear();run(2);W.tipped=true;run(3);CHECK(toasts.size()==1&&toasts[0].find("off the rails")!=std::string::npos);press();run(2);CHECK(W.in==0&&!W.stops);
 puts("42 station icons");CHECK(scripts=="{\"name\":\"OffTheRails\",\"dir\":\""+mod_+"/scripts\"}");run(6);CHECK(stations=="{\"name\":\"off_the_rails:stations\",\"payload\":{\"show\":true}}");cfg[17]=0;run(.1);CHECK(stations=="{\"name\":\"off_the_rails:stations\",\"payload\":{\"show\":false}}");stations.clear();run(6);CHECK(stations=="{\"name\":\"off_the_rails:stations\",\"payload\":{\"show\":false}}");cfg[17]=1;run(.1);CHECK(stations=="{\"name\":\"off_the_rails:stations\",\"payload\":{\"show\":true}}");
 puts("43 the gates close ahead of the train, and open behind it");
 for(int k=0;k<13;k++){bool curve=k==2,back=k==3,off=k==4,far=k==5,refuse=k==6,idle=k==7;gperiod=k==12?0:k>=8?.15:.9;glockable=k!=9;barriers(W=World{},curve?130:0);W.driver=true;W.v=k==1?40:back||idle?0:15;cfg[18]=!off;grefuse=refuse;asks=locks=0;
  float y0=back?W.along-120:W.along+(k==1?800:curve?150:400);if(idle)y0=W.along+100;gate(0,y0,-14,curve);gate(1,y0+8,14,curve);gate(2,y0,far?20:140,curve);if(far){gate(0,y0,-60,0);gate(1,y0,60,0);gate(2,y0,-14,0);*(uint64_t*)(gmod[2]+0x60)=5;}
  press();if(back){run(2);keys['S']=1;}else run(.5);float down=1e9,worst=0;bool other=false;
  if(k==11){while(!glock[0])run(.1);press();run(40);printf("  handed back: %.2f locked %d\n",grat[0],glock[0]);CHECK(grat[0]>.9&&grat[1]>.9&&!glock[0]&&!glock[1]);gperiod=.9;continue;}
  for(int t=0;t<60*(k==1?35:50);t++){if(k==10&&glock[0])gperiod=1e9;run(1/60.);float g=std::max(grat[0],grat[1]),a=W.along,lo=a-13,hi=a+28;if(g<.05&&down>1e8)down=back?lo-y0:y0-hi;if(hi>y0&&lo<y0+8){worst=std::max(worst,g);}other|=grat[2]<.9;}
  keys['S']=0;printf("  case %d: down %.0f m before, worst %.2f while there, after %.2f, asked %d, locks %d, other %d\n",k,down,worst,grat[0],asks,locks,other);
  if(k==9){CHECK(asks<=6&&!glock[0]&&!glock[1]&&grat[0]>.9);}else if(k<4||k>=8){CHECK(down<1e8&&down>30&&worst<.1&&grat[0]>.9&&grat[1]>.9&&!other&&!glock[0]&&!glock[1]);CHECK(asks<400);}else if(k==6){CHECK(asks==1);}else CHECK(asks==0&&locks==0&&grat[0]>.9);
  CHECK(W.in==2||W.in==0);keys[0x20]=1;run(20);keys[0x20]=0;press();run(15);grefuse=false;cfg[18]=1;}
 gperiod=.15;glockable=true;
 puts("53 one broken gate does not matter to the others");barriers(W=World{},0);W.driver=true;W.v=15;gate(0,W.along+400,-14,0);gate(1,W.along+408,14,0);gate(2,W.along+520,-14,0);gbroken=0;asks=locks=0;press();run(.5);{float w1=0,w2=0;for(int t=0;t<60*55;t++){run(1/60.);float hi=W.along+28,lo=W.along-13;if(hi>408&&lo<408)w1=std::max(w1,grat[1]);if(hi>520&&lo<520)w2=std::max(w2,grat[2]);}printf("  %.2f %.2f asked %d\n",w1,w2,asks);CHECK(w1<.1&&w2<.1&&W.along>540&&!glock[0]&&!glock[1]&&!glock[2]&&asks<8);}gbroken=-1;press();run(40);
 puts("54 stop and go before a crossing, on a path that sways");barriers(W=World{},0);W.driver=true;W.v=7;gate(0,W.along+120,-14,0);gate(1,W.along+128,14,0);press();run(.5);{int turns=0;float was=1;bool rising=false;auto watch=[&](double s){for(int i=0;i<int(s*60);i++){run(1/60.);if(grat[0]>was+.001f&&!rising){turns++;rising=true;}if(grat[0]<was-.001f)rising=false;was=grat[0];}};
  watch(3);for(int k=0;k<4;k++){W.h=(k&1?-.05f:.05f);watch(.4);}W.h=0;for(int k=0;k<4;k++){keys['S']=1;while(W.v>0)watch(.05);keys['S']=0;watch(4);keys['W']=1;watch(1);keys['W']=0;watch(1);}printf("  rose %d times, %.2f, front %.0f m before\n",turns,grat[0],120-W.along-28);CHECK(turns==0&&grat[0]<.05);
  keys[0x20]=1;while(W.v>0)watch(.05);keys[0x20]=0;watch(20);printf("  stands: %.2f\n",grat[0]);if(120-W.along-28>15)CHECK(grat[0]>.9);keys['W']=1;watch(12);keys['W']=0;CHECK(W.along-13>128||grat[0]<.05);watch(10);}keys[0x20]=1;run(20);keys[0x20]=0;press();run(15);
 gperiod=.9;gn=0;
 puts("55 a braking driver who rolls on, beside the train");fast();{V q=pos(2);W.road[40]={{q.x+14,q.y+15,0},{-4,0,0},4};W.road[40].creep=1.5f;float g=1e9;keys[0x20]=1;run(1.5);keys[0x20]=0;g=drive_by(4,40);printf("  %.1f, slowed %d, x %.1f\n",g,W.road[40].shoved,W.road[40].p.x-W.dist);CHECK(g>1.5&&W.road[40].shoved>0);}press();run(25);
 puts("56 stations");auto said=[&](const char*t){for(auto&x:subs)if(x.find(t)!=std::string::npos)return true;return false;};
 cfg[19]=0;W=World{};W.driver=W.walks=true;W.seats=20;W.along=3952;W.p.y+=3952;subs.clear();press();run(12);CHECK(said("Waning Sands. Nobody is waiting"));CHECK(subs.size()==1);for(int k=0;k<3;k++)W.crowd[20+k]={W.dist-6,W.along+2.f*k,1};run(6);CHECK(W.sits.size()>=1&&W.sits.size()<=3);press();run(15);
cfg[19]=1;
 W=World{};W.driver=true;subs.clear();press();run(4);CHECK(said("No platform here. The closest station is"));press();run(15);
 puts("57 people only by the rear carriage, out of the player's reach");W=World{};W.driver=W.walks=true;W.seats=20;W.range=9;for(int k=0;k<6;k++)W.crowd[20+k]={W.dist-30+(k==5?26:0),W.along+22-5.f*k,1};W.crowd[26]={W.dist-24,W.along-3,1};W.crowd[27]={W.dist-17,W.along-3,1};W.crowd[28]={W.dist-10,W.along-3,1};W.crowd[29]={W.dist-22,W.along+24,1};W.crowd[30]={W.dist-14,W.along+24,1};W.crowd[31]={W.dist-7,W.along+24,1};press();run(5);printf("  %zu on board\n",W.sits.size());CHECK(W.sits.count(25)&&W.sits.count(28));press();run(15);
 puts("58 a vehicle stuck against the train");fast();{V q=pos(3);W.road[40]={{q.x+3.4f,q.y,0},{0,0,0},0};run(.5);W.blocked=true;W.v=0;W.road[40].p={pos(3).x+3.4f,pos(3).y,0};toasts.clear();subs.clear();run(4);for(auto&x:toasts)printf("  %s\n",x.c_str());CHECK(toasts.size()==1&&toasts[0].find("stuck against car")!=std::string::npos);keys[0x20]=1;run(4);keys[0x20]=0;CHECK(subs.empty());W.blocked=false;}press();run(25);
 puts("59 a driver who would be across in time still stops before the closed gate");
 for(int k=0;k<4;k++){barriers(W=World{},0);W.driver=true;W.v=8;gperiod=.15;float y=W.along+15+13+75;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(1.5);float side=k&1?-45:45;W.road[40]={{W.dist+side,y,0},{side>0?-14.f:14.f,0,0},14};if(k>1)W.road[40].obeys=false;float nearest_gate=1e9;for(int t=0;t<60*11;t++){run(1/60.);nearest_gate=std::min(nearest_gate,std::fabs(W.road[40].p.x-W.dist)-5.5f);}printf("  stops %.1f m from the arm, told %d\n",nearest_gate,W.road[40].told);CHECK(nearest_gate>2.4&&nearest_gate<12);run(22);printf("  after: %.0f, gates %.2f %.2f\n",W.road[40].p.x-W.dist,grat[0],grat[1]);CHECK(side>0?W.road[40].p.x<W.dist-20:W.road[40].p.x>W.dist+20);press();run(30);}
 puts("60 a gate does not come down on a vehicle");{barriers(W=World{},0);W.driver=true;W.v=5;float y=W.along+28+45;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);W.road[40]={{W.dist+5.5f,y,0},{0,0,0},0};cfg[18]=0;press();run(.6);cfg[18]=1;float low=1;for(int t=0;t<12;t++){run(.05);low=std::min(low,grat[1]);}printf("  %.2f, the other %.2f\n",low,grat[0]);CHECK(grat[1]>.95&&grat[0]<.9);W.road[40].p.x=W.dist-40;run(1.5);CHECK(grat[1]<.2);press();run(30);}
 gperiod=.9;gn=0;
 puts("61 all four headlights stay on");W=World{};W.driver=true;press();run(2);CHECK(beam);beam=false;run(1);CHECK(beam);press();run(12);CHECK(!beam);
 puts("67 gates the train has passed stay up");for(int k=0;k<2;k++){barriers(W=World{},0);W.driver=true;W.nolist=k;W.v=8;gate(0,W.along-90,-5.5,0);press();float low=1;for(int i=0;i<80;i++){W.p.x=W.dist-3;run(.1);low=std::min(low,grat[0]);}CHECK(low>.9);press();run(40);}gn=0;
 puts("64 a long train: gates and drivers wait for the last car");for(int k=0;k<4;k++){barriers(W=World{},0);W.tail=6;W.nolist=k>1;W.base=k==1;W.driver=true;W.v=12;gperiod=.15;float y=W.along+15+13+110;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(2.5);W.road[40]={{W.dist+(k&1?-60:60),y,0},{k&1?9.f:-9.f,0,0},9};float close=1e9,up=0;while(W.along-15*6-9<y+4){W.p.x=W.dist-3;run(.05);if(W.along-15*6-9<y)close=std::min(close,std::fabs(W.road[40].p.x-W.dist)),W.along+28>y?up=std::max(up,std::max(grat[0],grat[1])):0;if(W.along>4000)break;}printf("  closest %.1f, gates at most %.2f\n",close,up);CHECK(close>7&&up<.1);run(20);CHECK(std::fabs(W.road[40].p.x-W.dist)>20&&grat[0]>.9);press();run(40);}gperiod=.9;gn=0;
 puts("74 everyone on the platform gets on, also beside the engine and past the ends");for(int k=0;k<2;k++){cfg[19]=0;W=World{};W.driver=true;W.walks=k;W.seats=20;W.along=k?3952:3300;W.p.y+=W.along;W.crowd.clear();press();const float y[]={-34,-20,-3,2,15,26,40,48};for(int i=0;i<8;i++)W.crowd[20+i]={W.dist-(i%2?6.f:11.f),W.along+y[i],1};W.crowd[30]={W.dist-6,W.along+90,1};W.crowd[31]={W.dist-32,W.along,1};run(28);printf("  %zu on board\n",W.sits.size());CHECK(k?W.sits.size()==8&&!W.sits.count(30)&&!W.sits.count(31):W.sits.size()<5);press();run(20);}cfg[19]=1;
 puts("62 crowds by the size of the station");
 auto at=[&](float x,float y){W=World{};W.driver=W.walks=true;W.seats=40;W.dist=x+6;W.along=y;W.p={W.dist-10,y+1,.5f};W.crowd[10]={W.dist-19,W.along,1};made=0;subs.clear();};
 int big_low=99,small_high=0;for(int k=0;k<6;k++){at(-1544,-193);press();run(12);int n=W.sits.size();big_low=std::min(big_low,n);for(auto&c:W.crowd)if(c.first>=20&&!W.sits.count(c.first))printf("  left %.1f %.1f\n",c.second.x-W.dist,c.second.y-W.along);press();run(25);at(1,3952);press();run(12);small_high=std::max(small_high,(int)W.sits.size());CHECK(W.sits.size()>=1);press();run(25);}printf("  city at least %d, country at most %d\n",big_low,small_high);CHECK(big_low>=9&&small_high<=6);
 at(-1544,-193);makes=false;press();run(12);CHECK(W.sits.size()==0&&said("Nobody is waiting"));makes=true;press();run(25);
 puts("63 getting off where nobody waits");at(-1544,-193);press();run(12);{size_t n=W.sits.size();keys['W']=1;run(20);keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;makes=false;W.dist=1+6;W.along=3952;run(6);printf("  %zu on board, then %zu\n",n,W.sits.size());CHECK(W.sits.size()<n&&W.sits.size()>0);makes=true;}press();run(25);
 puts("65 corners: warning, derailing");{auto logged=[&](const char*t){int n=0;for(auto&l:logs)n+=l.find(t)!=std::string::npos;return n;};
  auto bend=[&](float v,int gives,int secs){logs.clear();toasts.clear();W=World{};W.driver=true;W.R=90;W.gives=gives;W.v=v;press();run(secs);};
  cfg[20]=0;bend(33,1,8);CHECK(!W.wrecks&&W.v>30);press();run(40);
  cfg[20]=1;bend(22,1,8);CHECK(!W.wrecks);press();run(40);
  bend(33,1,1.5);CHECK(W.wrecks==1&&logged("says it is off the rails")==1&&W.road.empty());int m=W.moves;run(1);W.v=0;W.tipped=W.blocked=true;run(2);CHECK(toasts.size()&&toasts.back().find("off the rails")!=std::string::npos&&W.wrecks==1);press();run(2);CHECK(W.in==0&&!W.stops);
  bend(33,0,8);CHECK(W.wrecks==2&&W.v>30&&logged("stayed on the rails")==1);run(20);CHECK(W.wrecks>=3);press();run(40);CHECK(W.in==0&&W.stops);
  cfg[20]=0;logs.clear();W=World{};W.driver=true;W.v=30;W.along=-1000;W.p.y-=1000;press();run(1);CHECK(!logged("a warning"));press();run(40);
  for(float v:{44.f,20.f}){logs.clear();W=World{};W.driver=true;W.dist=-6778;W.along=300;W.p={-6779,301,.5f};W.v=v;press();run(4);printf("  at %.0f m/s: %d\n",v,logged("a warning"));CHECK(logged("slow down to 23.0")==(v>40));press();run(40);}
  logs.clear();W=World{};W.driver=true;W.dist=-6778;W.along=700;W.p={-6779,701,.5f};W.v=44;press();run(1);CHECK(!logged("slow down to 23.0"));press();run(40);}
 puts("66 bells and lights");for(int k=0;k<3;k++){barriers(W=World{},0);W.driver=true;W.v=15;rings=stops=lamps=0;voices.clear();mute=k==2;if(k==1){cfg[21]=0;cfg[22]=0;}float y=W.along+15+13+250;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();W.p.x=W.dist-3;run(.5);CHECK(voices.empty());float far=0,near=0;while(W.along<y+20){W.p={W.dist-3,W.along,.5f};run(.1);if(std::fabs(W.along-(y-80))<2)far=loudness();if(std::fabs(W.along-y)<2)near=loudness();}printf("  loudness %.2f at 80 m, %.2f there, %d lights\n",far,near,lamps);
  if(k==0){CHECK(!voices.empty()&&lamps>60&&near>3*far&&near>.2&&near<=.6&&far>0);int was=rings;run(1);CHECK(std::abs(rings-was-3)<=1&&voices.size()<=4);for(int i=0;i<200;i++){W.p={W.dist-3,W.along,.5f};run(.1);}CHECK(voices.empty());int l=lamps;run(1);CHECK(lamps==l);}
  if(k==1)CHECK(!rings&&!lamps); if(k==2)CHECK(!rings&&lamps>60); press();run(40);cfg[21]=60;cfg[22]=1;mute=false;}gn=0;
 puts("80 the bell has a place, and stops with the game");{barriers(W=World{},0);W.driver=true;W.v=0;W.v=15;camturn=0;float y=W.along+15+13+120;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();while(W.along<y-60){W.p={W.dist-3,W.along,.5f};run(.1);}
  float l,r,L,R;auto look=[&](float t){camturn=t;run(.05);ears(l,r);printf("  turned %.1f: left %.3f right %.3f\n",t,l,r);};
  look(0);CHECK(l>0&&std::fabs(l-r)<.02);float ahead=l;look(1.5708f);CHECK(r>3*l&&l>0);look(-1.5708f);CHECK(l>3*r&&r>0);look(3.14159f);CHECK(std::fabs(l-r)<.02&&l<ahead);camturn=0;
  auto quiet=[&](const char*how){run(.15);const bool none=voices.empty();int was=rings;run(2);printf("  %s: %zu voices, %d strokes\n",how,voices.size(),rings-was);return none&&voices.empty()&&rings==was;};
  float v=W.v;W.v=0;W.blocked=true;run(.5);CHECK(!voices.empty());
  img[0x7446278]=77;run(1);CHECK(!voices.empty());img[0x7446278]=0;
  img[0x7446278]=1;CHECK(quiet("pause menu, by its state"));img[0x7446278]=0;run(.5);CHECK(!voices.empty());
  stands=true;CHECK(quiet("pause menu, by the clock"));stands=false;run(.5);CHECK(!voices.empty());
  W.blocked=false;W.v=v;press();run(40);CHECK(voices.empty());}gn=0;
 puts("82 nothing is drawn over the game's menus, and their keys are the game's");{W=World{};W.driver=true;W.v=15;press();run(2);const uint8_t up=PENGVIN_VK_UP;auto key=[&](uint8_t k){bool took=cb.on_key(cb.user,k,true,0,0);cb.on_key(cb.user,k,false,0,0);return took;};
  const int plain=all_drawn();menu_act.callback(menu_act.user,1);run(.2);const int menu=all_drawn();printf("  driving: %d, with the menu: %d\n",plain,menu);CHECK(plain>0);CHECK(menu>plain);CHECK(key(up));
  stands=true;img[0x7446278]=1;run(.2);CHECK(!all_drawn());CHECK(!key(up));menu_act.callback(menu_act.user,1);run(1);CHECK(!all_drawn());
  stands=false;img[0x7446278]=0;run(.1);CHECK(all_drawn()>plain);CHECK(key(up));
  stands=true;run(.2);CHECK(!all_drawn());stands=false;run(.1);CHECK(all_drawn()>plain);menu_act.callback(menu_act.user,1);run(.2);
  img[0x7446278]=1;run(1);printf("  the game plays on in state 1: %d\n",all_drawn());CHECK(all_drawn()>0);img[0x7446278]=0;press();run(20);
  stands=true;run(.2);CHECK(!all_drawn());stands=false;run(.1);}
 puts("71 a gate the path seems to miss stays down with the other");{barriers(W=World{},0);W.driver=true;W.v=15;gperiod=.15;float y=W.along+15+13+250;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);put(gobj+3*0x110,0x78,12.4f);press();float up=0;while(W.along<y+4){W.p={W.dist-3,W.along,.5f};run(.05);if(W.along>y-200&&W.along<y)up=std::max(up,grat[1]);}printf("  at most %.2f\n",up);CHECK(up<.1);run(20);CHECK(grat[0]>.9&&grat[1]>.9);press();run(40);}gperiod=.9;gn=0;
 puts("72 the game's own train is there: no second bell");for(int k=0;k<2;k++){barriers(W=World{},0);W.driver=true;W.v=15;rings=lamps=0;voices.clear();float y=W.along+15+13+200;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(1);if(k)W.road[59]={{W.dist+12,y+90,0},{0,-9,0},9};float heard=0;while(W.along<y){W.p={W.dist-3,W.along,.5f};run(.1);if(k&&W.road[59].p.y<y-40)W.road[59].v={0,0,0},W.road[59].want=0;}printf("  %d rings, told %d\n",rings,k?W.road[59].told:0);CHECK(k?!rings:rings>0);if(k)CHECK(!W.road[59].told&&!W.road[59].shoved);run(10);press();run(40);}gn=0;
 puts("75 a crossing the path misses: cars stop on both sides");for(int k=0;k<2;k++){barriers(W=World{},0);W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280,m=W.dist+12;gate(0,y-4,12-5.5,0);gate(1,y+4,12+5.5,0);press();run(1.5);W.road[40]={{m+(k?-70:70),y,0},{k?14.f:-14.f,0,0},14};float near=1e9;while(W.along<y-120){W.p={W.dist-3,W.along,.5f};run(1/60.);near=std::min(near,std::fabs(W.road[40].p.x-m)-5.5f);}printf("  stops %.1f m from the arm\n",near);CHECK(near>2.4&&near<14);press();run(40);}gperiod=.9;gn=0;
 puts("76 a car gets stuck as the gates come down");for(int k=0;k<5;k++){cfg[23]=k==3?0:100;int stuck=0,ran=0,ok=0,paid=0;for(int n=0;n<(k==3?2:8);n++){barriers(W=World{},0);W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);logs.clear();subs.clear();
  auto drive=[&]{W.road[40]={{W.dist+(k==4?70:36),y,0},{-14,0,0},14};};if(k!=4)drive();press();run(k==4?2.5:.1);if(k==4)drive();bool st=false,down=false;for(int t=0;t<600&&W.along<y+60;t++){W.p={W.dist-3,W.along,.5f};bool b=false;for(auto&x:subs)b|=x.find("stopped on the crossing")!=std::string::npos;st|=b;bool d=false;for(auto&x:subs)d|=x.find("in time")!=std::string::npos;keys['S']=k==0&&b&&!d;keys['W']=!keys['S']&&W.v<15;run(.1);ran+=k==4&&W.along<y-20&&W.road[40].p.x<W.dist+5.5f;if(d&&k==0&&W.road[40].p.x<W.dist-15)break;}
  keys['S']=keys['W']=0;bool d=false;for(auto&x:logs)d|=x.find("the train waited")!=std::string::npos;stuck+=st;paid+=d;ok+=W.road[40].p.x<W.dist-15;press();run(40);}
  printf("  %d stuck, %d waited for, %d got across, %d through a gate that was down\n",stuck,paid,ok,ran);if(k==3)CHECK(!stuck);else if(k==4)CHECK(!stuck&&!ran);else CHECK(stuck>=6);if(k==0)CHECK(paid==stuck&&ok==8);if(k==1)CHECK(!paid);}cfg[23]=0;gperiod=.9;gn=0;
 puts("88 a gate stops a vehicle whose driver cannot be read, but not a trailer");for(int k=0;k<2;k++){barriers(W=World{},0);W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(k?.1:2.5);nodriver=k?41:40;
  W.road[40]={{W.dist+(k?11:60),y,0},{-12,0,0},12};if(k)W.road[41]={{W.dist+18,y,0},{-12,0,0},12};run(8);float x=W.road[40].p.x-W.dist,tail=k?W.road[41].p.x-W.dist:0;printf("  %.1f, trailer %.1f m from the track\n",x,tail);if(k)CHECK(x<-20&&tail<-8);else CHECK(x>5.5f+2.4f&&x<20);press();run(40);}nodriver=1000;gperiod=.9;gn=0;
 puts("89 far traffic without a driver, that takes no speed, is held at the gate and let go");numb=true;for(int k=0;k<4;k++){barriers(W=World{},0);W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(2.5);nodriver=40;
  W.road[40]={{W.dist+(k&1?-70:70),y,0},{k&1?12.f:-12.f,0,0},12};run(8);float x=std::fabs(W.road[40].p.x-W.dist);printf("  %.1f m from the track, held %zu\n",x,W.held.size());CHECK(x>5.5f+2.4f&&x<20&&W.held.count(40));
  if(k==2){nodriver=1000;run(1);CHECK(W.held.count(40));x=std::fabs(W.road[40].p.x-W.dist);CHECK(x>5.5f+2.4f);}if(k==3){cfg[18]=0;run(3);CHECK(W.held.empty());cfg[18]=1;}else{while(W.along-40<y+4){W.p={W.dist-3,W.along,.5f};run(.05);}run(20);CHECK(W.held.empty()&&(k&1?W.road[40].p.x>W.dist+20:W.road[40].p.x<W.dist-20));}press();run(40);CHECK(W.held.empty());}numb=false;nodriver=1000;gperiod=.9;gn=0;
 puts("90 far traffic that goes on when it is frozen is put back, one behind the other");numb=ghost=true;for(int k=0;k<4;k++){jumpy=k&1;const float v=k>1?18:7;barriers(W=World{},0);W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(2.5);nodriver=40;logs.clear();
  W.road[40]={{W.dist+60,y,0},{-v,0,0},v};W.road[41]={{W.dist+75,y,0},{-v,0,0},v};W.road[42]={{W.dist-60,y,0},{v,0,0},v};float low=1e9,gap=1e9,high=0;for(int t=0;t<60*9;t++){run(1/60.);if(!jumpy||int(simtime*60)%15>3){for(int c=40;c<43;c++)low=std::min(low,std::fabs(W.road[c].p.x-W.dist));gap=std::min(gap,W.road[41].p.x-W.road[40].p.x);if(t>480)for(int c=40;c<43;c++)high=std::max(high,std::fabs(W.road[c].p.z));}}
  printf("  %.1f m from the track, %.1f m between them, %.2f m high, held %zu\n",low,gap,high,W.held.size());bool past=false;for(auto&l:logs)past|=l.find("went past")!=std::string::npos||l.find("cannot be held")!=std::string::npos;if(past)for(auto&l:logs)if(l.find("crossing:")!=std::string::npos)printf("  log: %s\n",l.c_str());CHECK(low>5.5f&&gap>4&&high<.05f&&W.held.size()==3&&!past);while(W.along-40<y+4){W.p={W.dist-3,W.along,.5f};run(.05);}CHECK(!past);run(20);CHECK(W.held.empty()&&W.road[40].p.x<W.dist-20&&W.road[41].p.x<W.dist-20&&W.road[42].p.x>W.dist+20);press();run(40);CHECK(W.held.empty());}jumpy=false;
 puts("  put back in vain: it is let go for good");sticky=true;{barriers(W=World{},0);W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(2.5);nodriver=40;logs.clear();W.road[40]={{W.dist+60,y,0},{-9,0,0},9};run(10);int no=0;for(auto&l:logs)no+=l.find("cannot be held")!=std::string::npos;CHECK(no==1&&W.held.empty()&&W.road[40].p.x<W.dist-20);press();run(40);}sticky=numb=ghost=false;nodriver=1000;gperiod=.9;gn=0;
 puts("91 a driver who creeps on at a gate, or turns up while the vehicle is held");pushy=true;for(int k=0;k<4;k++){const bool later=k&1;ghost=numb=later;const float v=k>1?14:8;barriers(W=World{},0);W.driver=true;W.v=9;gperiod=.15;float y=W.along+15+13+155;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(1);nodriver=later?40:1000;logs.clear();
  W.road[40]={{W.dist+55,y,0},{-v,0,0},v};W.road[40].creep=1;float low=1e9;for(int t=0;t<60*30&&W.along-13<y;t++){if(t==60*7){ghost=numb=false;nodriver=1000;}W.p={W.dist-3,W.along,.5f};run(1/60.);low=std::min(low,W.road[40].p.x-W.dist);}
  bool past=false;for(auto&l:logs)past|=l.find("went past")!=std::string::npos;printf("  %.1f m from the track, held %zu\n",low,W.held.size());CHECK(low>5.5f+2.4f&&!past);run(25);CHECK(W.held.empty()&&W.road[40].p.x<W.dist-20);press();run(40);CHECK(W.held.empty());}pushy=numb=ghost=false;nodriver=1000;gperiod=.9;gn=0;
 puts("70 traffic at a gate far ahead of the train");for(int k=0;k<4;k++){barriers(W=World{},0);sets=k!=3;W.driver=true;W.v=18;gperiod=.15;float y=W.along+15+13+280;gate(0,y-4,-5.5,0);gate(1,y+4,5.5,0);press();run(1.5);W.road[40]={{W.dist+(k&1?-70:70),y,0},{k&1?14.f:-14.f,0,0},14};if(k==2)W.road[40].obeys=false;float near=1e9;while(W.along-15<y+4){W.p={W.dist-3,W.along,.5f};run(1/60.);near=std::min(near,std::fabs(W.road[40].p.x-W.dist)-5.5f);}printf("  stops %.1f m from the arm, told %d, sets left %d\n",near,W.road[40].told,openset);if(k==3)CHECK(near<0);else CHECK(near>2.4&&near<12);CHECK(openset==0);run(25);if(k<3)CHECK(k&1?W.road[40].p.x>W.dist+20:W.road[40].p.x<W.dist-20);press();run(40);sets=true;}gperiod=.9;gn=0;
  puts("79 the cab at the rear: forwards is where the driver looks");for(int k=0;k<4;k++){logs.clear();gn=0;W=World{};W.rear=k!=1;W.model=0x0D9CA116D9C1B64A;W.p.y=20;press();run(1.5);
   float y=W.along,low=0,high=0;auto go=[&](double s){for(int i=0;i<s*60;i++){W.p={W.dist-3,W.along,.5f};run(1/60.);low=std::min(low,W.along-y);high=std::max(high,W.along-y);}};
   keys[k==2?'S':'W']=1;go(6);printf("  %.1f to %.1f m, %.1f m/s\n",low,high,W.v);CHECK(k==2?low<-15&&high<.2f:high>15&&low>-.2f);CHECK((W.v>0)==(k==1||k==2));
   keys['W']=keys['S']=0;keys[' ']=1;go(8);keys[' ']=0;go(.5);CHECK(std::fabs(W.v)<.1);y=W.along;low=high=0;keys[k==2?'W':'S']=1;go(5);CHECK(k==2?high>10&&low>-.2f:low<-8&&high<.2f);keys['W']=keys['S']=0;press();run(40);}
  puts("80 the cab at the rear: the gates ahead close");{barriers(W=World{},0);W.rear=true;W.model=0x0D9CA116D9C1B64A;W.p.y=20;gperiod=.15;float y=W.along+15+13+250;gate(0,y-4,-5.5,0);gate(1,y-900,-5.5,0);press();run(1.5);keys['W']=1;float up=1,back=1;while(W.along<y-28){W.p={W.dist-3,W.along,.5f};run(.05);if(W.along>y-90)up=std::min(up,grat[0]);back=std::min(back,grat[1]);}keys['W']=0;printf("  %.2f %.2f\n",up,back);CHECK(up<.1&&back>.9);press();run(40);}gperiod=.9;gn=0;
 puts("82 a metro has a cab at each end");for(int k=0;k<4;k++){auto has=[&](const char*t){for(auto&x:logs)if(x.find(t)!=std::string::npos)return true;return false;};double gs=cfg[14];cfg[14]=1;W=World{};W.model=0x0D9CA116D9C1B64A;W.tail=3;W.flip=k&1?0:63;W.base=9;logs.clear();toasts.clear();
  bool far=k<2;W.p.y=far?-34:20;press();run(2);CHECK(far?(k==0?W.in==63&&!W.frozen:W.in==0&&W.frozen&&has("sitting at 0.96 -10.22")):W.in==2);
  auto go=[&](int key){float y=W.along;keys[key]=1;run(4);keys[key]=0;float d=W.along-y;keys[' ']=1;run(6);keys[' ']=0;run(.5);return d;};
  float a=go('W');printf("  forwards %.1f m\n",a);CHECK(far?a<-5:a>5);
  keys['W']=1;run(2);keys['X']=1;run(.2);keys['X']=0;keys['W']=0;CHECK(toasts.back().find("stop the train")!=std::string::npos);keys[' ']=1;run(6);keys[' ']=0;run(1);
  keys['X']=1;run(3);keys['X']=0;run(1);CHECK(has("to the other cab"));CHECK(far?W.in==2&&!W.frozen:k==2?W.in==63:W.in==0&&W.frozen);
  float b=go('W');printf("  from the other end %.1f m\n",b);CHECK(far?b>5:b<-5);float c=go('S');CHECK(far?c<-4:c>4);
  press();run(2);CHECK(W.in==0&&!W.frozen);run(40);cfg[14]=gs;}
 puts("83 no other cab");{W=World{};W.driver=true;press();run(2);toasts.clear();uint64_t in=W.in;keys['X']=1;run(1);keys['X']=0;CHECK(toasts.size()==1&&toasts[0].find("no other cab")!=std::string::npos&&W.in==in);press();run(30);}
 puts("78 a corner is not a circle: a crossing behind stays open");{barriers(W=World{},200);W.driver=true;W.v=60;cfg[1]=300;gperiod=.15;gate(0,-560,-5.5,true);logs.clear();press();float low=1;for(int i=0;i<25;i++){run(.1);low=std::min(low,grat[0]);}printf("  %.2f\n",low);CHECK(low>.9);for(auto&x:logs)if(x.find("gates:")!=std::string::npos)printf("  %s\n",x.c_str());press();run(60);cfg[1]=160;}gperiod=.9;gn=0;
 puts("73 the lamps hang along the sign, not along the track");{barriers(W=World{},0);W.posts=0;W.driver=true;W.v=15;gperiod=.15;gn=1;float y=W.along+228;gate(0,y,-5.5,0);put(gobj+2*0x110,0x50,V{0,1,0});logs.clear();press();float px=W.dist-5.5f,low=9,high=-9;int n=0;while(W.along-25<y-30){W.p={W.dist-3,W.along,.5f};lits.clear();run(.05);for(auto&g:lits){low=std::min(low,g.p.x-px);high=std::max(high,g.p.x-px);n++;}}printf("  %d lights from %.2f to %.2f m beside the pole\n",n,low,high);bool said=false;for(auto&l:logs)said|=l.find("as the game has it")!=std::string::npos;CHECK(n>20&&said);CHECK(std::fabs(low+.36f)<.02f&&std::fabs(high-.36f)<.02f);put(gobj+2*0x110,0x50,V{});press();run(40);}gperiod=.9;gn=0;
 puts("81 the lamps light up in turn, where they hang, and nothing around them");for(int k=0;k<3;k++){gate_model=k==2?0x542481A9CAEF9406:k?0xBDD70A07B5CBEAAF:0xF4E2F709C3C8A837;barriers(W=World{},0);W.posts=1;W.driver=true;W.v=15;gperiod=.15;float y=W.along+15+13+200;gate(0,y,-5.5,0);put(gobj+2*0x110,0x50,V{0,1,0});press();int back=0,n=0;float was=0;bool wrong=false;while(W.along-25<y-12){W.p={W.dist-3,W.along,.5f};lits.clear();run(.05);paint();wrong|=!glows.empty();float top=0,side=0;for(auto&g:lits){float x=std::fabs(g.p.x-(W.dist-5.5f)),d=std::fabs(g.p.y-y);n++;
  wrong|=std::fabs(g.p.z-3.35f)>.02f||g.reach>std::hypot(d,.36f)-.1f||std::fabs(std::hypot(x-.36f,d-.55f))>g.reach-.11f||!(g.power>0&&g.power<=20);if(g.power>top)top=g.power,side=(g.p.x-(W.dist-5.5f));}if(top>0){back+=was!=0&&(side>0)!=(was>0);was=side;}}
  printf("  %d lights, %d changes of lamp\n",n,back);if(k==2)CHECK(!n);else{CHECK(back>=2);CHECK(n>50);}CHECK(!wrong);put(gobj+2*0x110,0x50,V{});press();run(40);lits.clear();run(1);CHECK(lits.empty());}gate_model=0xF4E2F709C3C8A837;gperiod=.9;gn=0;CHECK(!canvases);
 puts("69 passengers are kept, and given back");W=World{};W.driver=W.walks=true;W.seats=20;crowd();press();run(6);CHECK(W.sits.size()>0&&W.kept.size()>=W.sits.size());press();run(12);CHECK(W.kept.empty()&&W.freed>0);
 puts("84 the stop at a station");{const int DWELL=31;auto stop_at=[&]{W=World{};W.driver=W.walks=true;W.seats=20;W.dist=7;W.along=3952;W.p={W.dist-3,3953,.5f};for(int k=0;k<3;k++)W.crowd[20+k]={W.dist-6,W.along+2.f*k,1};subs.clear();wallet=0;press();};cfg[19]=0;CHECK(cfg[DWELL]==20);
  stop_at();run(10);CHECK(W.sits.size()==3&&!said("Ready to depart")&&!said("You earned"));run(14);CHECK(said("Ready to depart. 3 on, 0 off. You earned $45"));press();run(12);CHECK(wallet==45);
  puts("  left too early: not paid, but those on board stay");stop_at();run(6);keys['W']=1;run(6);keys['W']=0;CHECK(W.sits.size()==3&&said("You left too early")&&!said("Ready to depart"));keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;press();run(15);CHECK(wallet<30);
  puts("  moving up a little is fine");stop_at();run(6);keys['W']=1;run(1);keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;CHECK(W.along>3952.3&&W.along<3962);run(20);CHECK(said("Ready to depart. 3 on")&&!said("too early"));
  puts("  further rides pay more");keys['W']=1;run(45);keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;{float km=(W.along-3952)/1000;W.crowd[30]={W.dist-3,W.along,1};subs.clear();run(9);printf("  %.1f km\n",km);for(auto&x:subs)printf("  %s\n",x.c_str());int off=3-int(W.sits.size())+1;int want=15+off*int(15*(1+.2f*km));CHECK(km>.5&&off==2&&(said(("You earned $"+std::to_string(want)).c_str())||said(("You earned $"+std::to_string(want+off)).c_str())||said(("You earned $"+std::to_string(want-off)).c_str())));}press();run(30);
  puts("  getting out during the stop: paid as far as it went");stop_at();run(8);press();run(12);CHECK(wallet==45);
  puts("  nobody there: it still takes its time");stop_at();W.crowd.clear();makes=false;run(15);CHECK(!said("Ready"));run(12);CHECK(said("Ready to depart"));makes=true;press();run(12);
  puts("  no time asked for: ready once all are on board");cfg[DWELL]=0;stop_at();run(4);CHECK(said("Ready to depart. 3 on"));press();run(12);cfg[DWELL]=20;cfg[19]=1;}
 puts("85 the metro has a horn");for(int k=0;k<2;k++){double gs=cfg[14];cfg[14]=1;W=World{};W.driver=true;if(k)W.model=0x0D9CA116D9C1B64A;horns=0;press();run(2);keys['G']=1;run(1);CHECK(k?horns==1&&blowing&&!W.whistles:!horns&&W.whistles==1);keys['G']=0;run(.5);CHECK(!blowing);keys['G']=1;run(.3);CHECK(k?horns==2&&blowing:W.whistles==2);press();run(20);keys['G']=0;CHECK(!blowing);cfg[14]=gs;}
 puts("87 the horn is silent in the pause menu");for(int k=0;k<2;k++){double gs=cfg[14];cfg[14]=1;W=World{};W.driver=true;W.model=0x0D9CA116D9C1B64A;horns=0;press();run(2);auto pause=[&](bool on){if(k)stands=on;else img[0x7446278]=on;};
  keys['G']=1;run(1);CHECK(horns==1&&blowing);pause(true);run(.2);CHECK(!blowing);run(2);CHECK(!blowing&&horns==1);pause(false);run(1);CHECK(!blowing&&horns==1);keys['G']=0;run(.2);keys['G']=1;run(.3);CHECK(blowing&&horns==2);keys['G']=0;run(.5);
  pause(true);run(.3);keys['G']=1;run(.3);CHECK(!blowing&&horns==2);keys['G']=0;pause(false);run(.3);press();run(20);CHECK(!blowing);cfg[14]=gs;}
 puts("86 rush hours");{auto got_on=[&]{int n=0;for(auto&x:subs)if(auto p=x.find(" on, ");p!=std::string::npos)n+=atoi(x.c_str()+x.find_last_of(' ',p-1)+1);return n;};
  auto ride=[&](int h){hour=h;int town=0,off=0,city=0;cfg[31]=0;for(int k=0;k<6;k++){at(1,3952);W.seats=90;press();run(9);town+=got_on();size_t had=W.sits.size();keys['W']=1;run(20);keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;makes=false;W.dist=-1544+6;W.along=-193;W.crowd.erase(10);run(5);off+=int(had-W.sits.size());makes=true;press();run(12);at(-1544,-193);W.seats=90;press();run(9);city+=got_on();press();run(12);}
   cfg[31]=20;hour=12;printf("  %d h: %d get on in the town, %d of them off at the first city stop; %d get on in the city\n",h,town,off,city);return std::vector<int>{town,off,city};};
  const auto day=ride(12),dawn=ride(8),dusk=ride(17),night=ride(2);
  CHECK(day[0]>=18&&dawn[0]>day[0]*1.5&&night[0]<day[0]);CHECK(dusk[2]>day[2]*1.2);CHECK(dawn[1]>day[1]);}
 puts("91 Florida's time and weather");{int id=fl_id;CHECK(fl_set==0&&fl_rate==5000&&fl_sky==0&&fl_asked==0&&cfg[id]==0);W=World{};int was=hour;toasts.clear();cfg[id]=1;run(5);
  time_t t=time(nullptr);setenv("TZ","America/New_York",1);tzset();printf("  hour %d, rate %d, sky %x, asked %d\n",hour,fl_rate,fl_sky,fl_asked);CHECK(fl_set>0&&hour==localtime(&t)->tm_hour&&fl_rate==60000&&fl_sky&&fl_asked==1&&toasts.size()==1);for(auto&x:toasts)puts(x.c_str());
  W.driver=true;press();run(3);CHECK(W.in==2);press();run(12);cfg[id]=0;run(1);CHECK(fl_rate==5000&&fl_sky==0);hour=was;}
 puts("88 out of service");{const int DWELL=31;makes=false;const auto o=[&]{svc.callback(svc.user,1);run(.05);};const auto halt=[&]{keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;};
  const auto board=[&]{W=World{};W.driver=W.walks=true;W.seats=90;W.dist=7;W.along=3952;W.p={W.dist-3,3953,.5f};for(int k=0;k<9;k++)W.crowd[20+k]={W.dist-6,W.along-8+2.f*k,1};subs.clear();wallet=0;press();run(26);};
  const auto to=[&](float x,float y){W.dist=x;W.along=y;for(auto&c:W.crowd)if(!W.sits.count(c.first)&&!W.held.count(c.first))c.second={x+500,y+500,0};};
  cfg[19]=0;puts("  chosen under way: everyone off at the next station, nobody on");board();CHECK(W.sits.size()==9&&said("9 on"));keys['W']=1;run(20);o();CHECK(said("Everyone gets off at the next station"));halt();
  puts("  not where there is no station");run(5);CHECK(W.sits.size()==9);keys['W']=1;run(16);halt();to(-1544+6,-193);W.crowd[30]={W.dist-6,W.along,1};W.crowd[31]={W.dist-6,W.along+3,1};subs.clear();run(8);
  CHECK(W.sits.empty()&&W.held.empty()&&W.entering.empty());CHECK(said("out of service. Everyone is getting off")&&!said("Ready to depart"));{std::set<std::pair<int,int>> spots;int far=0;for(int k=0;k<9;k++){V p=W.crowd[20+k];spots.insert({int(std::lround(p.x*4)),int(std::lround(p.y*4))});far+=std::fabs(p.x-W.dist)<2.5||std::fabs(p.x-W.dist)>8;}CHECK(spots.size()==9&&!far);}
  run(16);CHECK(said("Ready to depart. 0 on, 9 off.")&&said("Now take the empty train to the depot"));for(auto&x:subs)printf("  %s\n",x.c_str());
  puts("  the next stations are passed: no stop, nobody on");keys['W']=1;run(20);halt();to(-540,-4);W.crowd[30]={W.dist-6,W.along,1};subs.clear();run(30);CHECK(W.sits.empty()&&W.entering.empty()&&subs.empty());
  puts("  at the depot");keys['W']=1;run(16);halt();to(-2200,700);run(3);CHECK(said("You are at the depot"));press();run(14);CHECK(wallet>100);
  puts("  the next drive is in service again");W.p={W.dist-3,W.along+1,.5f};to(7,3952);W.p={W.dist-3,3953,.5f};W.crowd[30]={W.dist-6,W.along,1};subs.clear();press();run(26);CHECK(W.sits.size()==1&&said("Ready to depart. 1 on"));press();run(14);
  puts("  chosen while they are getting on: that is the stop");W=World{};W.driver=true;W.seats=20;W.dist=7;W.along=3952;W.p={4,3953,.5f};for(int k=0;k<4;k++)W.crowd[20+k]={W.dist-6,W.along+2.f*k,1};subs.clear();press();run(3);CHECK(W.entering.size()==4);o();run(2);CHECK(W.entering.empty()&&W.sits.empty()&&W.held.empty());run(24);CHECK(said("Now take the empty train"));
  puts("  and back in service");o();CHECK(said("Back in service"));press();run(14);
  puts("  chosen when it may leave: the doors open again, without a second bonus");board();CHECK(said("Ready to depart"));subs.clear();o();run(3);CHECK(W.sits.empty()&&W.held.empty());run(6);CHECK(said("Ready to depart. 0 on, 9 off")&&!said("marker"));keys['W']=1;run(20);halt();o();press();run(14);
  puts("  nobody on board: straight to the depot");W=World{};W.driver=W.walks=true;W.seats=20;W.dist=7;W.along=20000;W.p={4,20001,.5f};subs.clear();press();run(3);o();CHECK(said("Nobody is on board"));W.crowd.clear();to(-6602+6,3591);W.crowd[30]={W.dist-6,W.along,1};run(28);CHECK(W.sits.empty()&&W.entering.empty());
  puts("  undone at the platform: people get on");o();run(28);CHECK(W.sits.size()==1);press();run(14);
  puts("  seats full, others stand: all of them get off");W=World{};W.driver=W.walks=true;W.seats=3;W.dist=7;W.along=3952;W.p={4,3953,.5f};for(int k=0;k<15;k++)W.crowd[20+k]={W.dist-6,W.along-10+1.4f*k,1};subs.clear();press();run(30);CHECK(W.held.size()>=5&&W.sits.size()+W.held.size()==15);printf("  %zu sit, %zu stand\n",W.sits.size(),W.held.size());o();run(3);CHECK(W.sits.empty()&&W.held.empty());o();press();run(14);cfg[19]=1;makes=true;}
 puts("46 fast train, traffic far ahead");{int hits=0,off=0;for(int on:{0,1})for(float side:{-60.f,60.f})for(float t:{3.f,4.f,5.f}){cfg[16]=on;W=World{};W.driver=true;W.v=40;press();run(3);V q=pos(2);float d=W.v*t;W.road[40]={{q.x+side,q.y-8+d,0},{side>0?-60/t:60/t,0,0},60/t};float g=drive_by(9,40);(on?hits:off)+=g<.5;press();run(30);}printf("  %d hit, %d without\n",hits,off);CHECK(hits<off);cfg[16]=1;}
 auto within=[&]{for(auto&c:W.crowd)if(W.held.count(c.first)){V q=pos(2),z=pos(3);float g=std::min(std::fabs(c.second.y-q.y),std::fabs(c.second.y-z.y));if(std::fabs(c.second.x-W.dist)>1.2||g>12){printf("  %d at %.1f %.1f\n",(int)c.first,c.second.x-W.dist,g);return false;}}return true;};
 puts("49 people further away, and off with nobody waiting");W=World{};W.driver=W.walks=true;W.seats=20;for(int k=0;k<9;k++)W.crowd[20+k]={W.dist-11,W.along-4+k,1};press();run(4);CHECK(W.sits.size()==9);keys['W']=1;run(20);keys['W']=0;keys[0x20]=1;while(W.v>0)run(.05);keys[0x20]=0;W.crowd[30]={W.dist-20,W.along,1};run(3);CHECK(W.sits.size()==4&&!W.sits.count(30));press();run(15);
 puts("48 leaving while they walk to the door");W=World{};W.driver=true;W.seats=20;crowd();press();run(3);CHECK(W.entering.size()==4);keys['W']=1;run(3);keys['W']=0;CHECK(W.entering.empty()&&W.sits.empty()&&W.held.empty());CHECK(std::fabs(W.crowd[10].x-W.dist)>=2.9);press();run(15);
 puts("51 only the first seats are outside");W=World{};W.driver=W.walks=true;W.seats=20;W.seatx=1.91f;W.badseats=2;crowd();press();run(3);keys['W']=1;run(12);keys['W']=0;printf("  sits %zu held %zu entering %zu crowd %zu\n",W.sits.size(),W.held.size(),W.entering.size(),W.crowd.size());CHECK(W.sits.size()==4&&W.held.empty());for(auto&k:W.sits)CHECK(W.seatof[k.first]>=2);press();run(25);
 puts("47 the seats are outside the carriage: they stand inside");W=World{};W.driver=W.walks=true;W.seats=20;W.seatx=2.4f;crowd();press();run(11);CHECK(W.sits.empty()&&W.held.size()==4);CHECK(within());keys['W']=1;run(15);keys['W']=0;CHECK(W.v>15&&within());press();run(30);CHECK(W.held.empty()&&within());
 puts("52 every seat is outside: standing on the floor, not under it");W=World{};W.driver=W.walks=true;W.seats=3;W.seatx=1.91f;crowd();press();run(9);keys['W']=1;run(15);keys['W']=0;CHECK(W.sits.empty()&&W.held.size()==4&&within());for(auto&c:W.crowd)if(W.held.count(c.first))CHECK(std::fabs(c.second.z-2.35)<.05);press();run(30);CHECK(W.held.empty());
 for(auto&s:logs)printf("  log: %s\n",s.c_str()); printf("%d failed\n",bad);return bad!=0;}
