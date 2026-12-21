#include "vu/vif1_blend.h"
#include "vu/gs_packet_blend.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <tuple>

namespace {
std::uint64_t mixHash(std::uint64_t h,std::uint64_t v) {
    h^=v+0x9E3779B97F4A7C15ull+(h<<6)+(h>>2);
    h^=h>>31;h*=0xBF58476D1CE4E5B9ull;h^=h>>29;
    return h;
}
std::uint64_t hashWords(std::uint64_t h,const std::uint32_t* w,std::size_t n) {
    for(std::size_t k=0;k<n;++k)h=mixHash(h,w[k]);
    return h;
}
// Codes that may stand between a piece's unpacks: NOP, OFFSET, BASE, FLUSHE, FLUSH, FLUSHA, MSCALF, MSCNT.
bool meshCode(unsigned cmd) {return cmd==0x00 || cmd==0x02 || cmd==0x03 || cmd==0x10 || cmd==0x11 || cmd==0x13 || cmd==0x15 || cmd==0x17;}
}

std::optional<Vif1Walk> walkVif1(std::span<const std::uint32_t> words) {
    Vif1Walk out;
    unsigned wl=1,cl=1;
    std::size_t i=0;
    std::vector<std::pair<unsigned,std::uint64_t>> program; // VU1 micro memory in force: each MPG's load address and data hash.
    std::optional<Vif1Piece> piece;                          // The piece being walked.
    std::size_t group=0;bool new_group=true;                 // The pieces' group; whether the next piece starts one.
    const auto close=[&] {if(piece && piece->count>1)out.pieces.push_back(*piece);piece.reset();};
    while(i<words.size()) {
        const std::uint32_t code=words[i++];
        const unsigned cmd=(code>>24)&0x7F,imm=code&0xFFFF,num=(code>>16)&0xFF;
        const bool constant=cmd==0x6C && num==34 && (imm&0x3FF)==0;
        if(piece && (constant || (cmd<0x60 && !meshCode(cmd))))close();
        if((cmd<0x60 && !meshCode(cmd)) || (cmd>=0x60 && !constant && !piece))new_group=true; // Other codes or data end a group.
        std::size_t data=0;
        if(cmd==0x01) {wl=(imm>>8)&0xFF;cl=imm&0xFF;}                    // STCYCL
        else if(cmd==0x20)data=1;                                          // STMASK
        else if(cmd==0x30 || cmd==0x31)data=4;                             // STROW, STCOL
        else if(cmd==0x4A) {                                               // MPG
            data=std::size_t(num?num:256)*2;
            if(data>words.size()-i)return std::nullopt;
            const auto at=std::find_if(program.begin(),program.end(),[&](const auto& p){return p.first>=imm;});
            const std::uint64_t h=hashWords(imm,words.data()+i,data);
            if(at!=program.end() && at->first==imm)at->second=h;else program.insert(at,{imm,h});
        } else if(cmd==0x50 || cmd==0x51) {                                // DIRECT, DIRECTHL
            data=std::size_t(imm?imm:65536)*4;
            if(data<=words.size()-i)out.directs.push_back({i,data,0,code});
        } else if(cmd>=0x60) {                                             // UNPACK
            const unsigned vn=(cmd>>2)&3,vl=cmd&3,n=num?num:256;
            const std::size_t elements=wl<=cl?n:std::size_t(cl)*(n/wl)+std::min(n%wl,cl);
            if(vl==3 && vn!=3)return std::nullopt; // V*-5 exists only as V4-5.
            data=(std::size_t(32>>vl)*(vn+1)*elements+31)/32;
            if(data>words.size()-i)return std::nullopt;
            if(constant) {
                std::uint64_t h=0x5049454345ull; // The program in force.
                for(const auto& [at,p]:program)h=mixHash(mixHash(h,at),p);
                if(new_group) {++group;new_group=false;}
                piece=Vif1Piece{out.unpacks.size(),1,h,group};
            } else if(piece) {
                // The mesh's code and its first, middle and last quadword (all of it when shorter).
                const std::size_t quads=data/4;
                std::uint64_t h=mixHash(piece->signature,code);
                if(quads<3)h=hashWords(h,words.data()+i,data);
                else for(const std::size_t q:{std::size_t(0),quads/2,quads-1})h=hashWords(h,words.data()+i+q*4,4);
                piece->signature=h;++piece->count;
            }
            out.unpacks.push_back({i,data,cmd&0xF,code});
        } else if(cmd>0x17 && cmd!=0x20 && cmd!=0x30 && cmd!=0x31)return std::nullopt; // Not a code with a known size.
        if(data>words.size()-i)return std::nullopt;
        i+=data;
    }
    close();
    return out;
}

