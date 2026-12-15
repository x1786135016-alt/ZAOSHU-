#include "system.h"
#include "paint.h"
#include <iostream>
int main(){
    ULONG_PTR gdip;
    gp::GdiplusStartupInput start;
    gp::GdiplusStartup(&gdip,&start,nullptr);
    View v;
    v.screens=detect();
    std::wcout<<L"Displays "<<v.screens.count<<L" HDR "<<v.screens.hdr<<L" white "<<v.screens.white;
    for(auto id:browserIds){
        v.browsers[id].version=browserInstall(id).version;
        std::wcout<<L" "<<browserSpecs[id].name<<L" "<<v.browsers[id].version;
    }
    std::wcout<<std::endl;
    const CLSID png={0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
    {
        gp::Bitmap image(WW,HH,PixelFormat32bppARGB);
        gp::Graphics g(&image); Canvas c(g);
        c.draw(v);image.Save(L"../build-support/preview.png",&png,nullptr);
        v.screens={2,1,false,226.5f}; v.draft.gamma=235;v.draft.light=1;
        v.browsers[EdgeBrowser].version=L"156.0.4314.58";
        v.browsers[ChromeBrowser].version=L"159.0.8154.58";
        v.applied=v.draft;v.live=true;v.status=L"已应用 · Gamma 2.35 · 200 nit";
        c.draw(v);image.Save(L"../build-support/custom.png",&png,nullptr);
    }
    std::ofstream stream("lightstep.ico",std::ios::binary);
    std::vector<std::vector<Byte>> images;
    for (int size:{16,24,32,48,64,128,256}) {
        gp::Bitmap bmp(size,size,PixelFormat32bppARGB);
        gp::Graphics g(&bmp);Canvas c(g);c.logo(0,0,float(size));
        IStream* mem=nullptr;CreateStreamOnHGlobal(nullptr,TRUE,&mem);bmp.Save(mem,&png,nullptr);
        STATSTG info{};mem->Stat(&info,STATFLAG_NONAME);mem->Seek({},STREAM_SEEK_SET,nullptr);
        images.emplace_back(info.cbSize.LowPart);mem->Read(images.back().data(),info.cbSize.LowPart,nullptr);
        mem->Release();
    }
    auto word=[&](unsigned short n){stream.write((char*)&n,2);};
    auto dword=[&](unsigned int n){stream.write((char*)&n,4);};
    word(0);word(1);word(images.size());int i=0,off=6+16*images.size();
    for(int size:{16,24,32,48,64,128,256}) {
        word((size%256)*257);word(0);word(1);word(32);dword(images[i].size());dword(off);off+=images[i++].size();
    }
    for(auto& data:images) stream.write((char*)data.data(),data.size());
    gp::GdiplusShutdown(gdip);return stream?0:1;
}

