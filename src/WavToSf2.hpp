#pragma once
// Non-realtime WAV -> SF2 2.00 preparation. The original guest remains the
// only playback engine. Reject unsupported input without changing output.
#include "Sf2SampleRam.hpp"
#include "Sf2CreativePresetBudget.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace awe64::guest::wavimport {
using Bytes=std::vector<std::uint8_t>;
inline constexpr std::size_t maxInput=64ull*1024*1024;
inline constexpr std::size_t maxRam=28ull*1024*1024;
inline constexpr std::uint32_t guards=46;
enum class Error { None, File, Format, Channels, Rate, Encoding, Length, Metadata, NonFinite, Ram, Internal };
inline constexpr const char* errorMessage(Error e) noexcept {
    switch(e){
        case Error::None:return "";
        case Error::File:return "Error: WAV unreadable or too large";
        case Error::Format:return "Error: Invalid WAV/RIFF structure";
        case Error::Channels:return "Error: WAV requires mono/stereo";
        case Error::Rate:return "Error: WAV rate 400-50000 Hz required";
        case Error::Encoding:return "Error: WAV needs PCM16/24 or float32";
        case Error::Length:return "Error: WAV length or alignment invalid";
        case Error::Metadata:return "Error: WAV loop/root metadata unsupported";
        case Error::NonFinite:return "Error: WAV contains NaN or infinity";
        case Error::Ram:return "Error: WAV exceeds 28 MB sample RAM";
        case Error::Internal:return "Error: WAV to SF2 preparation failed";
    }
    return "Error: WAV import failed";
}
struct Info {
    std::uint32_t frames{},rate{},loopStart{},loopEnd{};
    std::uint16_t channels{},bits{};
    std::uint8_t root=60;
    bool loop=false;
};
namespace detail {
using namespace sf2preflight;
inline void u16(Bytes& b,std::uint16_t v){b.push_back(std::uint8_t(v));b.push_back(std::uint8_t(v>>8));}
inline void u32(Bytes& b,std::uint32_t v){for(unsigned n=0;n<4;++n)b.push_back(std::uint8_t(v>>(8*n)));}
inline void text(Bytes& b,std::string_view s){b.insert(b.end(),s.begin(),s.end());}
inline void append(Bytes& b,const Bytes& v){b.insert(b.end(),v.begin(),v.end());}
inline void chunk(Bytes& b,std::string_view id,const Bytes& data){
    text(b,id);u32(b,static_cast<std::uint32_t>(data.size()));append(b,data);
    if(data.size()&1u)b.push_back(0);
}
inline std::string label(std::string_view input,std::size_t limit=19){
    std::string name;
    for(unsigned char c:input){
        if(name.size()==limit)break;
        name.push_back(c>=32&&c<127?static_cast<char>(c):'_');
    }
    while(!name.empty()&&name.back()==' ')name.pop_back();
    if(name.empty())name="WAV Sample";
    return name;
}
inline void fixedName(Bytes& b,std::string_view s){
    const auto n=std::min<std::size_t>(19,s.size());
    text(b,s.substr(0,n));b.insert(b.end(),20-n,0);
}
inline void phdr(Bytes& b,std::string_view s,std::uint16_t bag){
    fixedName(b,s);u16(b,0);u16(b,0);u16(b,bag);
    u32(b,0);u32(b,0);u32(b,0);
}
inline void inst(Bytes& b,std::string_view s,std::uint16_t bag){fixedName(b,s);u16(b,bag);}
inline void bag(Bytes& b,std::uint16_t gen){u16(b,gen);u16(b,0);}
inline void gen(Bytes& b,std::uint16_t op,int amount){u16(b,op);u16(b,static_cast<std::uint16_t>(amount));}
inline void sample(Bytes& b,std::string_view s,std::uint32_t start,std::uint32_t end,
                   std::uint32_t ls,std::uint32_t le,std::uint32_t rate,
                   std::uint8_t root,std::uint16_t link,std::uint16_t type){
    fixedName(b,s);u32(b,start);u32(b,end);u32(b,ls);u32(b,le);u32(b,rate);
    b.push_back(root);b.push_back(0);u16(b,link);u16(b,type);
}
inline bool pcm(const std::uint8_t* p,unsigned format,unsigned bits,std::uint16_t& result){
    if(format==1&&bits==16){result=le16(p);return true;}
    double scaled=0;
    if(format==1&&bits==24){
        const auto raw=std::uint32_t(p[0])|(std::uint32_t(p[1])<<8)|(std::uint32_t(p[2])<<16);
        const auto signed24=raw&0x800000u?std::int64_t(raw)-0x1000000ll:std::int64_t(raw);
        scaled=static_cast<double>(signed24)/256.;
    }else if(format==3&&bits==32){
        static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
        const float v=std::bit_cast<float>(le32(p));
        if(!std::isfinite(v))return false;
        scaled=std::clamp(static_cast<double>(v),-1.,1.)*32768.;
    }else return false;
    result=static_cast<std::uint16_t>(std::clamp(std::lround(scaled),-32768l,32767l));
    return true;
}
} // detail