std::optional<std::vector<Vif1Unpack>> vif1Unpacks(std::span<const std::uint32_t> words) {
    auto w=walkVif1(words);
    return w?std::optional<std::vector<Vif1Unpack>>(std::move(w->unpacks)):std::nullopt;
}

namespace {
bool normal(std::uint32_t word) {const unsigned exponent=(word>>23)&0xFF;return exponent && exponent!=0xFF;}
}

std::optional<std::vector<std::pair<std::size_t,std::size_t>>> alignSequences(std::span<const std::uint64_t> a,std::span<const std::uint64_t> b,std::size_t max_edits) {
    // The common start and end pair as they are; Myers' algorithm runs on what lies between.
    std::size_t head=0;
    while(head<a.size() && head<b.size() && a[head]==b[head])++head;
    std::size_t tail=0;
    while(tail<a.size()-head && tail<b.size()-head && a[a.size()-1-tail]==b[b.size()-1-tail])++tail;
    const auto x0=a.subspan(head,a.size()-head-tail),y0=b.subspan(head,b.size()-head-tail);
    const long n=long(x0.size()),m=long(y0.size());
    std::vector<std::pair<std::size_t,std::size_t>> pairs;
    for(std::size_t i=0;i<head;++i)pairs.emplace_back(i,i);
    // At least |n - m| edits: more than allowed, no search pairs them.
    if(std::size_t(std::abs(n-m))>max_edits)return std::nullopt;
    // One side wholly in the other (a fighter drawn a second time, or no longer): its elements matched to the first
    // equal ones in turn, in linear time; Myers' search needs about the edits squared (1,900 edits: 3.5 ms). On the
    // 21 list pairs dumped around the late in-between pictures of a CPU fight it paired exactly as the search did
    // (2026-12-14); both are shortest edit scripts.
    bool contained=false;
    if(n && m && n!=m) {
        const auto sa=n<m?x0:y0,sb=n<m?y0:x0;
        std::vector<std::pair<std::size_t,std::size_t>> g;
        std::size_t j=0;
        for(std::size_t i=0;i<sa.size();++i) {while(j<sb.size() && sb[j]!=sa[i])++j;if(j==sb.size())break;g.emplace_back(i,j++);}
        if(g.size()==sa.size()) {
            contained=true;
            for(const auto& [i,jj]:g)pairs.emplace_back(n<m?i+head:jj+head,n<m?jj+head:i+head);
        }
    }
    if((n || m) && !contained) {
        // Forward search: v[k] is the furthest x on diagonal k = x - y after d edits; each step's v is
        // kept (diagonals -d..d) to walk the script back.
        const long limit=std::min<long>(long(max_edits),n+m);
        std::vector<long> v(std::size_t(2*limit+3),0);const long mid=limit+1;
        // Each step's v (diagonals -d..d) one after another in one buffer, kept by the thread from call to call: a step
        // starts at d squared. A vector per step allocated and copied about 14 MB for a list that gained a fighter's
        // second drawing (1,900 edits; 2026-12-14).
        thread_local std::vector<std::int32_t> trace;
        trace.clear();
        long found=-1;
        for(long d=0;d<=limit && found<0;++d) {
            for(long k=-d;k<=d;k+=2) {
                long x=(k==-d || (k!=d && v[mid+k-1]<v[mid+k+1]))?v[mid+k+1]:v[mid+k-1]+1;
                long y=x-k;
                while(x<n && y<m && x0[x]==y0[y]) {++x;++y;}
                v[mid+k]=x;
                if(x>=n && y>=m) {found=d;break;}
            }
            trace.insert(trace.end(),v.begin()+(mid-d),v.begin()+(mid+d+1));
        }
        if(found<0)return std::nullopt;
        std::vector<std::pair<std::size_t,std::size_t>> middle;
        long x=n,y=m;
        for(long d=found;d>0;--d) {
            const std::int32_t* p=trace.data()+std::size_t(d-1)*std::size_t(d-1); // Step d - 1 starts at (d - 1) squared.
            const auto at=[&](long k){return long(p[std::size_t(k+d-1)]);};
            const long k=x-y;
            const bool down=k==-d || (k!=d && at(k-1)<at(k+1));
            const long pk=down?k+1:k-1,px=at(pk),py=px-pk;
            const long sx=down?px:px+1,sy=sx-k; // After the edit, before the run of equal elements.
            while(x>sx && y>sy) {--x;--y;middle.emplace_back(std::size_t(x),std::size_t(y));}
            x=px;y=py;
        }
        while(x>0 && y>0) {--x;--y;middle.emplace_back(std::size_t(x),std::size_t(y));}
        for(auto it=middle.rbegin();it!=middle.rend();++it)pairs.emplace_back(it->first+head,it->second+head);
    }
    for(std::size_t i=0;i<tail;++i)pairs.emplace_back(a.size()-tail+i,b.size()-tail+i);
    return pairs;
}

