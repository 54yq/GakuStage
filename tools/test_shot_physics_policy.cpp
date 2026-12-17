#include "../src/StageShotPhysicsPolicy.hpp"
#include <cassert>
int main(){
  GakuStage::ShotPhysicsLease lease;
  GakuStage::ShotPhysicsSample a{{.79f,.155f},3};
  std::array<float,2> values{1.f,1.f};
  assert(lease.Plan(values,a)&&values==a.values&&lease.owned==3);
  assert(!lease.Plan(values,a));
  GakuStage::ShotPhysicsSample b{{.5f,0.f},1};
  assert(lease.Plan(values,b)&&values[0]==.5f&&values[1]==1.f&&lease.owned==1);
  values[0]=.9f;
  assert(!lease.Plan(values,{})&&values[0]==.9f&&!lease.owned);
  assert(lease.Plan(values,a)&&lease.Plan(values,{})&&values[0]==.9f&&values[1]==1.f);
}
