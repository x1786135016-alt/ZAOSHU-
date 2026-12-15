#include "vendor/srgb/edge-gamma-core.h"
#include <iostream>
int main(){
 try{
 wchar_t buf[MAX_PATH]{};
 GetSystemDirectoryW(buf,MAX_PATH);
 std::ifstream f(std::filesystem::path(buf)/L"dwmcore.dll",std::ios::binary);
 std::vector<Byte> disk((std::istreambuf_iterator<char>(f)),{});
 auto libs=dwmShaders::libraries(disk);
 size_t count=0,rgb=0,alpha=0;
 for(auto& l:libs) for(auto b:l.items) {++count; rgb+=b.kind==1;alpha+=b.kind==2;}
 std::cout<<"DXBC library count: "<<libs.size()<<" shaders: "<<count<<" SDR: "<<rgb<<" alpha: "<<alpha<<std::endl;
 Sha256 s;
 for(auto c:{Curve{},Curve{2.4f},Curve{2.f},Curve{1.f},Curve{2.35f,1.5f},Curve{2.3f,0.8f},Curve{2.2f,1.7f,false}}){
  auto p=dwmShaders::combined(disk,s,c,{2.1f,1.1f});
  std::cout<<"gamma "<<c.gamma<<" x"<<c.scale<<" verified: "<<p.regions.size()<<" regions, "<<p.edits.size()<<" different bytes\n";
 }
 return 0;
 }catch(Failure e){std::wcerr<<e.operation<<L" ("<<e.code<<L")\n";return 1;}
}