namespace {
float wordFloat(std::uint32_t w) {float f;std::memcpy(&f,&w,4);return f;}
std::uint32_t floatWord(float f) {std::uint32_t w;std::memcpy(&w,&f,4);return w;}
// Four words equal (a quadword), compared in place.
bool sameQuad(const std::uint32_t* a,const std::uint32_t* b) {return a[0]==b[0] && a[1]==b[1] && a[2]==b[2] && a[3]==b[3];}
// A rigid transform at word `at`: three axes (w 0) of sensible length at nearly right angles, then a
// position (w 1). BT2's bone matrices look like this wherever they stand in a block; shifted data,
// constants and the screen matrices do not.
bool rigid(std::span<const std::uint32_t> d,std::size_t at) {
    const auto v=[&](unsigned q,unsigned k){return wordFloat(d[at+q*4+k]);};
    if(std::abs(v(0,3))>1e-6f || std::abs(v(1,3))>1e-6f || std::abs(v(2,3))>1e-6f || v(3,3)!=1.0f)return false;
    float length[3];
    for(unsigned q=0;q<3;++q) {
        float s=0;for(unsigned k=0;k<3;++k)s+=v(q,k)*v(q,k);
        length[q]=std::sqrt(s);
        if(!(length[q]>0.05f && length[q]<20.0f))return false;
    }
    for(unsigned a=0;a<3;++a)for(unsigned b=a+1;b<3;++b) {
        float dot=0;for(unsigned k=0;k<3;++k)dot+=v(a,k)*v(b,k);
        if(std::abs(dot)>0.2f*length[a]*length[b])return false;
    }
    for(unsigned k=0;k<3;++k)if(!std::isfinite(v(3,k)))return false;
    return true;
}
// The same transform in both frames, blended at t into `to` (its 16 words): each axis turns (its length
// blended), the position moves; false when an axis turned further than `min_cos` allows or the position moved
// further than `max_move` (another bone, a cut).
enum class RigidBlend {Done,Turned,Moved};
RigidBlend blendRigid(std::span<const std::uint32_t> older,std::size_t a,std::span<const std::uint32_t> newer,std::size_t b,float t,
                float min_cos,float max_move,std::uint32_t* to) {
    float axes[3][3];
    for(unsigned q=0;q<3;++q) {
        float p[3],r[3],lp=0,lr=0,dot=0;
        for(unsigned k=0;k<3;++k) {p[k]=wordFloat(older[a+q*4+k]);r[k]=wordFloat(newer[b+q*4+k]);lp+=p[k]*p[k];lr+=r[k]*r[k];dot+=p[k]*r[k];}
        lp=std::sqrt(lp);lr=std::sqrt(lr);
        if(dot<min_cos*lp*lr)return RigidBlend::Turned;
        float m[3],lm=0;
        for(unsigned k=0;k<3;++k) {m[k]=p[k]+t*(r[k]-p[k]);lm+=m[k]*m[k];}
        lm=std::sqrt(lm);
        const float scale=(lp+t*(lr-lp))/lm;
        for(unsigned k=0;k<3;++k)axes[q][k]=m[k]*scale;
    }
    float moved=0;
    for(unsigned k=0;k<3;++k) {const float d=wordFloat(newer[b+12+k])-wordFloat(older[a+12+k]);moved+=d*d;}
    if(!(moved<=max_move*max_move))return RigidBlend::Moved;
    std::copy(newer.begin()+std::ptrdiff_t(b),newer.begin()+std::ptrdiff_t(b+16),to);
    for(unsigned q=0;q<3;++q)for(unsigned k=0;k<3;++k)to[q*4+k]=floatWord(axes[q][k]);
    for(unsigned k=0;k<3;++k) {const float p=wordFloat(older[a+12+k]),r=wordFloat(newer[b+12+k]);to[12+k]=floatWord(r-(1-t)*(r-p));}
    return RigidBlend::Done;
}
// A shadow map's camera (19 quadwords): the light's view of a fighter in the last eight, one matrix twice, of which only the
// position (quadwords 14 and 18) follows the fighter. Every scale and turn the same in both frames, but for rounding: the
// game works the matrix out anew each frame, and its last bits change now and then (-455.00952 to -455.00955 in 3 of 8
// pictures of a dash; compared exactly, the shadow was off its place in those in-between pictures, 2026-12-21).
constexpr std::size_t light_block=19;
bool nearlySame(std::uint32_t a,std::uint32_t b) {
    if(a==b)return true;
    const float p=wordFloat(a),q=wordFloat(b);
    return std::abs(p-q)<=1e-5f*std::max(std::abs(p),std::abs(q)); // False for a NaN.
}
bool sameLight(std::span<const std::uint32_t> older,std::size_t a,std::span<const std::uint32_t> newer,std::size_t b) {
    const auto o=older.subspan(a+44,32),n=newer.subspan(b+44,32);
    return std::equal(o.begin(),o.begin()+12,n.begin(),nearlySame) && std::equal(o.begin(),o.begin()+16,o.begin()+16) && std::equal(n.begin(),n.begin()+16,n.begin()+16)
        && nearlySame(o[15],n[15]) && (n[3]|n[7]|n[11])==0 && normal(n[15]);
}
// A camera block (12 quadwords): its last four (the viewport's scale and offset) are the same in both.
bool sameCamera(std::span<const std::uint32_t> older,std::size_t a,std::span<const std::uint32_t> newer,std::size_t b) {
    return std::equal(older.begin()+std::ptrdiff_t(a+32),older.begin()+std::ptrdiff_t(a+48),newer.begin()+std::ptrdiff_t(b+32));
}
}

