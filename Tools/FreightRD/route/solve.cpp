// Native evaluator remains the only cargo and precedence authority.
#include "../../../Source/StarProject/Logistics/ActiveJobPlanning.h"
#include <random>
#include <iostream>
#include <chrono>
#include <iomanip>
#include <functional>
using namespace ActiveJobs;
using namespace std;
using Seq=vector<PlanAction>;
using Clock=chrono::steady_clock;
int main(){
 PlanInput base; unsigned seed; int budget,m,count; double kmWeight,timeWeight;
 if(!(cin>>seed>>budget>>kmWeight>>timeWeight>>base.startNode>>base.now>>base.maxKg>>base.maxM3>>m))return 2;
 map<pair<string,string>,RouteEstimate> edges;
 for(int i=0;i<m;i++){
  string u,v;RouteEstimate r;r.status=RouteStatus::Reachable;
  cin>>u>>v>>r.distanceKm>>r.travelSeconds>>r.handlingSeconds>>r.costCents;
  edges[{u,v}]=r;
 }
 auto lookup=[&](string_view u,string_view v){
  auto p=edges.find({string(u),string(v)});
  return p==edges.end()?RouteEstimate{}:p->second;
 };
 cin>>count;vector<Seq> groups;
 for(int i=0;i<count;i++){
  CargoSpec c;double early,deadline,pick,drop;
  cin>>c.jobId>>c.pickupNode>>c.deliveryNode>>c.waitingUnits>>c.aboardUnits>>c.unitKg>>c.unitM3
     >>c.dedicated>>c.returning>>early>>deadline>>pick>>drop;
  if(!cin)return 3;
  base.cargos.push_back(c);Seq seq;
  if(c.waitingUnits)seq.push_back({c.jobId,c.pickupNode,c.pickupNode+"/PICKUP/01",ActionType::Pickup,c.waitingUnits,0,0,pick});
  bool ret=c.returning;string dest=ret?c.pickupNode:c.deliveryNode;
  seq.push_back({c.jobId,dest,dest+(ret?"/PICKUP/01":"/DELIVERY/01"),ret?ActionType::Return:ActionType::Deliver,
    c.waitingUnits+c.aboardUnits,early,deadline,ret?pick:drop});
  groups.push_back(seq);
 }
 cout<<setprecision(15);
 mt19937 rng(seed);
 auto eval=[&](const Seq& a){auto p=base;p.actions=a;return EvaluatePlan(p,lookup);};
 auto value=[&](const PlanResult& r){return r.costCents+kmWeight*r.emptyDistanceKm+timeWeight*(r.completionTime-base.now);};
 auto report=[&](string name,const Seq& a,Clock::time_point t){
   auto r=eval(a);
   cout<<name<<" "<<chrono::duration<double,milli>(Clock::now()-t).count()<<" ";
   if(!r.feasible||!r.complete){
    cout<<(r.issues.empty()?"Incomplete":r.issues.front().code)<<"\n";return;
   }
   cout<<"OK "<<value(r)<<" "<<r.costCents<<" "<<r.distanceKm<<" "<<r.emptyDistanceKm<<" "<<r.completionTime-base.now;
   for(auto& s:r.stops){
    auto& x=s.action;
    cout<<" "<<x.jobId<<" "<<x.node<<" "<<x.point<<" "<<(x.type==ActionType::Pickup?"pickup":x.type==ActionType::Deliver?"deliver":"return")
        <<" "<<x.units<<" "<<s.arrival<<" "<<s.departure<<" "<<s.kgAfter<<" "<<s.m3After<<" "<<s.kgBefore<<" "<<s.m3Before<<" "<<s.route.distanceKm<<" "<<s.slack;
   }cout<<"\n";
 };
 auto t=Clock::now();
 auto greedy=GreedyPlan(base,groups,lookup,Strategy::DeadlinePriority,max(count,budget));
 report("Greedy",greedy.plan.actions,t);
 t=Clock::now();
 auto insert=GreedyPlan(base,groups,lookup,Strategy::MinimumCost,max(count,budget));
 report("Insertion",insert.plan.actions,t);
 Seq best=insert.found?insert.plan.actions:greedy.plan.actions;
 if(greedy.found&&(!insert.found||value(greedy.result)<value(insert.result)))best=greedy.plan.actions;
 if(!insert.found&&!greedy.found){best.clear();for(auto& g:groups)best.insert(best.end(),g.begin(),g.end());}
 auto score=[&](const Seq& a){auto r=eval(a);return r.feasible&&r.complete?value(r):1e100;};
 const Seq initial=best;t=Clock::now();double optimum=score(best);
 // Complete-action relocation, accepting only strict improvements.
 for(int k=0;k<budget;k++){
   auto a=best;auto i=rng()%a.size(),j=rng()%a.size();auto x=a[i];
   a.erase(a.begin()+i);a.insert(a.begin()+j,x);
   auto v=score(a);if(v<optimum){best=a;optimum=v;}
 }
 report("Local",best,t);
 t=Clock::now();
 // Adaptive random or related-origin removal, cost or time repair.
 double weights[]={1,1,1,1};int left=budget;
 while(left>0){
   int op=discrete_distribution<int>(weights,weights+4)(rng);
   vector<Seq> subset=groups;shuffle(subset.begin(),subset.end(),rng);
   if(op%2){auto hub=subset[0][0].node;stable_partition(subset.begin(),subset.end(),[&](auto& g){return g[0].node==hub;});}
   subset.resize(min(count,1+(int)(rng()%3)));
   auto p=base;p.actions=best;
   for(auto& g:subset)p.actions.erase(remove_if(p.actions.begin(),p.actions.end(),[&](auto& x){return x.jobId==g[0].jobId;}),p.actions.end());
   auto r=GreedyPlan(p,subset,lookup,op<2?Strategy::MinimumCost:Strategy::MinimumTime,min(64,left));
   left-=max(1,(int)r.evaluated);
   bool improved=r.found&&value(r.result)<optimum;
   weights[op]=.8*weights[op]+.2*(improved?5.:.5);
   if(improved){best=r.plan.actions;optimum=value(r.result);}
 }
 report("ALNS",best,t);
 t=Clock::now();
 // Commit one action, re-evaluate a bounded suffix window each decision.
 auto rolling=initial;optimum=score(rolling);
 for(size_t start=0;start<rolling.size();start++){
   for(size_t j=start+1;j<min(rolling.size(),start+6);j++){
    auto a=rolling;rotate(a.begin()+start,a.begin()+j,a.begin()+j+1);
    auto s=score(a);if(s<optimum){rolling=a;optimum=s;}
   }
 }
 report("Rolling",rolling,t);
 if(count<=4){
  t=Clock::now();Seq solution,prefix;optimum=1e100;vector<size_t> used(count);
  function<void()> search=[&](){
    if(prefix.size()==best.size()){
     auto s=score(prefix);if(s<optimum){optimum=s;solution=prefix;}return;
    }
    for(int k=0;k<count;k++)if(used[k]<groups[k].size()){
      prefix.push_back(groups[k][used[k]++]);if(eval(prefix).feasible)search();
      used[k]--;prefix.pop_back();
    }
  };search();report("Exact",solution.empty()?initial:solution,t);
 }
}
