"""Compile selected upstream functions in a clock-controlled host fixture. No hardware I/O."""
from pathlib import Path
import tempfile, subprocess, re
base=Path(__file__).resolve().parent
src=base/'RMCS/rmcs_ws/src/rmcs_core/src/hardware/device'
def extract(text,key):
    start=text.index(key)
    end=text.index('\n    }',start)
    return text[start:end+6]
cpp="""#include <chrono>
#include <iostream>
#include <cassert>
using namespace std::chrono;
using TimePoint=milliseconds;
"""
for name in ['Dr16','Vt13']:
    s=(src/(name.lower()+'.hpp')).read_text(encoding='utf8')
    cpp+='struct '+name+' {\n'
    cpp+='bool valid_=false; TimePoint last_remote_control_received_at_{0}; void reset_remote_control_state(){}\n'
    for key in ['static constexpr auto kFreshTimeout','bool valid() const']:
        cpp+=next(line for line in s.splitlines() if key in line)+'\n'
    cpp+=extract(s,'void refresh_validity(')+'\n};\n'
s=(src/'remote_control.hpp').read_text(encoding='utf8')
assert 'set_timeout_enabled' not in s and 'update_timeout_interlock' not in s
cpp+=r'''
int main(){
  for(int mask=0;mask<4;mask++){
    Dr16 d; Vt13 v; 
    d.valid_=mask&1; v.valid_=mask&2;
    for(int ms=0;ms<=2000;ms++){
      d.refresh_validity(milliseconds(ms));v.refresh_validity(milliseconds(ms));
      
      if(ms==500) assert(d.valid()==bool(mask&1)&&v.valid()==bool(mask&2));
    }
    std::cout<<"initial="<<bool(mask&1)<<bool(mask&2)<<" after_2000ms="<<d.valid()<<v.valid()<<"\n";
    assert(!d.valid()&&!v.valid());
  }
  Dr16 d; Vt13 v; 
  d.valid_=v.valid_=true; v.last_remote_control_received_at_=milliseconds(100);
  for(int ms=100;ms<=2000;ms++){
    d.refresh_validity(milliseconds(ms));v.refresh_validity(milliseconds(ms));
    
  }
  assert(!d.valid()&&!v.valid());
  std::cout<<"staggered D@0 V@100 after_2000ms="<<d.valid()<<v.valid()<<"\n";
}
'''
with tempfile.TemporaryDirectory() as tmp:
    code=Path(tmp)/'probe.cpp'
    exe=code.with_suffix('.exe')
    code.write_text(cpp,encoding='utf8')
    subprocess.run(['g++','-std=c++17',str(code),'-o',str(exe)],check=True)
    result=subprocess.check_output([str(exe)],text=True)
    print(result)
    (base/'remote_fixed.log').write_text(result,encoding='utf8')
