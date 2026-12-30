# SPDX-License-Identifier: GPL-2.0-or-later
"""Run actual Android Options methods vs compiled Windows tuning expressions."""
from pathlib import Path
import os
import random
import sys
import subprocess
import tempfile

project = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(project/'tools'))
from definitions import definitions

JAVA = """
import java.util.*;
class Reference {
    Map<String,Integer> values=new HashMap<>();
    Reference prefs=this;
    boolean getBoolean(String k,boolean fallback){return values.getOrDefault(k,fallback?1:0)!=0;}
    int getInt(String k,int fallback){return values.getOrDefault(k,fallback);}
    METHODS
    public static void main(String[] keys){
        Reference test = new Reference();
        Scanner scan = new Scanner(System.in);
        while(scan.hasNextLine()){
            test.values.clear();
            String[] row = scan.nextLine().split(" ");
            // Desktop defaults opt into roll dash. Explicit profiles still use Android values.
            if(row.length==1)test.values.put("dash",1);
            if(row.length>1)for(int i=0;i<keys.length;i++)test.values.put(keys[i],Integer.valueOf(row[i]));
            System.out.print(test.flags());
            for(int n:test.tuning())System.out.print(" "+n);
            for(int n:test.picture())System.out.print(" "+n);
            for(String k:keys)System.out.print(test.on(k)?" 1":" 0");
            System.out.println();
        }
    }
}
"""

CPP = """
#include <iostream>
#include <string>
#include <sstream>
namespace desktop {
struct Row{const wchar_t* k;const wchar_t* label;int base,low,high,step,tab,page;bool local;};
constexpr bool moon=IS_MM;
#include "rows.inc"
}
int main(){
    using namespace desktop;
    int prefs[OptionCount];
    std::string line;
    while(std::getline(std::cin,line)){
        std::istringstream input(line);
        for(int i=0;i<OptionCount;i++)prefs[i]=rows[i].base;
        for(int i:{KEYS})if(!line.empty())input>>prefs[i];
        TUNING
        std::cout<<flags;
        for(int n:v)std::cout<<" "<<n;
        for(int i:{k_glowStrength,k_glowThreshold,k_glowRadius,k_glowLevel,
                 k_aoStrength,k_shadowStrength,k_fxaaStrength,k_wind,k_mistDensity,
                 k_mistDistance50,k_mistHeight,k_mistCoverage})
            std::cout<<" "<<prefs[i]*(i==k_mistDistance50?fogStep:1);
        for(int i:{KEYS})std::cout<<" "<<(prefs[i]!=0);
        std::cout<<std::endl;
    }
}
"""

def check(path, g, work):
    rows,_,_=definitions(path)
    keys=list(rows)
    base=[v[3] for v in rows.values()]
    scenarios={'default':[],'stored':base}
    for i,k in enumerate(keys):
        for n in sorted(set(rows[k][1:3])):
            case=base.copy()
            case[i]=n
            scenarios[k+'='+str(n)]=case
    # Include interactions such as extended draw distance with custom actor
    # range and direct gyro with per-axis inversion. Replay a failure by ID.
    for bound in (1,2):
        scenarios[f'all-{bound}']=[rows[k][bound] for k in keys]
    rng=random.Random(0x53415249)
    for n in range(256):
        scenarios[f'mixed-{n}']=[rng.randint(*rows[k][1:3]) for k in keys]
    data=''.join(' '.join(map(str,v))+'\n' for v in scenarios.values())
    source=(path/'port/android/Options.java').read_text()
    methods=source[source.index('int number('):source.index('void reset(')]
    (work/'Reference.java').write_text(JAVA.replace('METHODS',methods))
    tuning=(work/(g+'-tuning.inc')).read_text().split('using namespace OOT3D;')[0]
    case=CPP.replace('TUNING',tuning).replace('IS_MM',str(int(g=='mm'))).replace('KEYS',','.join('k_'+k for k in keys))
    (work/'check.cpp').write_text(case)
    subprocess.run(['g++','-std=c++20','check.cpp','-o','check'],cwd=work,check=True)
    result=[]
    for cmd in [['java','-XX:-UsePerfData','Reference.java',*keys],['./check']]:
        lines=subprocess.check_output(cmd,cwd=work,text=True,input=data).splitlines()
        if len(lines)!=len(scenarios):raise ValueError(cmd[0])
        result.append(lines)
    for test,a,b in zip(scenarios,*result):
        # Numeric sliders aren't boolean settings. Compare only actual toggles
        # after the complete engine and picture arrays.
        aa,bb=a.split(),b.split()
        if len(aa)!=len(bb):raise ValueError(test)
        start=len(aa)-len(keys)
        for j,(x,y) in enumerate(zip(aa,bb)):
            if j>=start and rows[keys[j-start]][2]!=1:continue
            if x!=y:raise ValueError((g,test,j if j<start else keys[j-start],x,y))
    print(g,len(scenarios),'profiles verified against Java flags, tuning, picture and switches')

if __name__=='__main__':
    oot=Path(os.getenv('O',project.parent/'sariaui-android/static-recomp')).resolve()
    mm=Path(os.getenv('M',project.parent/'Termina134/static-recomp')).resolve()
    with tempfile.TemporaryDirectory() as path:
        subprocess.run([sys.executable,'-B',project/'tools/settings.py',path,oot,mm],check=True)
        for root,g in [(oot,'oot'),(mm,'mm')]:
            check(root,g,Path(path))