// Pieces paired by signature, then the other unpacks aligned by their codes and sizes (alignSequences).
std::optional<Vif1Pairing> pairVif1(const Vif1Walk& older,const Vif1Walk& newer,std::size_t max_edits) {
    const auto& a=older.unpacks;const auto& b=newer.unpacks;
    Vif1Pairing out{&a,&b,{},&older.directs,&newer.directs,0,&newer.pieces};
    std::vector<char> in_a(a.size(),0),in_b(b.size(),0); // Unpacks of paired pieces.
    // The older pieces by signature (list order among equal ones); each newer piece takes the first free one.
    std::vector<std::pair<std::uint64_t,std::size_t>> by;by.reserve(older.pieces.size());
    for(std::size_t n=0;n<older.pieces.size();++n)by.emplace_back(older.pieces[n].signature,n);
    std::sort(by.begin(),by.end());
    std::vector<std::size_t> taken(by.size(),0); // At the start of each run of equal signatures: how many are taken.
    for(const auto& y:newer.pieces) {
        const auto run=std::lower_bound(by.begin(),by.end(),std::pair<std::uint64_t,std::size_t>(y.signature,0));
        if(run==by.end() || run->first!=y.signature)continue;
        const std::size_t r=std::size_t(run-by.begin());
        if(r+taken[r]>=by.size() || by[r+taken[r]].first!=y.signature)continue;
        const auto& x=older.pieces[by[r+taken[r]].second];
        bool same=x.count==y.count;
        for(std::size_t k=0;same && k<y.count;++k)same=a[x.first+k].code==b[y.first+k].code && a[x.first+k].words==b[y.first+k].words;
        if(!same)continue; // Another mesh after all: left to the alignment.
        ++taken[r];++out.pieces;
        for(std::size_t k=0;k<y.count;++k) {out.pairs.emplace_back(x.first+k,y.first+k);in_a[x.first+k]=1;in_b[y.first+k]=1;}
    }
    // The rest in units: a piece without a partner is one unit (its codes and sizes), every other unpack a unit of its
    // own. The units are aligned first, then the unpacks of units that differ between two aligned ones. A fighter's
    // pieces drawn a second time or no longer (44 to 91 pieces, an afterimage) are then about 44 unit edits; aligned
    // unpack by unpack they were about 3,000 edits and 14 to 20 ms (Myers' cost grows with the edits squared): the
    // in-between picture came late, about every 1.5 s of a CPU fight (2026-12-14).
    struct Unit {std::size_t first,count;}; // The unit's unpacks: first to first + count - 1.
    const auto key=[](const Vif1Unpack& u){return std::uint64_t(u.code)|std::uint64_t(u.words)<<32;};
    const auto units=[&key](const std::vector<Vif1Unpack>& u,const std::vector<Vif1Piece>& pieces,const std::vector<char>& in,std::vector<Unit>& out) {
        std::vector<std::uint64_t> k;k.reserve(u.size());
        std::size_t p=0;
        for(std::size_t n=0;n<u.size();) {
            if(in[n]) {++n;continue;}
            while(p<pieces.size() && pieces[p].first<n)++p;
            if(p<pieces.size() && pieces[p].first==n) {
                std::uint64_t h=0x554E4954ull; // "UNIT"
                for(std::size_t c=0;c<pieces[p].count;++c)h=mixHash(h,key(u[n+c]));
                k.push_back(h);out.push_back({n,pieces[p].count});n+=pieces[p].count;
            } else {k.push_back(key(u[n]));out.push_back({n,1});++n;}
        }
        return k;
    };
    std::vector<Unit> ua,ub;
    const auto ka=units(a,older.pieces,in_a,ua),kb=units(b,newer.pieces,in_b,ub);
    const auto matched=alignSequences(ka,kb,max_edits);
    if(!matched)return std::nullopt;
    std::size_t rest=0,rest_pairs=0;
    for(const auto& u:ua)rest+=u.count;
    for(const auto& u:ub)rest+=u.count;
    // The unpacks of units [ia, ea) and [ib, eb), aligned one by one.
    const auto fine=[&](std::size_t ia,std::size_t ea,std::size_t ib,std::size_t eb) {
        if(ia==ea || ib==eb)return true;
        std::vector<std::uint64_t> ga,gb;std::vector<std::size_t> at_a,at_b;
        for(std::size_t n=ia;n<ea;++n)for(std::size_t c=0;c<ua[n].count;++c) {ga.push_back(key(a[ua[n].first+c]));at_a.push_back(ua[n].first+c);}
        for(std::size_t n=ib;n<eb;++n)for(std::size_t c=0;c<ub[n].count;++c) {gb.push_back(key(b[ub[n].first+c]));at_b.push_back(ub[n].first+c);}
        const auto aligned=alignSequences(ga,gb,max_edits);
        if(!aligned)return false;
        for(const auto& [i,j]:*aligned)out.pairs.emplace_back(at_a[i],at_b[j]);
        rest_pairs+=aligned->size();
        return true;
    };
    std::size_t ia=0,ib=0;
    for(const auto& [i,j]:*matched) {
        if(!fine(ia,i,ib,j))return std::nullopt;
        const auto& x=ua[i];const auto& y=ub[j];
        bool same=x.count==y.count;
        for(std::size_t c=0;same && c<x.count;++c)same=key(a[x.first+c])==key(b[y.first+c]);
        if(same) {for(std::size_t c=0;c<x.count;++c)out.pairs.emplace_back(x.first+c,y.first+c);rest_pairs+=x.count;}
        else if(!fine(i,i+1,j,j+1))return std::nullopt; // Equal keys of different units (a hash collision).
        ia=i+1;ib=j+1;
    }
    if(!fine(ia,ua.size(),ib,ub.size()))return std::nullopt;
    out.aligned=rest;out.edits=rest-2*rest_pairs;
    if(out.edits>max_edits)return std::nullopt;
    std::sort(out.pairs.begin(),out.pairs.end(),[](const auto& p,const auto& q){return p.second<q.second;});
    return out;
}

