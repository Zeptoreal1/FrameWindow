#pragma once
#include "../../core/mend.hpp"
#include <fstream>
#include <sstream>
#include <map>
using namespace sim;
inline analysis::Level readLv(char const* file, std::vector<Event>& in, std::map<uint32_t,int>& gd, float& end) {
    std::ifstream f(file); std::string l; analysis::Level L; World& w=L.world; w.ground=90;
    std::map<std::string, Kind> K{{"Solid", Kind::Solid}, {"Hazard", Kind::Hazard}, {"Slope", Kind::Slope}, {"Orb", Kind::Orb}, {"Pad", Kind::Pad}, {"ModePortal", Kind::ModePortal}, {"Gravity", Kind::Gravity}, {"Size", Kind::Size}, {"Speed", Kind::Speed}, {"Dual", Kind::Dual}, {"Teleport", Kind::Teleport}};
    while (std::getline(f,l)) { std::istringstream i(l); char t; i>>t;
        if (t=='S'){int m,sp,mini,dual,flip;i>>m>>sp>>mini>>dual>>flip;static const int8_t map[]={1,0,2,3,4};auto&p=L.start.p[0];p.x=0;p.y=105;p.floorY=90;p.mode=Mode(m);p.speed=map[sp];p.mini=mini;p.flip=flip;p.ground=p.standing=true;}
        if (t=='O'){Obj o;int sub,id;std::string k,g;i>>o.id>>k>>sub>>o.flags>>o.x>>o.y>>o.hw>>o.hh>>o.angle>>o.radius>>o.arg>>id>>g;o.kind=K.at(k);o.sub=uint8_t(sub);gd[o.id]=id;w.objs.push_back(o);}
        if (t=='E')i>>end; if(t=='I'){int a,d;i>>a>>d;in.push_back({a,bool(d)});} }
    w.build(); return L; }
