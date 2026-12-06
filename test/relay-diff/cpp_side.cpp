#include "../../relay/routing.h"
#include <fstream>
#include <iostream>
using namespace timox::relay;
static json cab(const std::vector<Cable>& cs){ json a=json::array(); for(auto&c:cs) a.push_back({{"leg",c.leg},{"capture",c.capture},{"source",c.source},{"destination",c.destination},{"stable",c.stable}}); return a;}
static json opt(const std::optional<json>& o){ return o?*o:json(); }
static json withRoutes(json s,const std::vector<Cable>& cs){ for(auto&c:cs){s["configuredRoutes"].push_back(c.stable);s["routes"].push_back(c.stable);} return s;}
int main(){
  json state=json::parse(std::ifstream("state.json"));
  const std::string P="com.timoxvasio.scfx.vst.abc.";
  const json* bridge=findClient(state,200,"scfx-relay.exe"); const json* peer=findClient(state,400,"scsynth.exe");
  auto ports=routerPorts(state,100,200,reportedApps(state),"abc");
  auto key=[&](std::string leg,std::string label){for(auto&p:ports) if(p.leg==leg&&p.label==label) return p.key; return std::string("?");};
  auto rx=key("receive","RME - 1/2 Mic"), tx=key("send","RME - 1/2 Main"), app=key("receive","Windows - Lecteur (PID 555)");
  json out;
  out["ports"]=json::array(); for(auto&p:ports) out["ports"].push_back({{"leg",p.leg},{"label",p.label},{"key",p.key},{"stable",p.stable},{"live",p.live},{"capture",p.capture}});
  auto router=routerCables(ports,{rx,tx},*bridge,P), routerApp=routerCables(ports,{app,"-"},*bridge,P);
  out["router_full"]=cab(router); out["router_app"]=cab(routerApp);
  out["chain_nopeer"]=cab(chainCables(ports,{rx,tx},*bridge,nullptr,P));
  out["chain_nopeer_half"]=cab(chainCables(ports,{rx,"-"},*bridge,nullptr,P));
  out["chain_peer"]=cab(chainCables(ports,{rx,tx},*bridge,peer,P));
  out["chain_peer_noin"]=cab(chainCables(ports,{"-",tx},*bridge,peer,P));
  out["chain_peer_noout"]=cab(chainCables(ports,{rx,"-"},*bridge,peer,P));
  out["chain_peer_none"]=cab(chainCables(ports,{"-","-"},*bridge,peer,P));
  out["chain_peer_app"]=cab(chainCables(ports,{app,tx},*bridge,peer,P));
  auto insert=insertCables(*bridge,*peer,P); out["insert"]=cab(insert);
  out["change_add"]=opt(change(state,insert,false));
  auto s2=withRoutes(state,insert);
  out["change_noop"]=opt(change(s2,insert,false)); out["change_remove"]=opt(change(s2,insert,true));
  auto s3=withRoutes(state,router);
  out["switch_a"]=opt(switchRoutes(s3,router,routerApp));
  out["switch_b"]=opt(switchRoutes(state,{},routerApp));
  out["switch_c"]=opt(switchRoutes(s3,router,{}));
  out["switch_same"]=opt(switchRoutes(s3,router,router));
  auto s4=withRoutes(state,routerApp); s4["configuredWasapiBridges"].push_back(routerApp[0].capture);
  out["switch_leave_capture"]=opt(switchRoutes(s4,routerApp,router));
  s3["routes"][2]["mute"]=true; auto f=routingFlags(s3,router,48000); out["flags_muted"]={f[0],f[1]};
  std::ofstream("cpp.json")<<out.dump(2);
}