std::optional<std::vector<std::uint32_t>> blendVif1(std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                                                    std::size_t* blended,std::size_t* unmatched,std::size_t max_edits,std::size_t* refused) {
    const auto a=walkVif1(older),b=walkVif1(newer);
    if(!a || !b)return std::nullopt;
    const auto pairing=pairVif1(*a,*b,max_edits);
    if(!pairing)return std::nullopt;
    return blendVif1(*pairing,older,newer,t,blended,unmatched,refused);
}

void Vif1Overlay::reset(std::span<const std::uint32_t> newer) {
    newer_=newer;regions_.clear();copied_.clear();sorted_=true;
    if(capacity_<newer.size()) {buffer_=std::make_unique_for_overwrite<std::uint32_t[]>(newer.size());capacity_=newer.size();}
}

std::uint32_t* Vif1Overlay::touch(const Vif1Unpack& block) {
    const std::size_t from=block.start-1,to=block.start+block.words; // The code word is the one before the data.
    if(copied_.insert(from).second) {
        std::copy(newer_.begin()+std::ptrdiff_t(from),newer_.begin()+std::ptrdiff_t(to),buffer_.get()+from);
        if(!regions_.empty() && regions_.back().first>from)sorted_=false;
        regions_.emplace_back(from,to);
    }
    return buffer_.get();
}

