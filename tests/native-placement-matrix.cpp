// Pure physical-coordinate placement checks. No HWND, installed host or desktop I/O.
#include <windows.h>
#include <cstdio>
#include <cmath>
#include <fstream>
#include <string>
#include <algorithm>
#include "../candidate-placement.h"
struct Monitor { const char* name; RECT work; };
static int Px(int css,float scale){return (int)std::ceil(css*scale);}
int main(){
 const Monitor monitors[]={
  {"primary",{0,0,1920,1040}}, {"left",{-1920,0,0,1040}},
  {"right-offset",{1920,120,4480,1520}}, {"above",{-500,-1440,2060,0}},
  {"small-negative",{-1366,-768,0,-40}}
 };
 std::ofstream rows("artifacts/input-compat-20261021/placement/matrix.tsv");
 rows<<"monitor\tscale\tpaddingCss\tcontentWidthCss\tcontentHeightCss\txCase\tyCase\thostFits\tbodyFits\tseparationPossible\tinside\tseparated\tx\ty\tbodyTop\tbodyBottom\tcaretTop\tcaretBottom\n";
 int cases=0,normalCases=0,stressCases=0,insideFailures=0,overlapFailures=0,normalFailures=0,stressFailures=0,impossible=0;
 for(const auto& monitor:monitors)for(float scale:{1.f,1.25f,1.5f,1.75f,2.f,2.5f})
 for(int padding:{0,24,37,96,120})for(int contentW:{180,344,600,960})for(int contentH:{34,72,140})
 for(int xCase=0;xCase<4;++xCase)for(int yCase=0;yCase<5;++yCase){
  const RECT work=monitor.work;const int ww=work.right-work.left,wh=work.bottom-work.top;
  const int width=Px(contentW+padding*2,scale),height=Px(contentH+padding*2,scale),pad=Px(padding,scale),gap=Px(4,scale);
  const int bodyW=width-pad*2,bodyH=height-pad*2;
  const bool hostFits=width<=ww&&height<=wh,bodyFits=bodyW<=ww&&bodyH<=wh;
  if(!bodyFits)continue; // An intrinsically wider/taller body belongs to DOM wrapping.
  const int line=Px(18,scale);
  const int x=xCase==0?work.left:(xCase==1?work.left+1:(xCase==2?work.left+ww/2:work.right-1));
  const int top=yCase==0?work.top:(yCase==1?work.top+1:(yCase==2?work.top+wh/2-line/2:(yCase==3?work.bottom-line-1:work.bottom-line)));
  const RECT caret={x,top,x,top+line};const POINT p=PlaceCandidateWindow(caret,work,width,height,padding,padding,scale);
  const RECT visible={p.x+pad,p.y+pad,p.x+width-pad,p.y+height-pad};
  const bool inside=visible.left>=work.left&&visible.right<=work.right&&visible.top>=work.top&&visible.bottom<=work.bottom;
  const bool possible=caret.bottom+gap+bodyH<=work.bottom||caret.top-gap-bodyH>=work.top;
  const bool separated=visible.bottom<=caret.top-gap||visible.top>=caret.bottom+gap;
  const bool bad=!inside||(possible&&!separated);
  ++cases;if(hostFits)++normalCases;else ++stressCases;if(!possible)++impossible;
  if(!inside)++insideFailures;if(possible&&!separated)++overlapFailures;
  if(bad){if(hostFits)++normalFailures;else ++stressFailures;
   if(normalFailures+stressFailures<=12)printf("FAIL %s %.2f pad%d content%dx%d caret(%ld,%ld..%ld) visible(%ld,%ld..%ld) hostFits%d inside%d separated%d\n",monitor.name,scale,padding,contentW,contentH,caret.left,caret.top,caret.bottom,visible.left,visible.top,visible.bottom,hostFits,inside,separated);
  }
  rows<<monitor.name<<'\t'<<scale<<'\t'<<padding<<'\t'<<contentW<<'\t'<<contentH<<'\t'<<xCase<<'\t'<<yCase<<'\t'<<hostFits<<'\t'<<bodyFits<<'\t'<<possible<<'\t'<<inside<<'\t'<<separated<<'\t'<<p.x<<'\t'<<p.y<<'\t'<<visible.top<<'\t'<<visible.bottom<<'\t'<<caret.top<<'\t'<<caret.bottom<<'\n';
 }
 // Small compact candidate, large approved shadow allowance, 250% left display.
 const RECT compactWork={-1366,-768,0,-40},compactCaret={-866,-453,-866,-408};
 const POINT p=PlaceCandidateWindow(compactCaret,compactWork,1050,685,120,120,2.5f);
 const int bodyTop=p.y+300,bodyBottom=p.y+685-300;
 const bool knownSeparated=bodyBottom<=compactCaret.top-10||bodyTop>=compactCaret.bottom+10;
 printf("compact shadow counterexample: %s hostY=%ld visibleY=%d..%d caret=%ld..%ld; below %ld..%ld fits\n",knownSeparated?"PASS":"FAIL",p.y,bodyTop,bodyBottom,compactCaret.top,compactCaret.bottom,compactCaret.bottom+10,compactCaret.bottom+10+85);
 int asymmetricCases=0,asymmetricFailures=0;
 // A preset with 120px leading allowance can open a menu whose union starts
 // before that allowance and ends only 24px from the actual host right/bottom.
 for(const auto& monitor:monitors)for(float scale:{1.f,1.25f,1.5f,1.75f,2.f,2.5f})
 for(int xEdge:{0,1,2})for(int yEdge:{0,1,2}){
  const RECT work=monitor.work;const int width=Px(570,scale),height=Px(240,scale);
  const RECT bounds={Px(24,scale),Px(50,scale),Px(546,scale),Px(216,scale)};
  if(bounds.right-bounds.left>work.right-work.left||bounds.bottom-bounds.top>work.bottom-work.top)continue;
  const int line=Px(18,scale),gap=Px(4,scale);
  const int x=xEdge==0?work.left:(xEdge==1?(work.left+work.right)/2:work.right-1);
  const int top=yEdge==0?work.top:(yEdge==1?(work.top+work.bottom-line)/2:work.bottom-line);
  const RECT caret={x,top,x,top+line};
  const POINT pos=PlaceCandidateWindow(caret,work,width,height,120,120,scale,&bounds);
  const RECT visible={pos.x+bounds.left,pos.y+bounds.top,pos.x+bounds.right,pos.y+bounds.bottom};
  const bool inside=visible.left>=work.left&&visible.top>=work.top&&visible.right<=work.right&&visible.bottom<=work.bottom;
  const bool possible=caret.bottom+gap+bounds.bottom-bounds.top<=work.bottom||caret.top-gap-bounds.bottom+bounds.top>=work.top;
  const bool separated=visible.bottom<=caret.top-gap||visible.top>=caret.bottom+gap;
  ++asymmetricCases;if(!inside||(possible&&!separated))++asymmetricFailures;
 }
 printf("explicit asymmetric menu bounds: %d/%d passed\n",asymmetricCases-asymmetricFailures,asymmetricCases);
 printf("matrix %d cases; normal %d (%d failed), oversized host %d (%d failed); insideFailures %d, avoidableOverlaps %d, no-side-fit %d\n",cases,normalCases,normalFailures,stressCases,stressFailures,insideFailures,overlapFailures,impossible);
 std::ofstream summary("artifacts/input-compat-20261021/placement/summary.json");
 summary<<"{\"cases\":"<<cases<<",\"normalCases\":"<<normalCases<<",\"normalFailures\":"<<normalFailures<<",\"oversizedHostCases\":"<<stressCases<<",\"oversizedHostFailures\":"<<stressFailures<<",\"insideFailures\":"<<insideFailures<<",\"avoidableOverlaps\":"<<overlapFailures<<",\"noSideFit\":"<<impossible<<",\"compactShadowSeparated\":"<<(knownSeparated?"true":"false")<<",\"asymmetricCases\":"<<asymmetricCases<<",\"asymmetricFailures\":"<<asymmetricFailures<<",\"nativeHostContacted\":false}\n";
 return normalFailures||stressFailures||!knownSeparated||asymmetricFailures?1:0;
}