inline Error convert(const Bytes& wav,std::string_view name,Bytes& output,Info& info) {
    using namespace detail;
    using namespace sf2preflight;
    if(wav.size()<12||wav.size()>maxInput||!eq4(wav.data(),"RIFF")||
       !eq4(wav.data()+8,"WAVE")||std::uint64_t(le32(wav.data()+4))+8!=wav.size())return Error::Format;
    Chunk fmt{},data{},smpl{};
    if(!walk({wav.data()+12,wav.size()-12},[&](const auto* tag,Chunk c){
        if(eq4(tag,"fmt "))return assign(fmt,c);
        if(eq4(tag,"data"))return assign(data,c);
        if(eq4(tag,"smpl"))return assign(smpl,c);
        return true;
    })||!fmt.p||fmt.size<16||!data.p)return Error::Format;
    Info m{};
    auto format=le16(fmt.p);
    m.channels=le16(fmt.p+2);m.rate=le32(fmt.p+4);
    const auto avg=le32(fmt.p+8);
    const auto align=le16(fmt.p+12);m.bits=le16(fmt.p+14);
    if(m.channels!=1&&m.channels!=2)return Error::Channels;
    // Direct-rate import only in first milestone. High-rate SRC is not
    // silently approximated by changing the header or dropping samples.
    if(m.rate<400||m.rate>50000)return Error::Rate;
    if(format==0xfffe){
        if(fmt.size<40||le16(fmt.p+16)<22||std::size_t(le16(fmt.p+16))+18>fmt.size||
           le16(fmt.p+18)!=m.bits)return Error::Encoding;
        const auto mask=le32(fmt.p+20);
        if(mask&&mask!=(m.channels==1?4u:3u))return Error::Channels;
        constexpr std::uint8_t guidTail[]={0,0,0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71};
        if(!std::equal(std::begin(guidTail),std::end(guidTail),fmt.p+26))return Error::Encoding;
        format=le16(fmt.p+24);
    }else if(fmt.size!=16&&(fmt.size<18||std::size_t(le16(fmt.p+16))+18>fmt.size))return Error::Format;
    if(!((format==1&&(m.bits==16||m.bits==24))||(format==3&&m.bits==32)))return Error::Encoding;
    const unsigned stride=m.bits/8;
    if(align!=m.channels*stride||avg!=std::uint64_t(m.rate)*align||data.size%align)return Error::Length;
    const auto frames=data.size/align;
    if(frames<48)return Error::Length;
    if((std::uint64_t(frames)+guards)*m.channels*2>maxRam)return Error::Ram;
    m.frames=static_cast<std::uint32_t>(frames);
    m.loopStart=8;m.loopEnd=40; // inactive, legal SF2 loop placeholders
    if(smpl.p){
        if(smpl.size<36)return Error::Metadata;
        const auto root=le32(smpl.p+12),fraction=le32(smpl.p+16);
        const auto loops=le32(smpl.p+28),extra=le32(smpl.p+32);
        if(root>127||fraction!=0||loops>1||std::uint64_t(36)+std::uint64_t(loops)*24+extra!=smpl.size)
            return Error::Metadata;
        m.root=static_cast<std::uint8_t>(root);
        if(loops){
            const auto* l=smpl.p+36;
            const auto start=le32(l+8),last=le32(l+12);
            const auto end=std::uint64_t(last)+1; // WAV inclusive -> SF2 exclusive
            if(le32(l+4)!=0||le32(l+16)!=0||le32(l+20)!=0||
               start<8||end<static_cast<std::uint64_t>(start)+32||end+8>frames)return Error::Metadata;
            m.loop=true;m.loopStart=start;m.loopEnd=static_cast<std::uint32_t>(end);
        }
    }
    Bytes samples,shdr;
    samples.reserve((frames+guards)*m.channels*2);
    const auto display=label(name);
    for(unsigned c=0;c<m.channels;++c){
        const auto start=static_cast<std::uint32_t>(samples.size()/2);
        for(std::size_t n=0;n<frames;++n){
            std::uint16_t v{};
            if(!pcm(data.p+n*align+c*stride,format,m.bits,v))return Error::NonFinite;
            u16(samples,v);
        }
        const auto end=static_cast<std::uint32_t>(samples.size()/2);
        samples.insert(samples.end(),guards*2,0);
        const auto sampleName=m.channels==1?display:label(display,17)+(c==0?"-L":"-R");
        sample(shdr,sampleName,start,end,start+m.loopStart,start+m.loopEnd,m.rate,m.root,
               m.channels==1?0:1-c,m.channels==1?1:(c==0?4:2));
    }
    const auto words=static_cast<std::uint32_t>(samples.size()/2);
    sample(shdr,"EOS",words,words,words,words,0,0,0,0);
    Bytes infoList,version,engine,bankName;
    text(infoList,"INFO");u16(version,2);u16(version,0);chunk(infoList,"ifil",version);
    text(engine,"EMU8000");engine.push_back(0);chunk(infoList,"isng",engine);
    text(bankName,display);bankName.push_back(0);if(bankName.size()&1u)bankName.push_back(0);
    chunk(infoList,"INAM",bankName);
    Bytes sdta;text(sdta,"sdta");chunk(sdta,"smpl",samples);
    Bytes ph,pb,pg,in,ib,ig;
    phdr(ph,display,0);phdr(ph,"EOP",1);
    bag(pb,0);bag(pb,1);gen(pg,41,0);gen(pg,0,0);
    inst(in,display,0);inst(in,"EOI",m.channels);
    for(unsigned c=0;c<m.channels;++c){
        bag(ib,static_cast<std::uint16_t>(ig.size()/4));
        if(m.channels==2)gen(ig,17,c==0?-500:500);
        gen(ig,54,m.loop?1:0);
        gen(ig,53,c); // sampleID always last
    }
    bag(ib,static_cast<std::uint16_t>(ig.size()/4));gen(ig,0,0);
    Bytes pdta;text(pdta,"pdta");
    chunk(pdta,"phdr",ph);chunk(pdta,"pbag",pb);chunk(pdta,"pmod",Bytes(10));chunk(pdta,"pgen",pg);
    chunk(pdta,"inst",in);chunk(pdta,"ibag",ib);chunk(pdta,"imod",Bytes(10));chunk(pdta,"igen",ig);chunk(pdta,"shdr",shdr);
    Bytes body;text(body,"sfbk");chunk(body,"LIST",infoList);chunk(body,"LIST",sdta);chunk(body,"LIST",pdta);
    Bytes sf;chunk(sf,"RIFF",body);
    if(!validateSf2Structure(sf)||sampleRamBytes(sf)!=samples.size()||
       !stageCreativePresetBudget(sf)||!validateSf2Structure(sf))return Error::Internal;
    output.swap(sf);info=m;
    return Error::None;
}
inline Error read(const std::filesystem::path& path,Bytes& output,Info& info) {
    std::error_code ec;
    const auto size=std::filesystem::file_size(path,ec);
    if(ec||size<12||size>maxInput)return Error::File;
    std::ifstream f(path,std::ios::binary);
    if(!f)return Error::File;
    Bytes input(static_cast<std::size_t>(size));
    if(!f.read(reinterpret_cast<char*>(input.data()),static_cast<std::streamsize>(input.size()))||
       f.peek()!=std::char_traits<char>::eof()||f.bad())return Error::File;
    const auto s=path.stem().u8string();
    return convert(input,{reinterpret_cast<const char*>(s.data()),s.size()},output,info);
}
} // namespace awe64::guest::wavimport
