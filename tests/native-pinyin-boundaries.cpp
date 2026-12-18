#include "../PinyinEngine.h"
#include <cstdio>
#include <algorithm>
#include <chrono>
int main(){py::Engine e;const char* raw[]={"nihao'xian","xi'an","ni'hao","nihao","zhongguo","wo'aini","nihao''xian","'nihao'"};const char* expected[]={"ni hao xi an","xi an","ni hao","ni hao","zhong guo","wo ai ni","ni hao xi an","ni hao"};auto start=std::chrono::steady_clock::now();for(int repeat=0;repeat<20;repeat++)for(int i=0;i<8;i++){auto c=e.Correct(raw[i]);auto it=std::find_if(c.begin(),c.end(),[&](const py::NCand& x){return x.pinyin==expected[i];});if(it==c.end()){printf("FAIL %s -> %s\n",raw[i],expected[i]);return 1;}if(i==1&&c[0].pinyin!="xi an"){puts("FAIL explicit boundary merged");return 1;}}printf("PASS 160 parsing checks; elapsed %.2f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());}
