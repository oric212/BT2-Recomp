#include "vu/gs_packet_blend.h"
#include "vu/vif1_blend.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <tuple>

namespace {
// A vertex write in a block: the word it starts at, whether it carries fog (XYZF2, XYZF3) and whether it is a
// 64-bit value (REGLIST, A+D) rather than a packed quadword. XYZ3 and XYZF3 (no drawing kick) count too.
struct Vertex {std::uint32_t at;bool fog,wide;};
// placed: every vertex has a place on the texture (places). loose: the key without where in GS memory the texture and its
// palette lie. colour: its vertices' colours in one value, 0 when its tag does not write them. tinted: textured, blended
// triangles, whose colours are blended too. flat: art drawn on the screen (the HUD): untextured or its texture in texels (UV), all at
// one depth; what the game projects from the world has S, T and Q.
struct Unit {std::uint64_t key;std::size_t first,count;bool used,placed;std::uint64_t loose,colour;bool tinted,flat;};
// The RGBA a vertex is drawn with and the word its unit writes it at (packed: a channel a word; else all in one).
struct Tint {std::uint32_t rgba=0,at=0;enum : std::uint8_t {None,Packed,Word} form=None;};
struct Position {std::int32_t x,y;std::int64_t z;};
struct Total {std::int64_t x=0,y=0,z=0;}; // of moves
// A vertex's place on its texture: S/Q and T/Q in 1/128 of the texture, or UV in steps of 2 texels; the same in both
// frames for a polygon the game projects again (within float rounding, a thousandth of the texture), except where it
// is clipped anew.
struct Place {float u,v;};
// positions: each vertex's as read once (the pairing compares each unit with hundreds of candidates).
struct Parsed {std::vector<Vertex> vertices;std::vector<Position> positions;std::vector<Place> places;std::vector<Tint> tints;std::vector<Unit> units;};

std::uint64_t mix(std::uint64_t h,std::uint64_t v) {return h^(v+0x9E3779B97F4A7C15ull+(h<<6)+(h>>2));}
bool isXyz(unsigned reg) {return reg==0x04 || reg==0x05 || reg==0x0C || reg==0x0D;}
bool isFog(unsigned reg) {return reg==0x04 || reg==0x0C;}

Position read(std::span<const std::uint32_t> w,const Vertex& v) {
    if(v.wide)return {std::int32_t(w[v.at]&0xFFFF),std::int32_t(w[v.at]>>16),v.fog?w[v.at+1]&0xFFFFFF:w[v.at+1]};
    return {std::int32_t(w[v.at]&0xFFFF),std::int32_t(w[v.at+1]&0xFFFF),v.fog?(w[v.at+2]>>4)&0xFFFFFF:w[v.at+2]};
}

float asFloat(std::uint32_t w) {float f;std::memcpy(&f,&w,4);return f;}

// The vertices of one block, grouped by GIF tag. A tag whose data runs past the block ends the walk.
void parse(std::span<const std::uint32_t> w,std::size_t start,std::size_t words,Parsed& p) {
    p.vertices.clear();p.positions.clear();p.places.clear();p.tints.clear();p.units.clear();
    std::uint64_t prim=0,tex0=0;
    // The texture coordinates in force (ST and the Q of RGBAQ or packed ST, or UV) and whether each was written.
    float s=0,t=0,rq=1;std::uint32_t uv=0;bool has_st=false,has_uv=false;Tint tint;
    std::size_t at=start;
    const std::size_t end=start+words;
    while(at+4<=end) {
        const std::uint64_t lo=w[at]|std::uint64_t(w[at+1])<<32,hi=w[at+2]|std::uint64_t(w[at+3])<<32;
        at+=4;
        const unsigned nloop=unsigned(lo&0x7FFF),flg=unsigned(lo>>58)&3,nreg=unsigned(lo>>60)?unsigned(lo>>60):16;
        if(lo>>46&1)prim=(lo>>47)&0x7FF;
        const std::size_t first=p.vertices.size();
        std::array<std::uint8_t,16> regs; // The tag's registers in order.
        for(unsigned n=0;n<nreg;++n)regs[n]=std::uint8_t(hi>>(4*n)&15);
        std::uint64_t key=mix(lo&~std::uint64_t(0x8000),hi); // Not EOP: only a block's last tag has it.
        bool keyed=false;
        bool placed=true,tinted=false,flat=true;
        std::uint64_t loose=key,colour=0;
        tint.form=Tint::None; // Written before this tag: not this unit's to change.
        const auto vertex=[&](std::size_t a,unsigned reg,bool wide) {
            if(!keyed) { // The state of the tag's first vertex.
                constexpr std::uint64_t addresses=0x3FFFull|0x3FFFull<<37; // TEX0's TBP0 and CBP.
                loose=mix(mix(key,prim),tex0&~addresses);key=mix(mix(key,prim),tex0);keyed=true;
                const unsigned type=unsigned(prim&7);
                tinted=type>=3 && type<=5 && (prim>>4&1) && (prim>>6&1);
                flat=!(prim>>4&1) || (prim>>8&1);
            }
            p.tints.push_back(tint);
            if(tint.form!=Tint::None)colour=mix(colour,tint.rgba);
            p.vertices.push_back({std::uint32_t(a),isFog(reg),wide});
            p.positions.push_back(read(w,p.vertices.back()));
            flat=flat && p.positions.back().z==p.positions[first].z;
            Place place{0,0};
            if(!(prim>>4&1))placed=false; // Untextured.
            else if(prim>>8&1) { // UV, in 1/16 texels
                if(has_uv)place={float(uv&0x3FFF)/32,float(uv>>16&0x3FFF)/32};else placed=false;
            } else {
                place={s/rq*128,t/rq*128};
                if(!has_st || !std::isfinite(place.u) || !std::isfinite(place.v))placed=false;
            }
            p.places.push_back(place);
        };
        // ST, RGBAQ's Q and UV as a 64-bit value (A+D, REGLIST).
        const auto coordinate=[&](unsigned reg,std::uint32_t low,std::uint32_t high) {
            if(reg==0x01) {rq=asFloat(high);tint.rgba=low;}
            else if(reg==0x02) {s=asFloat(low);t=asFloat(high);has_st=true;}
            else if(reg==0x03) {uv=low;has_uv=true;}
        };
        if(flg==0) { // PACKED
            const std::size_t size=std::size_t(nloop)*nreg*4;
            if(size>end-at)return;
            for(std::size_t q=at,n=0;q<at+size;q+=4,n=n+1==nreg?0:n+1) {
                unsigned reg=regs[n];
                std::uint64_t value=w[q]|std::uint64_t(w[q+1])<<32;
                bool wide=false;
                if(reg==0x0E) {reg=w[q+2]&0xFF;wide=true;} // A+D: the register in the high half.
                if(reg==0x00)prim=wide?value&0x7FF:w[q]&0x7FF;
                else if(reg==0x06 || reg==0x07)tex0=value;
                else if(isXyz(reg))vertex(q,reg,wide);
                else if(wide) {coordinate(reg,w[q],w[q+1]);if(reg==0x01) {tint.at=std::uint32_t(q);tint.form=Tint::Word;}}
                else if(reg==0x01)tint={(w[q]&255)|(w[q+1]&255)<<8|(w[q+2]&255)<<16|(w[q+3]&255)<<24,std::uint32_t(q),Tint::Packed};
                else if(reg==0x02) {s=asFloat(w[q]);t=asFloat(w[q+1]);rq=asFloat(w[q+2]);has_st=true;} // Packed ST carries Q.
                else if(reg==0x03) {uv=(w[q]&0x3FFF)|(w[q+1]&0x3FFF)<<16;has_uv=true;}
            }
            at+=size;
        } else if(flg==1) { // REGLIST: 64-bit values
            const std::size_t count=std::size_t(nloop)*nreg,size=(count*2+3)/4*4;
            if(size>end-at)return;
            for(std::size_t q=at,n=0;q<at+count*2;q+=2,n=n+1==nreg?0:n+1) {
                const unsigned reg=regs[n];
                if(reg==0x00)prim=w[q]&0x7FF;
                else if(reg==0x06 || reg==0x07)tex0=w[q]|std::uint64_t(w[q+1])<<32;
                else if(isXyz(reg))vertex(q,reg,true);
                else {coordinate(reg,w[q],w[q+1]);if(reg==0x01) {tint.at=std::uint32_t(q);tint.form=Tint::Word;}}
            }
            at+=size;
        } else { // IMAGE
            const std::size_t size=std::size_t(nloop)*4;
            if(size>end-at)return;
            at+=size;
        }
        if(p.vertices.size()>first)p.units.push_back({key,first,p.vertices.size()-first,false,placed,loose,colour,tinted,flat});
    }
}

void write(std::uint32_t* out,const Vertex& v,const Position& p) {
    const auto x=std::uint32_t(p.x)&0xFFFF,y=std::uint32_t(p.y)&0xFFFF;
    if(v.wide) {
        out[v.at]=x|y<<16;
        out[v.at+1]=v.fog?(out[v.at+1]&0xFF000000u)|(std::uint32_t(p.z)&0xFFFFFF):std::uint32_t(p.z);
    } else {
        out[v.at]=(out[v.at]&0xFFFF0000u)|x;
        out[v.at+1]=(out[v.at+1]&0xFFFF0000u)|y;
        out[v.at+2]=v.fog?(out[v.at+2]&0xF000000Fu)|(std::uint32_t(p.z)&0xFFFFFF)<<4:std::uint32_t(p.z);
    }
}
// A vertex's colour between the two frames'. A channel that changes by more than half of full strength (128) is a flash
// the game means: left as the newer frame has it.
void writeTint(std::uint32_t* out,const Tint& now,std::uint32_t older,float t) {
    if(now.form==Tint::None || now.rgba==older)return;
    std::uint32_t mixed=0;
    for(unsigned c=0;c<32;c+=8) {
        const int from=int(older>>c&255),to=int(now.rgba>>c&255);
        if(std::abs(to-from)>64)return;
        mixed|=std::uint32_t(to-int(std::lround((1-t)*float(to-from))))<<c;
    }
    if(now.form==Tint::Word)out[now.at]=mixed;
    else for(unsigned c=0;c<4;++c)out[now.at+c]=(out[now.at+c]&~255u)|(mixed>>(8*c)&255);
}
std::int64_t between(std::int64_t older,std::int64_t newer,float t) {return newer-std::llround(double(1-t)*double(newer-older));}

// Sorts corners by position, those at one position staying in order (vertex order): by 11 bits at a time from the lowest.
void sortCorners(std::vector<std::uint64_t>& corners,std::vector<std::uint64_t>& other) {
    std::array<std::array<std::uint32_t,2048>,3> starts{};
    for(const auto k:corners)for(unsigned pass=0;pass<3;++pass)++starts[pass][k>>(32+11*pass)&2047];
    other.resize(corners.size());
    for(unsigned pass=0;pass<3;++pass) {
        std::uint32_t at=0;
        for(auto& n:starts[pass]) {const auto here=n;n=at;at+=here;}
        for(const auto k:corners)other[starts[pass][k>>(32+11*pass)&2047]++]=k;
        corners.swap(other);
    }
}
std::size_t cornerVertex(std::uint64_t corner) {return std::size_t(corner&0xFFFFFFFF);}

// A block's identity: its opening GIF tag without its loop count, and when that tag writes A+D, the first
// register it writes; not its length or data.
std::vector<std::uint64_t> keys(std::span<const std::uint32_t> w,const std::vector<Vif1Unpack>& blocks) {
    std::vector<std::uint64_t> k;k.reserve(blocks.size());
    for(const auto& b:blocks) {
        std::uint64_t h=0;
        for(std::size_t n=0;n<std::min<std::size_t>(b.words,4);++n)h=mix(h,n==0?w[b.start]&~0x7FFFu:w[b.start+n]);
        if(b.words>=8 && (w[b.start+1]>>26&3)==0 && (w[b.start+2]&15)==0x0E)h=mix(h,w[b.start+6]&0xFF);
        k.push_back(h);
    }
    return k;
}
}

