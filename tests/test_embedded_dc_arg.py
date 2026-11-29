#!/usr/bin/env python3
"""Compile the exact generated embedded argument validator; test its boundary.

No Windows emulation or audio claim. Native real-DLL entry separately tested.
"""
import os
from pathlib import Path
import subprocess
import tempfile

root=Path(__file__).resolve().parents[1]
src=(root/'integration/patch_dosbox_runtime.py').read_text(encoding='utf-8')
start=src.index('static int AWE64_EmuAuditMode(')
end=src.index('static bool AWE64_ValidateExplicitRom(',start)
harness=r'''
#include <cstring>
#include <initializer_list>
#include <vector>
#include <string>
#include <iostream>
'''
harness+=src[start:end]
harness+=r'''
static bool accepts(std::initializer_list<const char*> args){
    std::vector<std::string> strings;
    for(auto s:args)strings.emplace_back(s);
    std::vector<char*> argv;
    for(auto& s:strings)argv.push_back(&s[0]);
    return AWE64_ValidateEmbeddedArgs(static_cast<int>(argv.size()),argv.data());
}
int main(){
    struct Case { const char* name; bool actual; bool expected; };
    const Case cases[]={
        {"old-default",accepts({"Engine","-noconfig","-set","mixer rate=44100"}),true},
        {"exact-dc-off",accepts({"Engine","-noconfig","-set","dc bias correction=false"}),true},
        {"authentic-options",accepts({"Engine","-noconfig","-nogui","-nomenu","-set","sblaster sbtype=sbawe","-set","sblaster awe32ram=28672","-set","sblaster awe32rom=C:/fixture.raw","-set","midi mpu401=intelligent","-set","mixer rate=44100","-set","dc bias correction=false","-c","exit"}),true},
        {"dc-true",accepts({"Engine","-noconfig","-set","dc bias correction=true"}),false},
        {"dc-trailing",accepts({"Engine","-noconfig","-set","dc bias correction=false "}),false},
        {"dc-prefix",accepts({"Engine","-noconfig","-set","mixer dc bias correction=false"}),false},
        {"dc-compound",accepts({"Engine","-noconfig","-set","dc bias correction=false; mixer blocksize=999999"}),false},
        {"other-mixer",accepts({"Engine","-noconfig","-set","mixer blocksize=999999"}),false},
        {"valid-then-unsafe",accepts({"Engine","-noconfig","-set","dc bias correction=false","-printconf"}),false},
        {"config-unsafe",accepts({"Engine","-noconfig","-set","dc bias correction=false","-conf","host.conf"}),false},
        {"no-isolation",accepts({"Engine","-set","dc bias correction=false"}),false},
        {"missing-value",accepts({"Engine","-noconfig","-set"}),false},
    };
    unsigned failures=0;
    for(auto& c:cases){
        std::cout<<c.name<<" "<<(c.actual==c.expected?"PASS":"FAIL")<<"\n";
        if(c.actual!=c.expected)++failures;
    }
    std::cout<<"EMBEDDED_DC_ARG_CASES="<<sizeof(cases)/sizeof(cases[0])<<" FAILURES="<<failures<<"\n";
    return failures?1:0;
}
'''
with tempfile.TemporaryDirectory(prefix='awe64-dc-arg-') as tmp:
    path=Path(tmp)/'probe.cpp'
    path.write_text(harness,encoding='utf-8')
    exe=Path(tmp)/'probe'
    subprocess.run([os.environ.get('CXX','c++'),'-std=c++14','-O2','-Wall','-Wextra','-Werror',str(path),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
