#include "WavToSf2.hpp"
#include "ExternalSoundFont.hpp"
#include "PresetCatalog.h"
#include <cstdlib>
#include <iostream>
using namespace awe64::guest;
using namespace awe64::guest::wavimport;
using B=std::vector<std::uint8_t>;
static void check(bool b,const char* why){if(!b){std::cerr<<"FAIL "<<why<<"\n";std::exit(1);}}
static void w16(B& b,unsigned v){b.push_back(v&255);b.push_back((v>>8)&255);}
static void w32(B& b,std::uint32_t v){w16(b,v);w16(b,v>>16);}
static void tag(B& b,const char* s){b.insert(b.end(),s,s+4);}
static void ck(B& b,const char* t,const B& v){tag(b,t);w32(b,v.size());b.insert(b.end(),v.begin(),v.end());if(v.size()%2)b.push_back(0);}
static unsigned r16(const B& b,std::size_t p){return b.at(p)|(unsigned(b.at(p+1))<<8);}
static std::uint32_t r32(const B& b,std::size_t p){return r16(b,p)|(std::uint32_t(r16(b,p+2))<<16);}
static std::pair<std::size_t,std::size_t> find(const B& b,const char* type,std::size_t p,std::size_t end){
    while(p+8<=end){const auto n=r32(b,p+4);check(n<=end-p-8,"chunk length");
        if(std::equal(type,type+4,b.begin()+p))return {p+8,n};
        p+=8+n+(n%2);
    }check(false,type);return {};
}
static std::pair<std::size_t,std::size_t> sub(const B& b,const char* kind,const char* type){
    std::size_t p=12;
    while(p+12<=b.size()){const auto n=r32(b,p+4);check(n<=b.size()-p-8,"list length");
        if(std::equal(b.begin()+p,b.begin()+p+4,"LIST")&&n>=4&&std::equal(kind,kind+4,b.begin()+p+8))
            return find(b,type,p+12,p+8+n);
        p+=8+n+(n%2);
    }check(false,kind);return {};
}
static B wave(unsigned ch,unsigned bits,unsigned fmt,unsigned rate,const B& pcm,bool loop=false,bool ext=false){
    B f;w16(f,ext?65534:fmt);w16(f,ch);w32(f,rate);
    unsigned a=ch*bits/8;w32(f,rate*a);w16(f,a);w16(f,bits);
    if(ext){w16(f,22);w16(f,bits);w32(f,ch==1?4:3);w32(f,fmt);
        const B tail{0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};f.insert(f.end(),tail.begin(),tail.end());}
    B body;tag(body,"WAVE");ck(body,"JUNK",B{1,2,3});ck(body,"fmt ",f);
    if(loop){B s;for(unsigned i=0;i<3;++i)w32(s,0);w32(s,64);for(unsigned i=0;i<3;++i)w32(s,0);w32(s,1);w32(s,0);
        for(unsigned v:{0,0,8,39,0,0})w32(s,v);
        ck(body,"smpl",s);}
    ck(body,"data",pcm);B out;ck(out,"RIFF",body);return out;
}
static B samples(unsigned ch,unsigned n){B b;for(unsigned i=0;i<n;++i)for(unsigned c=0;c<ch;++c)w16(b,(i*313u+c*25001u)&65535u);return b;}
static void valid(const B& s,unsigned ch,unsigned n,unsigned rate,unsigned root,bool loop){
    check(validateSf2Structure(s),"existing structural validation");
    check(sampleRamBytes(s)==(n+46)*ch*2,"RAM includes guards");
    auto copy=s;check(stageCreativeDosBank(copy)==BankStageResult::OriginalSf2_200,"Creative 2.00");
    check(stageCreativePresetBudget(copy)&&copy==s,"budget unchanged");
    AWE125::PresetCatalog p;std::string err;check(p.LoadSoundFontBytes(s,err),"catalog");
    check(p.Entries().size()==1&&p.Find(0,0)!=nullptr,"one preset 000");
    auto [h,hn]=sub(s,"pdta","shdr");check(hn==(ch+1)*46,"header count");
    auto [g,gn]=sub(s,"pdta","igen");check(gn==(ch*(ch==2?3:2)+1)*4,"generator count");
    for(unsigned c=0;c<ch;++c){auto q=h+c*46;auto start=c*(n+46);
        check(r32(s,q+20)==start&&r32(s,q+24)==start+n,"sample bounds");
        check(r32(s,q+28)==start+8&&r32(s,q+32)==start+40,"loop interval");
        check(r32(s,q+36)==rate&&s.at(q+40)==root,"rate/root");
        check(r16(s,q+42)==(ch==1?0:1-c)&&r16(s,q+44)==(ch==1?1:c==0?4:2),"reciprocal stereo types");
        auto z=g+c*(ch==2?12:8);if(ch==2){check(r16(s,z)==17&&r16(s,z+2)==(c==0?65036:500),"pan");z+=4;}
        check(r16(s,z)==54&&r16(s,z+2)==unsigned(loop)&&r16(s,z+4)==53&&r16(s,z+6)==c,"mode and link");
    }
}
int main(){
    B out;Info inf{};
    for(unsigned ch:{1u,2u}){
        const auto pcm=samples(ch,64);
        for(bool loop:{false,true}){
            auto wav=wave(ch,16,1,48000,pcm,loop,true);
            check(convert(wav,"Fixture",out,inf)==Error::None,"PCM16 convert");
            valid(out,ch,64,48000,loop?64:60,loop);
            auto [p,n]=sub(out,"sdta","smpl");check(n==(64+46)*ch*2,"payload size");
            for(unsigned c=0;c<ch;++c){
                for(unsigned i=0;i<64;++i)check(r16(out,p+2*(c*110+i))==r16(pcm,2*(i*ch+c)),"PCM16 exact");
                for(unsigned i=64;i<110;++i)check(r16(out,p+2*(c*110+i))==0,"46 zero guards");
            }
        }
    }
    B p24;for(unsigned i=0;i<16;++i)for(unsigned x:{0u,0x800000u,0x7fffffu,0x123400u}){p24.push_back(x);p24.push_back(x>>8);p24.push_back(x>>16);}
    check(convert(wave(1,24,1,44100,p24),"24-bit",out,inf)==Error::None,"24-bit convert");
    auto [p,n]=sub(out,"sdta","smpl");(void)n;
    for(unsigned i=0;i<64;++i)check(r16(out,p+2*i)==std::array<unsigned,4>{0,32768,32767,0x1234}[i%4],"24-bit oracle");
    B fp;for(unsigned i=0;i<16;++i)for(std::uint32_t v:{0u,0xbf800000u,0x3f800000u,0x3f000000u})w32(fp,v);
    check(convert(wave(1,32,3,44100,fp,false,true),"Float",out,inf)==Error::None,"float convert");
    p=sub(out,"sdta","smpl").first;
    for(unsigned i=0;i<64;++i)check(r16(out,p+2*i)==std::array<unsigned,4>{0,32768,32767,16384}[i%4],"float oracle");
    const auto before=out;const auto beforeRate=inf.rate;
    auto reject=[&](B w,Error e){check(convert(w,"bad",out,inf)==e,"specific rejection");check(out==before&&inf.rate==beforeRate,"unchanged output");};
    fp[0]=0;fp[1]=0;fp[2]=0xc0;fp[3]=0x7f;
    reject(wave(1,32,3,44100,fp),Error::NonFinite);
    reject(wave(1,16,1,96000,samples(1,64)),Error::Rate);
    reject(wave(3,16,1,44100,samples(3,64)),Error::Channels);
    reject(wave(1,16,1,44100,samples(1,47)),Error::Length);
    auto truncated=wave(1,16,1,44100,samples(1,64));truncated.pop_back();reject(truncated,Error::Format);
    auto malformed=wave(1,16,1,44100,samples(1,64),true);
    auto m=find(malformed,"smpl",12,malformed.size()).first;malformed[m+36+4]=1;
    reject(malformed,Error::Metadata);
    const auto maxFrames=maxRam/2-guards;
    B large(maxFrames*2);
    check(convert(wave(1,16,1,44100,large),"RAM max",out,inf)==Error::None,"exact RAM limit format");
    check(sampleRamBytes(out)==maxRam,"exact RAM limit");
    large.push_back(0);large.push_back(0);
    check(convert(wave(1,16,1,44100,large),"RAM over",out,inf)==Error::Ram,"limit plus one frame");
    check(std::string(errorMessage(Error::Rate)).find("400-50000")!=std::string::npos,"rate diagnostic");
    check(std::string(errorMessage(Error::Encoding)).find("PCM16/24")!=std::string::npos,"encoding diagnostic");
    check(std::string(errorMessage(Error::Metadata)).find("loop/root")!=std::string::npos,"metadata diagnostic");
    check(std::string(errorMessage(Error::Ram)).find("28 MB")!=std::string::npos,"RAM diagnostic");
    std::cout<<"WAV_CONVERSION_PCM_METADATA_RAM_NEGATIVE_TESTS_PASS\n";
}
