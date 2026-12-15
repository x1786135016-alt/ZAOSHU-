#define LIGHTSTEP_TEST
#include "app.cpp"
#include <iostream>
#include <cassert>

// Validate the mode table even on builders without the matching browser.
void verifyBrowserTable(BrowserId id,const BrowserBuild& build){
    assert(build.singleton&&build.writeCount&&build.checkCount);
    unsigned gpu=0,output=0;
    std::set<DWORD> locations;
    for(size_t i=0;i<build.checkCount;++i){
        const auto& check=build.checks[i];
        assert(check.size&&check.size<=check.bytes.size());
    }
    for(size_t i=0;i<build.writeCount;++i){
        const auto& item=build.writes[i];
        assert(item.size&&item.size<=item.bytes[0].size());
        for(unsigned j=0;j<item.size;++j)assert(locations.insert(item.rva+j).second);
        auto current=item.bytes[0];
        assert(item.accepts(current.data(),!item.gpu));
        for(auto mode:{Mode::Gamma22,Mode::Gamma24,Mode::Gamma10,Mode::Srgb}){
            assert(item.accepts(current.data(),item.gpu));
            current=item.bytes[index(mode)];
            if(current!=item.bytes[0])assert(!item.accepts(current.data(),!item.gpu));
        }
        assert(current==item.bytes[0]);
        current[0]^=0xff;
        assert(!item.accepts(current.data(),item.gpu));
        if(!item.gpu){++output;continue;}
        if(id==ChromeBrowser){
            // Both halves of each Skia transfer load must select the same
            // verified curve. The shared BT.709 gamut stays unchanged.
            assert(item.size==7&&build.checkCount==6);
            constexpr int curveChecks[]{1,2,4,5};
            for(unsigned m=0;m<selectableCount;++m){
                const auto& check=build.checks[curveChecks[m]];
                assert(check.size==edgeTransfer[m].size());
                assert(std::equal(edgeTransfer[m].begin(),edgeTransfer[m].end(),check.bytes.begin()));
                int32_t offset;
                memcpy(&offset,item.bytes[m].data()+3,4);
                assert(item.rva+item.size+offset==check.rva+(gpu%2)*12);
            }
        }
        ++gpu;
    }
    assert(gpu&&output);
    if(id==ChromeBrowser)assert(gpu==96&&output==7);
}

// The image is read-only and non-executable. Compare all original bytes
// against the real DLL if this machine has a supported build installed.
void verifyInstalledBrowser(BrowserId id){
    const auto install=browserInstall(id);
    const auto& spec=browserSpecs[id];
    auto plan=spec.build(install.version);
    std::wcout<<spec.name<<L" "<<install.version<<L" ";
    if(!plan){
        assert(checkBrowser(id)==(install.version.empty()?2:3));
        std::wcout<<L"SKIP: unlisted or absent"<<std::endl;
        return;
    }
    assert(checkBrowser(id)==0);
    auto wrong=*plan;wrong.hash[0]^=1;
    assert(!BrowserSync::verifyFile(install.dll.wstring(),wrong));
    Handle file(CreateFileW(install.dll.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
                            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr));
    assert(file.value!=INVALID_HANDLE_VALUE);
    Handle image(CreateFileMappingW(file,nullptr,PAGE_READONLY|SEC_IMAGE_NO_EXECUTE,0,0,nullptr));
    assert(image.value);
    auto view=static_cast<const Byte*>(MapViewOfFile(image,FILE_MAP_READ,0,0,0));
    assert(view);
    auto header=reinterpret_cast<const IMAGE_NT_HEADERS64*>(view+reinterpret_cast<const IMAGE_DOS_HEADER*>(view)->e_lfanew);
    assert(header->FileHeader.Machine==IMAGE_FILE_MACHINE_AMD64);
    DWORD size=header->OptionalHeader.SizeOfImage;
    assert(plan->singleton<=size-sizeof(void*));
    for(size_t i=0;i<plan->checkCount;++i){
        const auto& check=plan->checks[i];
        assert(check.rva<=size-check.size&&!memcmp(view+check.rva,check.bytes.data(),check.size));
    }
    for(size_t i=0;i<plan->writeCount;++i){
        const auto& item=plan->writes[i];
        assert(item.rva<=size-item.size&&!memcmp(view+item.rva,item.bytes[0].data(),item.size));
    }
    UnmapViewOfFile(view);
    std::wcout<<L"OK: SHA-256, wrong hash rejection, "<<plan->checkCount<<L" anchors, "
              <<plan->writeCount<<L" original records"<<std::endl;
}

