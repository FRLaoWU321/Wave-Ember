#include "../Source/CurveTools.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

static void check(bool ok,const char* what) { if(!ok) { std::cerr<<what<<'\n'; std::exit(1); } }
static bool near(float a,float b) { return std::abs(a-b)<1.0e-6f; }
int main()
{
 using namespace CurveTools;
 Points p{}; p[0]=0.1f; p[1]=0.4f; p[2]=0.7f; p[3]=0.9f; p[4]=0.31f;
 const auto m=apply(Action::mirror,p,4,0.6f,1);
 check(near(m[0],0.9f) && near(m[1],0.7f) && near(m[3],0.1f) && near(m[4],0.31f),"mirror or inactive points");
 const auto soft=apply(Action::soften,p,4,0.6f,1);
 check(near(soft[0],0.35f) && near(soft[2],0.65f),"soften around actual neutral");
 const auto hard=apply(Action::exaggerate,p,4,0.6f,1);
 check(near(hard[0],0) && near(hard[2],0.75f) && near(hard[3],1),"exaggerate and clamp");
 Points r{}; r[0]=0; r[1]=1; r[2]=0.5f; r[3]=1;
 const auto human=apply(Action::humanize,p,4,0.6f,1,r);
 check(near(human[0],0.05f) && near(human[1],0.45f) && near(human[2],0.7f),"bounded humanize");
 const auto line=apply(Action::connectEnds,p,4,0.6f,1);
 check(near(line[0],p[0]) && near(line[1],0.1f+0.8f/3) && near(line[3],p[3]),"connect endpoints");
 const auto flat=apply(Action::flattenSelected,p,4,0.6f,2);
 check(near(flat[0],0.7f) && near(flat[3],0.7f) && near(flat[4],0.31f),"flatten selected point");
 check(near(apply(Action::flattenSelected,p,4,0.6f,99)[0],0.9f),"selected point clamped");
 std::cout<<"Curve tools tests passed\n";
}