namespace {
using Matrix=std::array<double,16>; // Row vectors: p * M.
Matrix times(const Matrix& a,const Matrix& b) {
    Matrix m{};
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)for(int k=0;k<4;++k)m[r*4+c]+=a[r*4+k]*b[k*4+c];
    return m;
}
std::optional<Matrix> inverse(const std::array<float,16>& from) {
    // Gauss-Jordan with row pivoting.
    double w[4][8]{};
    for(int r=0;r<4;++r) {for(int c=0;c<4;++c)w[r][c]=from[r*4+c];w[r][4+r]=1;}
    for(int c=0;c<4;++c) {
        int pivot=c;
        for(int r=c+1;r<4;++r)if(std::abs(w[r][c])>std::abs(w[pivot][c]))pivot=r;
        if(!(std::abs(w[pivot][c])>1e-12))return std::nullopt;
        if(pivot!=c)std::swap_ranges(w[c],w[c]+8,w[pivot]);
        const double d=w[c][c];
        for(double& v:w[c])v/=d;
        for(int r=0;r<4;++r)if(r!=c) {const double f=w[r][c];for(int k=0;k<8;++k)w[r][k]-=f*w[c][k];}
    }
    Matrix m;
    for(int r=0;r<4;++r)for(int c=0;c<4;++c)m[r*4+c]=w[r][4+c];
    return m;
}
// From the newer frame's screen to the older one's and to the in-between one's, for what stands still in the world.
struct Reprojection {std::size_t at;Matrix older,between;};
// A GS position (1/16 pixels) so taken, held inside the GS's range; false where it falls behind the camera. (Rounded by
// a cast: llround, a call each, took half the time.)
bool reproject(const Matrix& m,const Position& p,Position& out) {
    const double x=double(p.x)*(1.0/16),y=double(p.y)*(1.0/16),z=double(p.z);
    const double w=x*m[3]+y*m[7]+z*m[11]+m[15];
    if(!(w>1e-6))return false;
    const double by=1/w;
    const auto held=[](double v,double most){return v>0?(v<most?v:most):0.0;};
    out.x=std::int32_t(held((x*m[0]+y*m[4]+z*m[8]+m[12])*by*16,65535.0)+0.5);
    out.y=std::int32_t(held((x*m[1]+y*m[5]+z*m[9]+m[13])*by*16,65535.0)+0.5);
    out.z=std::int64_t(held((x*m[2]+y*m[6]+z*m[10]+m[14])*by,16777215.0)+0.5);
    return true;
}
// The game cuts the sky's and the ground's polygons just outside the frame (512 x 448 about 2048, 2048): at x -29.75 and
// 541.69, y -26 and 473.94. A corner on such a line is where the cut was, not a point of the world: it stays on it. Moved
// with the camera the cut came into the frame, a strip without sky along the top for one picture (the user, 2026-12-21: 23
// pictures of the benchmark's first fight).
bool cutAcross(const Position& p) {
    constexpr std::int32_t left=(2048-256)*16-476,right=(2048-256)*16+8667;
    return std::abs(p.x-left)<=1 || std::abs(p.x-right)<=1;
}
bool cutDown(const Position& p) {
    constexpr std::int32_t top=(2048-224)*16-416,bottom=(2048-224)*16+7583;
    return std::abs(p.y-top)<=1 || std::abs(p.y-bottom)<=1;
}
void holdClipped(const Position& now,Position& p) {
    if(cutAcross(now))p.x=now.x;
    if(cutDown(now))p.y=now.y;
}
}

