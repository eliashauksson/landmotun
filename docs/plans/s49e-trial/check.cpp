#include <cstdio>
#include <cmath>
#include "core/flight.hpp"
using namespace lm;
const TrueGround none=[](WorldPoint){return std::optional<double>{};};
int main(){
 const double d=radians_per_degree;
 Flight f=start_flight({0,0,3000},0); fly(f,{},60,none);
 printf("60 s no key: v %.1f dz %.2f motor %.2f alpha %.2f deg\n",f.speed_m_s,f.at.z-3000,f.motor,f.alpha_rad/d);
 f=start_flight({0,0,3000},0); f.motor=1; fly(f,{},120,none); printf("full: %.1f m/s = %.0f km/h, 51.2 km at start speed %.0f s\n",f.speed_m_s,3.6*f.speed_m_s,51200/cruise_speed_m_s);
 f=start_flight({0,0,3000},0); double top=0,slow=1e9,g=0,t=0; bool over=false; for(;t<120;t+=1/60.){fly(f,{.up=true,.more=t<2},1/60.,none);top=std::fmax(top,f.at.z-3000);slow=std::fmin(slow,f.speed_m_s);g=std::fmax(g,load_g(f)); if(f.way.y<-.5)over=true; if(over&&f.way.y>.9&&f.way.z>=0)break;}
 printf("loop %.1f s, %.0f m high, slowest %.0f, %.1f g\n",t,top,slow,g);
 f=start_flight({0,0,3000},0); t=0; double turned=0,last=0; for(;t<10;t+=1/60.){fly(f,{.right=true},1/60.,none);turned+=std::remainder(bank_rad(f)-last,2*M_PI);last=bank_rad(f);if(turned>2*M_PI)break;} printf("roll %.2f s, dz %.0f\n",t,f.at.z-3000);
 f=start_flight({0,0,3000},0); t=0; while(bank_rad(f)<60*d){fly(f,{.right=true},1/60.,none);t+=1/60.;} double h=heading_rad(f); fly(f,{},5,none); printf("60 deg bank, no key: %.1f deg/s, climb %.1f; ",std::remainder(heading_rad(f)-h,2*M_PI)/d/5,climb_rad(f)/d);
 while(bank_rad(f)<78*d)fly(f,{.right=true},1/60.,none); vec3 w=f.way; fly(f,{.up=true},4,none); printf("then pulling: %.1f deg/s\n",std::acos(dot(w,f.way))/d/4);
 for(double v:{40.,60.,70.,80.,100.}){f=start_flight({0,0,3000},0);f.speed_m_s=v;f.motor=1;fly(f,{},3,none);printf("from %.0f m/s 3 s: dz %.0f v %.0f; ",v,f.at.z-3000,f.speed_m_s);}puts("");
}