void verify(const dwmShaders::Plan& plan,const std::vector<Byte>& disk) {
    auto sec=dwmShaders::readOnlyData(disk);
    Sha256 sha;
    for(auto& region:plan.regions) {
        auto begin=disk.data()+sec.PointerToRawData+(region.offset-sec.VirtualAddress);
        for(unsigned i=0;i<modeCount;++i){
            std::vector<Byte> copy(begin,begin+region.size);
            for(auto& e:plan.edits)if(e.offset>=region.offset && e.offset-region.offset<region.size) {
                assert(e.value[0]==copy[e.offset-region.offset]);
                copy[e.offset-region.offset]=e.value[i];
            }
            assert(sha(copy)==region.hash[i]);
            assert(dwmShaders::validChecksum(copy.data(),copy.size()));
            for(auto& e:plan.edits)if(e.offset>=region.offset && e.offset-region.offset<region.size)
                copy[e.offset-region.offset]=e.value[0];
            assert(!memcmp(copy.data(),begin,region.size));
        }
    }
}

int main(){
    try{
        Displays off{2,0,false,0}, mixed{2,1,false,200}, unknown{}, active{2,2,false,348};
        assert(hdrEvent(true,true,true,mixed)==HdrEvent::Resume);
        assert(hdrEvent(true,true,false,off)==HdrEvent::Pause);
        assert(hdrEvent(true,true,false,unknown)==HdrEvent::None);
        assert(hdrEvent(false,true,false,off)==HdrEvent::None);
        assert(hdrEvent(true,false,false,off)==HdrEvent::None);
        assert(hdrEvent(true,true,false,active)==HdrEvent::None);
        const auto& edge=browserSpecs[EdgeBrowser];
        const auto& chrome=browserSpecs[ChromeBrowser];
        assert(!edge.build(L"159.0.4402.55")&&edge.build(L"156.0.4314.50")&&edge.build(L"156.0.4314.58"));
        assert(chrome.build(L"159.0.8154.58")&&!edge.build(L"159.0.8154.58"));
        assert(!chrome.build(L"159.0.8154.59")&&!chrome.build(L"156.0.4314.58"));
        for(auto id:browserIds){
            const auto& spec=browserSpecs[id];
            for(size_t i=0;i<spec.count;++i)verifyBrowserTable(id,spec.builds[i]);
            verifyInstalledBrowser(id);
        }
        Profile p;
        for(auto id:browserIds){
            assert(browserTarget(Job::Inspect,p,id,true,true)==Mode::Unknown);
            assert(browserTarget(Job::Apply,p,id,true,false)==Mode::Gamma22);
            assert(browserTarget(Job::Apply,p,id,false,false)==Mode::Unknown);
            assert(browserTarget(Job::BrowsersOnly,p,id,true,true)==Mode::Gamma22);
            assert(browserTarget(Job::BrowsersOnly,p,id,false,true)==Mode::Srgb);
            assert(browserTarget(Job::Pause,p,id,true,true)==Mode::Srgb);
            assert(browserTarget(Job::Restore,p,id,true,false)==Mode::Srgb);
            p.gamma=235;assert(browserTarget(Job::Apply,p,id,true,true)==Mode::Srgb);
            p.gamma=200;assert(p.browserMode(id)==Mode::Srgb);
            p.gamma=100;assert(p.browserMode(id)==Mode::Gamma10);
            p.gamma=240;assert(p.browserMode(id)==Mode::Gamma24);
            p.gamma=220;
        }
        p.edge=false;assert(p.browserMode(EdgeBrowser)==Mode::Srgb&&p.browserMode(ChromeBrowser)==Mode::Gamma22);
        p.chrome=false;p.edge=true;
        assert(browserTarget(Job::Apply,p,ChromeBrowser,true,true)==Mode::Srgb);
        assert(browserTarget(Job::Apply,p,ChromeBrowser,true,false)==Mode::Unknown);
        assert(p.browserMode(EdgeBrowser)==Mode::Gamma22);
        p.light=1;p.nits=174;assert(p.curve(active).scale==0.5f);
        p.light=2;p.factor=225;assert(p.curve(active).scale==1.5f);
        std::cout<<"OK: HDR transitions, mixed displays, independent browser sync and restore, luminance"<<std::endl;
        wchar_t dir[MAX_PATH]{};GetSystemDirectoryW(dir,MAX_PATH);
        std::ifstream f(fs::path(dir)/L"dwmcore.dll",std::ios::binary);
        std::vector<Byte> disk((std::istreambuf_iterator<char>(f)),{});
        Sha256 sha;
        Curve prior{2.35f,1.7f};
        auto previous=dwmShaders::combined(disk,sha,prior,{});
        verify(previous,disk);
        for(Curve c:{Curve{},Curve{2.0f},Curve{2.4f},Curve{2.6f},Curve{1.0f},Curve{2.29f,0.75f},Curve{2.28f,1.5f,false},Curve{2.2f,1.4f},Curve{2.22f,1.9f}}) {
            auto plan=dwmShaders::combined(disk,sha,c,prior);
            assert(plan.regions.size()==previous.regions.size());
            verify(plan,disk);
            for(size_t i=0;i<plan.regions.size();++i)
                assert(plan.regions[i].hash[index(Mode::Previous)]==previous.regions[i].hash[index(Mode::Custom)]);
        }
        auto broken=disk;
        auto sec=dwmShaders::readOnlyData(disk);
        auto libs=dwmShaders::libraries(disk);
        for(auto lib:libs) for(auto blob:lib.items) if(blob.kind==1)
            broken[sec.PointerToRawData+lib.offset+blob.offset+4]^=1;
        bool rejected=false;
        try {dwmShaders::combined(broken,sha,prior,{});}catch(Failure){rejected=true;}
        assert(rejected);
        std::cout<<"OK: offline reconstruction, curve switching, restore and rejection of altered data"<<std::endl;
        std::cout<<"Libraries: "<<libs.size()<<std::endl;
        auto folder=fs::path("../build-support")/("test-"+std::to_string(GetTickCount64()));
        dumpShaders(folder,false);
        unsigned n=0;for(auto& file:fs::directory_iterator(folder)) {
            std::ifstream in(file.path(),std::ios::binary);
            std::vector<Byte> data((std::istreambuf_iterator<char>(in)),{});
            assert(data.size()>=32 && dwmShaders::validChecksum(data.data(),data.size()));
            ++n;
        }
        assert(n>=libs.size());
        std::cout<<"OK: exported and verified "<<n<<" unique DXBC files"<<std::endl;
        auto mod=GetModuleHandleW(nullptr);
        for(int id:{200,201})assert(FindResourceW(mod,MAKEINTRESOURCEW(id),RT_DIALOG));
        assert(LoadIconW(mod,MAKEINTRESOURCEW(101)));
        assert(notice().find(L"光阶 HDR")!=Str::npos);
        for(int id:{200,201}){
            auto r=FindResourceW(mod,MAKEINTRESOURCEW(id),RT_DIALOG);
            auto bytes=(const wchar_t*)LockResource(LoadResource(mod,r));
            auto title=id==200?L"确定":L"关于光阶 HDR";
            assert(Str(bytes,SizeofResource(mod,r)/2).find(title)!=Str::npos);
        }
        Panel ui;
        ui.v.screens=active;ui.v.browsers[EdgeBrowser].version=L"159.0.4402.55";
        assert(ui.hit(620,485)==Apply);
        assert(ui.hit(355,400)==0&&ui.hit(355,342)==0);
        ui.v.browsers[ChromeBrowser].version=L"159.0.8154.58";
        assert(ui.hit(355,342)==Chrome&&ui.hit(355,400)==0);
        ui.command(Chrome);assert(!ui.v.draft.chrome&&ui.v.draft.edge);
        ui.command(Chrome);assert(ui.v.draft.chrome);
        ui.v.browsers[EdgeBrowser].version=L"156.0.4314.58";assert(ui.hit(355,400)==Edge);
        ui.command(Edge);assert(!ui.v.draft.edge&&ui.v.draft.chrome);
        ui.v.browsers[ChromeBrowser].status=L"等待 Chrome 启动";
        assert(ui.v.browserHint(ChromeBrowser)==L"等待 Chrome 启动");
        ui.command(G20);assert(ui.v.draft.gamma==200);
        assert(ui.v.browserHint(ChromeBrowser).find(L"仅校正桌面")!=Str::npos);
        ui.command(Linear);assert(ui.v.draft.gamma==100);
        ui.command(G24);assert(ui.v.draft.gamma==240);
        ui.command(Follow);assert(!ui.v.draft.follow);
        ui.command(MpoOff);assert(ui.v.draft.mpo==2);
        ui.command(MpoSystem);assert(ui.v.draft.mpo==0);
        ui.v.screens=off;assert(ui.hit(620,485)==0);
        ui.dpi=1.5f;assert(ui.hit(225,225)==G22&&ui.hit(570,513)==Chrome);
        ui.v.busy=true;assert(ui.hit(225,225)==0);
        std::cout<<"OK: panel commands, display gating, scaled hit testing"<<std::endl;
        std::cout<<"OK: dialogs, icon, Unicode notices"<<std::endl;
        return 0;
    }catch(Failure f){std::wcerr<<errorText(f)<<std::endl;return 5;}
}