std::size_t blendGsPackets(Vif1Overlay& out,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                           const std::vector<Vif1Unpack>* older_blocks,const std::vector<Vif1Unpack>* newer_blocks,
                           const std::vector<GsPacketCamera>* cameras,float max_pixels) {
    if(t>=1)return 0;
    std::optional<Vif1Walk> walked_older,walked_newer;
    if(!older_blocks && (walked_older=walkVif1(older)))older_blocks=&walked_older->directs;
    if(!newer_blocks && (walked_newer=walkVif1(newer)))newer_blocks=&walked_newer->directs;
    const auto* a=older_blocks;const auto* b=newer_blocks;
    if(!a || !b || a->empty() || b->empty())return 0;
    const auto pairs=alignSequences(keys(older,*a),keys(newer,*b),1024);
    if(!pairs)return 0;
    const std::int64_t limit=std::int64_t(max_pixels*16);
    std::vector<Reprojection> views;
    if(cameras)for(const auto& c:*cameras) {
        const auto back=inverse(c.newer);
        if(!back)continue;
        Matrix from,to;std::copy(c.older.begin(),c.older.end(),from.begin());std::copy(c.blend.begin(),c.blend.end(),to.begin());
        views.push_back({c.at,times(*back,from),times(*back,to)});
    }
    std::sort(views.begin(),views.end(),[](const Reprojection& p,const Reprojection& q){return p.at<q.at;});
    // The camera in force at a place in the newer list: the last one before it.
    const auto viewAt=[&](std::size_t start) -> const Reprojection* {
        const auto next=std::upper_bound(views.begin(),views.end(),start,[](std::size_t s,const Reprojection& v){return s<v.at;});
        return views.empty()?nullptr:next==views.begin()?&views.front():&*(next-1);
    };
    // Every unit of the newer list's changed or unpaired blocks: its vertices, and where a partner was found, the
    // partner's positions (from), in the same order. Kept per thread from picture to picture.
    // paired: 0 none, 1 the nearest of its kind, 2 at its texture place, 3 where the camera puts what stands still in the
    // world (fixed), or at the same place on the screen. drifts: no partner, of a kind that keeps to the world. corner: its
    // partner is not where the world has it, but one of its vertices is (a polygon clipped anew). block: the newer list's DIRECT block it is in.
    // outvoted: its partner disagrees with its mesh (below).
    struct Moving {std::size_t first,count;int paired;std::size_t block;bool tinted;bool fixed=false,drifts=false,corner=false,outvoted=false,flat=false;};
    struct Scratch {
        Parsed pa,pb;
        struct Keyed {std::uint64_t key;std::int32_t x,y;std::uint32_t unit;}; // An older unit, its first vertex's place.
        std::vector<Keyed> keyed;std::vector<std::pair<std::uint32_t,std::uint32_t>> range; // sorted; each newer unit's kind in it
        std::vector<std::size_t> partner;std::vector<int> how;                  // each newer unit's older unit, and how found
        std::vector<Position> old_place;std::vector<char> fixed,drifts,in_world,seen; // Vertices' places in the older frame if they stand still (seen: in front of it); units'.
        struct Found {std::int64_t distance;std::size_t unit,older;bool world;};
        struct Lost {std::size_t unit,begin,end;}; // A kind without its like in the other frame: its first unit, its place in kinds or keyed.
        std::vector<Lost> lost,gone;std::vector<char> named;
        std::vector<Found> found;std::vector<std::pair<std::uint64_t,std::size_t>> kinds;std::vector<std::int64_t> own;
        std::vector<std::uint64_t> corners,corners_other;                                     // position << 32 | vertex
        std::vector<Moving> units;std::vector<Vertex> vertices;std::vector<Position> from,now,shift;std::vector<Total> sum;
        std::vector<Tint> tints;std::vector<std::uint32_t> tint_from; // Vertices' colours, and their partners'.
        std::vector<std::pair<std::uint64_t,std::uint32_t>> colours,old_colours; // A kind's units by colour.
        std::vector<std::size_t> group,owner;std::vector<std::int64_t> mesh_count,mesh_units,mesh_fixed;std::vector<char> known,has_partner,placed_mesh,whole_mesh;
    };
    thread_local Scratch s;
    auto& [pa,pb,keyed,range,partner,how,old_place,fixed,drifts,in_world,seen,lost,gone,named,found,kinds,own,corners,corners_other,units,vertices,from,now,shift,sum,tints,tint_from,colours,old_colours,group,owner,mesh_count,mesh_units,mesh_fixed,known,has_partner,placed_mesh,whole_mesh]=s;
    units.clear();vertices.clear();from.clear();tints.clear();tint_from.clear();
    const auto add=[&](const Unit& unit,const Unit* older_unit,int paired,std::size_t block,bool stands=false,bool drifting=false,bool corner=false) {
        units.push_back({vertices.size(),unit.count,paired,block,unit.tinted && older_unit,stands,drifting,corner,false,unit.flat});
        for(std::size_t n=0;n<unit.count;++n) {
            vertices.push_back(pb.vertices[unit.first+n]);
            from.push_back(older_unit?read(older,pa.vertices[older_unit->first+n]):Position{});
            tints.push_back(pb.tints[unit.first+n]);
            tint_from.push_back(older_unit?pa.tints[older_unit->first+n].rgba:0);
        }
    };
    has_partner.assign(b->size(),0);
    for(const auto& [i,j]:*pairs) {
        has_partner[j]=1;
        const auto& x=(*a)[i];const auto& y=(*b)[j];
        if(x.words==y.words && std::memcmp(older.data()+x.start,newer.data()+y.start,x.words*4)==0)continue;
        parse(older,x.start,x.words,pa);parse(newer,y.start,y.words,pb);
        keyed.clear();
        for(std::size_t u=0;u<pa.units.size();++u) {const auto& p=pa.positions[pa.units[u].first];keyed.push_back({pa.units[u].key,p.x,p.y,std::uint32_t(u)});}
        std::sort(keyed.begin(),keyed.end(),[](const Scratch::Keyed& p,const Scratch::Keyed& q){return p.key!=q.key?p.key<q.key:p.x!=q.x?p.x<q.x:p.unit<q.unit;});
        const std::size_t many=pb.units.size();
        // The newer units by kind, and each kind's older units.
        kinds.clear();
        for(std::size_t n=0;n<many;++n)kinds.emplace_back(pb.units[n].key,n);
        std::sort(kinds.begin(),kinds.end());
        range.resize(many);
        for(std::size_t r=0,k=0;r<many;) {
            const auto key=kinds[r].first;
            while(k<keyed.size() && keyed[k].key<key)++k;
            const auto from_k=std::uint32_t(k);
            while(k<keyed.size() && keyed[k].key==key)++k;
            for(;r<many && kinds[r].first==key;++r)range[kinds[r].second]={from_k,std::uint32_t(k)};
        }
        // A kind the older frame has not may be one it has with the texture elsewhere in GS memory (a super attack's glow,
        // 1,000 triangles in two layers, lost every partner when its textures were loaded to another place): it takes the
        // first kind alike but for the addresses that the newer frame has not, with about as many units. Of eight units and
        // more: a backdrop's polygons, one of a kind, differ by the address alone and are different pictures.
        lost.clear();
        for(std::size_t r=0;r<many;) {
            std::size_t e=r;while(e<many && kinds[e].first==kinds[r].first)++e;
            if(const auto [lo,hi]=range[kinds[r].second];lo==hi && e-r>=8)lost.push_back({kinds[r].second,r,e}); // Its first unit: kinds are sorted.
            r=e;
        }
        if(!lost.empty()) {
            std::sort(lost.begin(),lost.end(),[](const Scratch::Lost& p,const Scratch::Lost& q){return p.unit<q.unit;});
            gone.clear();
            for(std::size_t k=0;k<keyed.size();) {
                std::size_t e=k,least=SIZE_MAX;
                for(;e<keyed.size() && keyed[e].key==keyed[k].key;++e)least=std::min<std::size_t>(least,keyed[e].unit);
                const auto at=std::lower_bound(kinds.begin(),kinds.end(),std::pair<std::uint64_t,std::size_t>{keyed[k].key,0});
                if(at==kinds.end() || at->first!=keyed[k].key)gone.push_back({least,k,e});
                k=e;
            }
            std::sort(gone.begin(),gone.end(),[](const Scratch::Lost& p,const Scratch::Lost& q){return p.unit<q.unit;});
            for(const auto& l:lost)for(auto& g:gone) {
                const std::size_t now_many=l.end-l.begin,then_many=g.end-g.begin;
                if(!then_many || pa.units[g.unit].loose!=pb.units[l.unit].loose || std::max(now_many,then_many)-std::min(now_many,then_many)>then_many/4)continue;
                for(std::size_t r=l.begin;r<l.end;++r)range[kinds[r].second]={std::uint32_t(g.begin),std::uint32_t(g.end)};
                g.begin=g.end;break;
            }
        }
        partner.assign(many,SIZE_MAX);how.assign(many,0);fixed.assign(many,0);drifts.assign(many,0);in_world.assign(many,0);seen.assign(many,0);
        own.assign(many,0);
        const Reprojection* view=viewAt(y.start);
        old_place.resize(pb.positions.size());
        // The HUD is not in the world: a ki gauge filling by a pixel lay within a pixel of where the camera would have had it,
        // went through the in-between camera and lost its top row in every other picture (the user, 2026-12-21).
        if(view)for(std::size_t n=0;n<many;++n) {
            if(pb.units[n].flat)continue;
            seen[n]=1;
            for(std::size_t v=pb.units[n].first;v<pb.units[n].first+pb.units[n].count;++v) {
                if(!reproject(view->older,pb.positions[v],old_place[v]))seen[n]=0;
            }
        }
        // The nearest unused candidate to a unit whose vertices are expected at `q0`: the one whose farthest vertex is
        // least far, the first in (x, unit) order among equals, every vertex within `reach`. Its first vertex is within
        // that across; candidates are taken outward from the unit's x, and a side ends where that x alone is farther than
        // the best found (a glow's layer holds about 1,700 triangles of one kind in a block: tried in x order through
        // the limit's whole width, about 236 each, 8.5 ms a frame; fight 3 of the user's recorded fights, 2026-12-21).
        const auto nearest=[&](std::size_t n,const Position* q0,bool by_place,std::int64_t reach,std::int64_t& distance_out) {
            const auto& unit=pb.units[n];
            const std::int64_t at=q0->x;
            const auto* lo=keyed.data()+range[n].first;const auto* hi=keyed.data()+range[n].second;
            const auto* mid=std::lower_bound(lo,hi,at,[](const Scratch::Keyed& k,std::int64_t x){return k.x<x;});
            std::size_t best=SIZE_MAX;std::int64_t best_distance=0,best_x=0;
            const auto& corner0=pb.positions[unit.first];
            const auto consider=[&](const Scratch::Keyed& c) {
                // Its first vertex alone farther down than the best (or the reach): the most common, before all else.
                if(c.y!=corner0.y && std::abs(std::int64_t(q0->y)-c.y)>(best==SIZE_MAX?reach:best_distance))return;
                const std::size_t index=c.unit;
                const auto& candidate=pa.units[index];
                if(candidate.used || candidate.count!=unit.count)return;
                if(by_place) {
                    if(!candidate.placed)return;
                    for(std::size_t v=0;v<unit.count;++v) {
                        const Place &e=pb.places[unit.first+v],&f=pa.places[candidate.first+v];
                        if(!(std::abs(e.u-f.u)<=1 && std::abs(e.v-f.v)<=1))return;
                    }
                }
                // Every vertex within reach, and all moving alike (a quarter of the limit around the first move):
                // a polygon the game clips anew each frame (the sky) has its corners on other edges. A coordinate
                // the same in both frames is held by the edge the game clips to (the destroyed Namek's backdrop:
                // triangles cut at its guard band, x 541.69 and -29.75, y -26, the other corners moving 34 pixels)
                // and is not compared: counted, it left the whole backdrop at the newer frame's place, and the
                // lava behind it showed through where neither frame has it (2026-11-11).
                const Position* p=&pa.positions[candidate.first];const Position* now_at=&pb.positions[unit.first];
                std::int64_t distance=0,dx0=0,dy0=0;
                bool alike=true,moved_x=false,moved_y=false;
                for(std::size_t v=0;v<unit.count && alike;++v) {
                    const std::int64_t dx=now_at[v].x==p[v].x?0:q0[v].x-p[v].x,dy=now_at[v].y==p[v].y?0:q0[v].y-p[v].y;
                    if(dx && !moved_x) {dx0=dx;moved_x=true;}
                    if(dy && !moved_y) {dy0=dy;moved_y=true;}
                    const std::int64_t far=std::max(std::abs(dx),std::abs(dy));
                    if(far>distance)distance=far;
                    // Also at its texture place: sparks share one sprite's place (tried without, 2026-12-21: a hit's
                    // spark took another's).
                    alike=distance<=(best==SIZE_MAX?reach:best_distance) && (!dx || std::abs(dx-dx0)<=limit/4) && (!dy || std::abs(dy-dy0)<=limit/4);
                }
                const std::int64_t cx=c.x;
                if(alike && (best==SIZE_MAX || distance<best_distance || (distance==best_distance && (cx<best_x || (cx==best_x && index<best)))))
                    {best=index;best_distance=distance;best_x=cx;}
            };
            for(auto left=mid,right=mid;left!=lo || right!=hi;) {
                const bool take_left=left!=lo && (right==hi || at-(left-1)->x<=right->x-at);
                const std::int64_t across=take_left?at-(left-1)->x:right->x-at;
                if(across>(best==SIZE_MAX?reach:best_distance))break; // Every candidate left is at least that far.
                if(take_left)consider(*--left);else consider(*right++);
            }
            distance_out=best_distance;
            return best;
        };
        const auto take=[&](std::size_t n,std::size_t with,int by){pa.units[with].used=true;partner[n]=with;how[n]=by;};
        // First what is where it was on the screen (the HUD), then what stands still in the world: its older unit is
        // where the older camera puts it, within a pixel.
        if(view)for(int pass=0;pass<2;++pass)for(std::size_t n=0;n<many;++n) {
            if(partner[n]!=SIZE_MAX || (pass==1 && !seen[n]))continue;
            std::int64_t distance=0;
            const auto with=nearest(n,(pass==0?pb.positions:old_place).data()+pb.units[n].first,false,pass==0?0:16,distance);
            if(with!=SIZE_MAX) {take(n,with,3);fixed[n]=in_world[n]=pass==1;}
        }
        // Then by name: the pieces of a super attack's debris each keep a colour of their own while they fly and tumble. In a
        // kind of eight units and more, a colour one unit has in each frame pairs the two, however the piece turned; when
        // that pairs half the kind, its units without such a partner are new ones and take no other's. (By nearness, one in
        // seven had none, the largest among them, and others took a neighbour's.)
        named.assign(many,0);
        for(std::size_t r=0;r<many;) {
            std::size_t e=r;while(e<many && kinds[e].first==kinds[r].first)++e;
            const auto [lo,hi]=range[kinds[r].second];
            bool open=false; // Whether a unit still has no partner.
            for(std::size_t k=r;k<e && !open;++k)open=partner[kinds[k].second]==SIZE_MAX;
            if(open && e-r>=8 && hi-lo>=8) {
                colours.clear();old_colours.clear();
                for(std::size_t k=r;k<e;++k)if(const auto c=pb.units[kinds[k].second].colour)colours.emplace_back(c,std::uint32_t(kinds[k].second));
                for(std::size_t k=lo;k<hi;++k)if(const auto c=pa.units[keyed[k].unit].colour)old_colours.emplace_back(c,keyed[k].unit);
                std::sort(colours.begin(),colours.end());std::sort(old_colours.begin(),old_colours.end());
                const auto alone=[](const auto& v,std::size_t n){return (!n || v[n-1].first!=v[n].first) && (n+1==v.size() || v[n+1].first!=v[n].first);};
                std::size_t both=0;
                for(int pass=0;pass<2;++pass) {
                    for(std::size_t p=0,q=0;p<colours.size() && q<old_colours.size();) {
                        if(colours[p].first!=old_colours[q].first) {colours[p].first<old_colours[q].first?++p:++q;continue;}
                        if(alone(colours,p) && alone(old_colours,q)) {
                            const auto n=colours[p].second,o=old_colours[q].second;
                            const auto& unit=pb.units[n];const auto& other=pa.units[o];
                            if(pass==0)++both;
                            else if(partner[n]==SIZE_MAX && !other.used && other.count==unit.count) {
                                std::int64_t far=0;
                                for(std::size_t v=0;v<unit.count;++v) {
                                    const auto &a0=pa.positions[other.first+v],&b0=pb.positions[unit.first+v];
                                    far=std::max<std::int64_t>({far,std::abs(b0.x-a0.x),std::abs(b0.y-a0.y)});
                                }
                                if(far<=limit)take(n,o,1);
                            }
                        }
                        ++p;++q;
                    }
                    if(both*2<std::min(e-r,std::size_t(hi-lo)))break;
                    if(pass==1)for(std::size_t k=r;k<e;++k)named[kinds[k].second]=1;
                }
            }
            r=e;
        }
        // Then the nearest alike unit at the same place on its texture, and for the rest the nearest alike unit of its
        // kind, over the screen or in the world, whichever is nearer; the nearest pairs first, so that none takes
        // another's partner. (The lava of the destroyed Namek, 2026-12-21: about 900 decals, sparks and lava triangles a
        // frame in one block, dense; by nearness alone 40% took a neighbour when the camera moved more than half their
        // spacing.)
        for(int pass=0;pass<2;++pass) {
            const bool by_place=pass==0;
            const auto find=[&](std::size_t n) -> std::optional<Scratch::Found> {
                std::int64_t near=0,far=0;
                auto with=nearest(n,&pb.positions[pb.units[n].first],by_place,limit,near);bool world=false;
                if(view && seen[n])
                    if(const auto other=nearest(n,&old_place[pb.units[n].first],by_place,with==SIZE_MAX?limit:near,far);other!=SIZE_MAX && (with==SIZE_MAX || far<near))
                        {with=other;near=far;world=true;}
                if(with==SIZE_MAX)return std::nullopt;
                return Scratch::Found{near,n,with,world};
            };
            const auto later=[](const Scratch::Found& p,const Scratch::Found& q){return std::tie(p.distance,p.unit)>std::tie(q.distance,q.unit);};
            found.clear();
            for(std::size_t n=0;n<many;++n)if(partner[n]==SIZE_MAX && !named[n] && (!by_place || pb.units[n].placed))if(const auto f=find(n))found.push_back(*f);
            std::make_heap(found.begin(),found.end(),later);
            while(!found.empty()) {
                std::pop_heap(found.begin(),found.end(),later);
                const auto f=found.back();found.pop_back();
                if(pa.units[f.older].used) { // Taken by a nearer one: its next.
                    if(const auto again=find(f.unit)) {found.push_back(*again);std::push_heap(found.begin(),found.end(),later);}
                    continue;
                }
                take(f.unit,f.older,by_place?2:1);own[f.unit]=f.distance;in_world[f.unit]=f.world;
            }
        }
        // By kind: a partner much farther off than is usual for it (four times the middle distance and 16 pixels) is another
        // piece (a lava fountain's new top segment took the next fountain's, 90 pixels away; a puff of dust that
        // appears took one that went); and whether the kind keeps to the world.
        if(view) {
            std::vector<std::int64_t> distances;
            for(std::size_t r=0;r<kinds.size();) {
                if(named[kinds[r].second]) {const auto key=kinds[r].first;while(r<kinds.size() && kinds[r].first==key)++r;continue;}
                std::size_t e=r,world=0;distances.clear();
                for(;e<kinds.size() && kinds[e].first==kinds[r].first;++e)
                    if(const auto n=kinds[e].second;partner[n]!=SIZE_MAX) {distances.push_back(own[n]);world+=std::size_t(in_world[n]);}
                if(!distances.empty()) {
                    const auto middle=distances.begin()+std::ptrdiff_t((distances.size()-1)/2);
                    std::nth_element(distances.begin(),middle,distances.end());
                    const std::int64_t most=*middle*4+16*16;
                    const bool keeps=world*3>=distances.size()*2;
                    for(std::size_t k=r;k<e;++k) {
                        const auto n=kinds[k].second;
                        if(partner[n]!=SIZE_MAX && own[n]>most) {partner[n]=SIZE_MAX;how[n]=0;}
                        if(partner[n]==SIZE_MAX && keeps && seen[n])drifts[n]=1;
                    }
                }
                r=e;
            }
        }
        const auto corner=[&](std::size_t n) {
            if(fixed[n] || !seen[n] || partner[n]==SIZE_MAX)return false;
            for(std::size_t v=0;v<pb.units[n].count;++v) {
                const Position &p=old_place[pb.units[n].first+v],&q=pa.positions[pa.units[partner[n]].first+v];
                if(std::abs(p.x-q.x)<=16 && std::abs(p.y-q.y)<=16)return true;
            }
            return false;
        };
        for(std::size_t n=0;n<pb.units.size();++n)add(pb.units[n],partner[n]!=SIZE_MAX?&pa.units[partner[n]]:nullptr,how[n],j,fixed[n],drifts[n],corner(n));
    }
    for(std::size_t j=0;j<b->size();++j)if(!has_partner[j]) {
        parse(newer,(*b)[j].start,(*b)[j].words,pb);
        for(const auto& unit:pb.units)add(unit,nullptr,0,j);
    }
    // Units that share a vertex position anywhere in the list (a mesh, as the sky's polygons the game tiles, each in a
    // block of its own) move as one: a shared position moves as the first unit's vertex there paired at its texture
    // place, else the first paired as the nearest of its kind (on a mesh clipped anew, that may be another), a vertex no
    // paired unit has as the mean of its unit's others or else of its mesh's, and a mesh with no paired unit not at
    // all. Left as it is, a polygon the game clips anew (no partner) beside blended ones opens a crack; and when its
    // whole mesh was left (the rule before 2026-12-21), the destroyed Namek's lava plane, under the ground and shown
    // only where in front of it, stayed at the newer frame's place while the ground moved halfway: lava in bands.
    const std::size_t count=vertices.size();
    group.resize(units.size());
    for(std::size_t u=0;u<units.size();++u)group[u]=u;
    const auto root=[&](std::size_t u){while(group[u]!=u)u=group[u]=group[group[u]];return u;};
    now.resize(count);
    owner.resize(count); // each vertex's unit
    corners.clear();
    for(std::size_t u=0;u<units.size();++u)for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n) {
        now[n]=read(newer,vertices[n]);owner[n]=u;
        corners.push_back((std::uint64_t(now[n].x)|std::uint64_t(now[n].y)<<16)<<32|n);
    }
    sortCorners(corners,corners_other);
    // Where paired units share a position they should come from one older position too. One that came from another
    // than the most (counting a unit paired at its texture place twice) took another polygon (the lava plane's tiles
    // repeat their texture places 175 pixels apart): it loses its partner and moves with its mesh.
    const auto from_at=[&](std::size_t n){return std::uint64_t(from[n].x)|std::uint64_t(from[n].y)<<16;};
    for(std::size_t r=0;r<corners.size();) {
        std::size_t e=r;
        // Whatever covers a corner of the frame the game cuts to has a vertex there: that joins no mesh. (A super attack's
        // flash over the whole screen joined the sky, went with it through the in-between camera and, close to it, off the
        // screen: one picture without the light, 2026-12-21.)
        const auto& place=now[cornerVertex(corners[r])];
        const bool joins=!(cutAcross(place) && cutDown(place));
        std::array<std::size_t,2> first{SIZE_MAX,SIZE_MAX}; // The first unit here, in the world and on the screen: the two never join.
        while(e<corners.size() && corners[e]>>32==corners[r]>>32) {
            const std::size_t u=owner[cornerVertex(corners[e])];
            auto& with=first[units[u].flat];
            if(with==SIZE_MAX)with=u;
            else if(joins)group[root(u)]=root(with);
            ++e;
        }
        if(e-r>1) {
            std::uint64_t most=0;int most_votes=0;
            for(std::size_t k=r;k<e;++k) {
                if(!units[owner[cornerVertex(corners[k])]].paired)continue;
                int votes=0;
                for(std::size_t l=r;l<e;++l)if(units[owner[cornerVertex(corners[l])]].paired && from_at(cornerVertex(corners[l]))==from_at(cornerVertex(corners[k])))
                    votes+=units[owner[cornerVertex(corners[l])]].paired;
                if(votes>most_votes) {most=from_at(cornerVertex(corners[k]));most_votes=votes;}
            }
            for(std::size_t k=r;k<e;++k) {
                auto& unit=units[owner[cornerVertex(corners[k])]];
                if(!unit.paired || from_at(cornerVertex(corners[k]))==most)continue;
                int votes=0;
                for(std::size_t l=r;l<e;++l)if(units[owner[cornerVertex(corners[l])]].paired && from_at(cornerVertex(corners[l]))==from_at(cornerVertex(corners[k])))
                    votes+=units[owner[cornerVertex(corners[l])]].paired;
                if(votes<most_votes)unit.outvoted=true;
            }
        }
        r=e;
    }
    shift.assign(count,Position{});known.assign(count,0);
    for(std::size_t r=0;r<corners.size();) {
        std::size_t e=r;std::size_t source=SIZE_MAX;int trust=0;
        for(;e<corners.size() && corners[e]>>32==corners[r]>>32;++e) {
            const auto& unit=units[owner[cornerVertex(corners[e])]];
            if(!unit.outvoted && unit.paired>trust) {source=cornerVertex(corners[e]);trust=unit.paired;}
        }
        if(source!=SIZE_MAX) {
            const Position d{from[source].x-now[source].x,from[source].y-now[source].y,from[source].z-now[source].z};
            for(std::size_t k=r;k<e;++k) {shift[cornerVertex(corners[k])]=d;known[cornerVertex(corners[k])]=1;}
        }
        r=e;
    }
    // Per mesh (at its root unit): the sum of its known shifts and their count; and its units with a partner the
    // vote kept against those without. A mesh moves when at least half its units have one: across a camera cut a
    // few chance partners would carry a whole mesh (the destroyed Namek's lava plane) somewhere neither frame has it.
    sum.assign(units.size(),Total{});mesh_count.assign(units.size(),0);mesh_units.assign(units.size(),0);
    for(std::size_t n=0;n<count;++n)if(known[n]) {
        auto& m=sum[root(owner[n])];m.x+=shift[n].x;m.y+=shift[n].y;m.z+=shift[n].z;++mesh_count[root(owner[n])];
    }
    // A mesh with a unit paired at its texture place (geometry the game projects again) may move with units left
    // without a partner; one paired by nearness alone (effects, whose texture places change) moves only whole: a hit's
    // sparks carried by half their mesh landed where neither frame has them.
    for(std::size_t u=0;u<units.size();++u)mesh_units[root(u)]+=units[u].paired && !units[u].outvoted?1:-1;
    placed_mesh.assign(units.size(),0);whole_mesh.assign(units.size(),1);
    for(std::size_t u=0;u<units.size();++u) {
        if(units[u].paired==2 && !units[u].outvoted)placed_mesh[root(u)]=1;
        if(!units[u].paired || units[u].outvoted)whole_mesh[root(u)]=0;
    }
    // A mesh whose units mostly stand still in the world goes through the in-between camera whole, as does a unit without a
    // partner of a kind that keeps to the world. Units without a partner, and polygons only clipped anew, have no say: the
    // sky's polygons are each in a block of their own, and one more of them left most without a partner and the whole
    // sky at the newer frame's place (the destroyed Namek, 2026-12-21).
    mesh_fixed.assign(units.size(),-1);
    for(std::size_t u=0;u<units.size();++u) {
        auto& votes=mesh_fixed[root(u)];
        if(units[u].fixed || units[u].drifts)votes+=2;
        else if(units[u].paired && !units[u].corner)votes-=2;
    }
    std::size_t blended=0;
    for(std::size_t u=0;u<units.size();++u) {
        const std::size_t m=root(u);
        const auto tint=[&](std::uint32_t* words) {
            if(units[u].tinted && !units[u].outvoted)for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n)writeTint(words,tints[n],tint_from[n],t);
        };
        if(mesh_fixed[m]>=0)if(const auto* view=viewAt((*b)[units[u].block].start)) {
            auto* words=out.touch((*b)[units[u].block]);
            for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n)
                if(Position p;reproject(view->between,now[n],p)) {holdClipped(now[n],p);write(words,vertices[n],p);}
            tint(words);
            blended+=units[u].count;
            continue;
        }
        if(!mesh_count[m] || mesh_units[m]<0 || (!placed_mesh[m] && !whole_mesh[m]))continue;
        Total mean;std::int64_t own=0;
        for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n)
            if(known[n]) {mean.x+=shift[n].x;mean.y+=shift[n].y;mean.z+=shift[n].z;++own;}
        if(!own) {mean=sum[m];own=mesh_count[m];}
        const Position rest{std::int32_t(mean.x/own),std::int32_t(mean.y/own),mean.z/own};
        auto* words=out.touch((*b)[units[u].block]);
        for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n) {
            const Position q=now[n],d=known[n]?shift[n]:rest;
            write(words,vertices[n],{std::int32_t(between(q.x+d.x,q.x,t)),std::int32_t(between(q.y+d.y,q.y,t)),between(q.z+d.z,q.z,t)});
        }
        tint(words);
        blended+=units[u].count;
    }
    return blended;
}