const std::vector<std::pair<std::size_t,std::size_t>>& Vif1Overlay::sorted() const {
    if(!sorted_) {std::sort(regions_.begin(),regions_.end());sorted_=true;}
    return regions_;
}

void Vif1Overlay::flatten(std::vector<std::uint32_t>& out) const {
    out.clear();out.reserve(newer_.size());
    each([&](std::span<const std::uint32_t> s){out.insert(out.end(),s.begin(),s.end());});
}

void blendVif1(std::vector<std::uint32_t>& out,const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
               std::size_t* blended,std::size_t* unmatched,std::size_t* refused,Vif1Refusals* kinds) {
    thread_local Vif1Overlay overlay;
    overlay.reset(newer);
    blendVif1(overlay,pairing,older,newer,t,blended,unmatched,refused,kinds);
    overlay.flatten(out);
}

void blendVif1(Vif1Overlay& out,const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
               std::size_t* blended,std::size_t* unmatched,std::size_t* refused,Vif1Refusals* kinds) {
    const auto* a=pairing.older;const auto* b=pairing.newer;const auto* pairs=&pairing.pairs;
    if(blended)*blended=0;
    if(unmatched)*unmatched=b->size()-pairs->size();
    if(refused)*refused=0;
    if(t>=1)return; // The newer list as it is (out reset to it by the caller).
    std::size_t changed=0,others=0;
    // Each camera's screen matrices (its first eight quadwords, as the newer frame has them) and their blend.
    struct Camera {std::array<std::uint32_t,32> newer,blend;};
    std::vector<Camera> cameras;std::vector<GsPacketCamera> screen_cameras;
    // A fighter's bones (quadwords 0 to 7 of its pieces' constant blocks) are blended only all together: when one turned
    // or moved too far (a fighter spinning round in a frame: 19 bones past 150 degrees, flip 1,295 of the CPU fight),
    // those left at the newer pose beside blended ones made a body of two poses. Then the whole fighter is the newer
    // frame's (camera blended as ever).
    std::vector<std::size_t> group_of;  // Each newer unpack's group of pieces (0: none).
    std::vector<char> held;             // By group: a bone refused.
    struct Bone {std::size_t at,group;std::array<std::uint32_t,16> to;const Vif1Unpack* block;};
    std::vector<Bone> bones;
    if(pairing.newer_pieces && !pairing.newer_pieces->empty()) {
        group_of.assign(b->size(),0);
        for(const auto& p:*pairing.newer_pieces)for(std::size_t k=0;k<p.count;++k)group_of[p.first+k]=p.group;
        held.assign(pairing.newer_pieces->back().group+1,0);
    }
    for(const auto& [i,j]:*pairs) {
        const auto& x=(*a)[i];const auto& y=(*b)[j];
        if(y.format!=0xC)continue; // V4-32
        const std::size_t quadwords=y.words/4;
        if(std::memcmp(older.data()+x.start,newer.data()+y.start,x.words*4)==0)continue;
        // A camera block: its screen matrices (projective, not rigid) blended linearly, and noted, so that every
        // copy of them in the list (objects carry the camera's matrices with their own data) moves with it.
        if(quadwords==12 && sameCamera(older,x.start,newer,y.start)) {
            Camera c;
            for(std::size_t w=0;w<32;++w) {
                const std::uint32_t p=older[x.start+w],q=newer[y.start+w];
                c.newer[w]=q;c.blend[w]=q;
                if(p==q || !normal(p) || !normal(q))continue;
                const float fp=wordFloat(p),fq=wordFloat(q);
                c.blend[w]=floatWord(fq-(1-t)*(fq-fp));
            }
            cameras.push_back(c);
            // One that projects (its w is not constant) with a viewport after it is the packets' camera too.
            const auto* w=newer.data()+y.start;
            if((w[3]|w[7]|w[11])!=0 && !(w[33]|w[34]|w[35]|w[36]|w[38]|w[39])) {
                GsPacketCamera p;p.at=y.start;
                std::memcpy(p.older.data(),older.data()+x.start,64);std::memcpy(p.newer.data(),w,64);std::memcpy(p.blend.data(),c.blend.data(),64);
                screen_cameras.push_back(p);
            }
            continue;
        }
        // The light's camera a fighter's shadow is drawn with, its position halfway, as the fighter in it and the matrix that
        // lays the shadow on the ground (a rigid transform, below) are. Left at the newer frame's, the shadow lay half a frame's
        // move off its place in every in-between picture, to and fro as the fighter dashed (the user, 2026-12-21).
        if(quadwords==light_block && sameLight(older,x.start,newer,y.start)) {
            float reach=0; // The largest scale: as far in the world as a bone may move.
            for(std::size_t w=44;w<56;++w)reach=std::max(reach,std::abs(wordFloat(newer[y.start+w])));
            float moved=0;
            for(std::size_t w=56;w<59;++w) {const float d=wordFloat(newer[y.start+w])-wordFloat(older[x.start+w]);moved+=d*d;}
            if(moved<=200.0f*200.0f*reach*reach) {
                auto* to=out.touch(y);
                for(std::size_t w=56;w<59;++w) {
                    const float p=wordFloat(older[x.start+w]),r=wordFloat(newer[y.start+w]);
                    to[y.start+w]=to[y.start+w+16]=floatWord(r-(1-t)*(r-p));
                }
                changed+=6;
            }
            continue;
        }
        // Rigid transforms (bones) where the older frame has one at the same place (the pair's unpacks have the
        // same code and size). A bone may turn by up to 150 degrees in a frame (fast moves; one left at the newer
        // pose beside blended ones tears the skin between them). Data that moved within its chunk (something
        // before it changed size) is not searched for: a pairing found by a shift could take another bone and put
        // a piece of a fighter elsewhere (measured on in-between pictures, 2026-10-26); it stays the newer frame's.
        std::size_t done=0,transforms=0,turned=0,moved=0;
        const std::size_t group=group_of.empty() || quadwords!=34?0:group_of[j];
        for(std::size_t q=0;q+4<=quadwords;) {
            if(!rigid(newer,y.start+q*4)) {++q;continue;}
            ++transforms;
            std::array<std::uint32_t,16> to;
            if(rigid(older,x.start+q*4)) {
                const auto result=blendRigid(older,x.start+q*4,newer,y.start+q*4,t,-0.866f,200.0f,to.data());
                if(result==RigidBlend::Done && group && q<8) {bones.push_back({y.start+q*4,group,to,&y});++done;}
                else if(result==RigidBlend::Done) {std::copy(to.begin(),to.end(),out.touch(y)+y.start+q*4);changed+=12;++done;}
                else {
                    ++(result==RigidBlend::Turned?turned:moved);
                    if(group && q<8)held[group]=1;
                    if(kinds && quadwords==34 && q<8)++(result==RigidBlend::Turned?kinds->bones_turned:kinds->bones_moved); // A piece's own bone.
                }
            } else if(kinds && quadwords==34 && q<8)++kinds->bones_unpaired;
            if(kinds && quadwords==34 && q<8)++kinds->bones;
            q+=4;
        }
        if(!done) {
            ++others;
            if(kinds)++(!transforms?kinds->no_transform:turned?kinds->turned:moved?kinds->moved:kinds->older_not_rigid);
        }
    }
    for(const auto& bone:bones) {
        if(held[bone.group]) {if(kinds)++kinds->bones_held;continue;}
        std::copy(bone.to.begin(),bone.to.end(),out.touch(*bone.block)+bone.at);changed+=12;
    }
    if(kinds)for(const char h:held)kinds->fighters_held+=std::size_t(h);
    // Every copy of a camera's screen matrices in the newer list's V4-32 data: the blended camera. One walk over
    // the list for all cameras and both halves (a walk per camera and half read the 2.4 MB list again each
    // time); each walk goes on four quadwords after a copy, and the copies are written in the order of those
    // walks (camera, unpack, half), so overlapping copies end the same.
    if(!cameras.empty()) {
        const std::size_t kinds=cameras.size()*2;
        std::array<std::uint64_t,4> first{}; // The first words' low bytes, to pass over most quadwords at once.
        for(const auto& c:cameras)for(std::size_t half=0;half<2;++half) {const std::uint8_t x=std::uint8_t(c.newer[half*16]);first[x>>6]|=1ull<<(x&63);}
        struct Copy {std::size_t camera,unpack,half,at;};
        std::vector<Copy> copies;
        std::vector<std::size_t> next(kinds);
        for(std::size_t u=0;u<b->size();++u) {
            const auto& y=(*b)[u];
            if(y.format!=0xC)continue;
            std::fill(next.begin(),next.end(),std::size_t(0));
            for(std::size_t q=0;q+4<=y.words/4;++q) {
                const auto* w=newer.data()+y.start+q*4;
                const std::uint8_t x=std::uint8_t(w[0]);
                if(!(first[x>>6]>>(x&63)&1))continue;
                for(std::size_t k=0;k<kinds;++k) {
                    const auto* m=cameras[k/2].newer.data()+(k%2)*16;
                    if(q<next[k] || w[0]!=m[0] || !sameQuad(w,m) || !sameQuad(w+4,m+4) || !sameQuad(w+8,m+8) || !sameQuad(w+12,m+12))continue;
                    copies.push_back({k/2,u,k%2,y.start+q*4});next[k]=q+4;
                }
            }
        }
        std::stable_sort(copies.begin(),copies.end(),[](const Copy& p,const Copy& r){
            return std::tie(p.camera,p.unpack,p.half)<std::tie(r.camera,r.unpack,r.half);});
        for(const auto& c:copies) {
            const auto from=cameras[c.camera].blend.begin()+std::ptrdiff_t(c.half*16);
            std::copy(from,from+16,out.touch((*b)[c.unpack])+c.at);
            changed+=16;
        }
    }
    changed+=3*blendGsPackets(out,older,newer,t,pairing.older_directs,pairing.newer_directs,&screen_cameras); // vu/gs_packet_blend.h
    if(blended)*blended=changed;
    if(unmatched)*unmatched=b->size()-pairs->size();
    if(refused)*refused=others;
}

std::vector<std::uint32_t> blendVif1(const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                                     std::size_t* blended,std::size_t* unmatched,std::size_t* refused) {
    std::vector<std::uint32_t> out;
    blendVif1(out,pairing,older,newer,t,blended,unmatched,refused);
    return out;
}

float cameraTurn(std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,std::size_t max_edits) {
    const auto a=walkVif1(older),b=walkVif1(newer);
    if(!a || !b)return 1;
    const auto pairing=pairVif1(*a,*b,max_edits);
    return pairing?cameraTurn(*pairing,older,newer):1;
}

float cameraTurn(const Vif1Pairing& pairing,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer) {
    float smallest=1;
    for(const auto& [i,j]:pairing.pairs) {
        const auto& x=(*pairing.older)[i];const auto& y=(*pairing.newer)[j];
        if(y.format!=0xC || y.words!=12*4 || !sameCamera(older,x.start,newer,y.start))continue;
        for(unsigned q=4;q<7;++q) {
            float dot=0,la=0,lb=0;
            for(int k=0;k<3;++k) {
                const float p=wordFloat(older[x.start+q*4+k]),r=wordFloat(newer[y.start+q*4+k]);
                dot+=p*r;la+=p*p;lb+=r*r;
            }
            if(la>1e-12f && lb>1e-12f && std::isfinite(dot))smallest=std::min(smallest,dot/std::sqrt(la*lb));
        }
    }
    return smallest;
}

float firstCameraTurn(const Vif1Walk& older,std::span<const std::uint32_t> older_words,const Vif1Walk& newer,std::span<const std::uint32_t> newer_words) {
    const auto first=[](const Vif1Walk& w)->const Vif1Unpack* {
        for(const auto& u:w.unpacks)if(u.format==0xC && u.words==12*4)return &u;
        return nullptr;
    };
    const auto* x=first(older);const auto* y=first(newer);
    if(!x || !y || !sameCamera(older_words,x->start,newer_words,y->start))return 1;
    Vif1Pairing one{&older.unpacks,&newer.unpacks,{{std::size_t(x-older.unpacks.data()),std::size_t(y-newer.unpacks.data())}}};
    return cameraTurn(one,older_words,newer_words);
}
