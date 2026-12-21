#include "vu/gs_packet_blend.h"
#include "vu/vif1_blend.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <optional>
#include <tuple>

namespace {
// A vertex write in a block: the word it starts at, whether it carries fog (XYZF2, XYZF3) and whether it is a
// 64-bit value (REGLIST, A+D) rather than a packed quadword. XYZ3 and XYZF3 (no drawing kick) count too.
struct Vertex {std::size_t at;bool fog,wide;};
// placed: every vertex has a place on the texture (places).
struct Unit {std::uint64_t key;std::size_t first,count;bool used,placed;};
struct Position {std::int64_t x,y,z;};
// A vertex's place on its texture: S/Q and T/Q in 1/128 of the texture, or UV in steps of 2 texels; the same in both
// frames for a polygon the game projects again (within float rounding, a thousandth of the texture), except where it
// is clipped anew.
struct Place {float u,v;};
// positions: each vertex's as read once (the pairing compares each unit with hundreds of candidates).
struct Parsed {std::vector<Vertex> vertices;std::vector<Position> positions;std::vector<Place> places;std::vector<Unit> units;};

std::uint64_t mix(std::uint64_t h,std::uint64_t v) {return h^(v+0x9E3779B97F4A7C15ull+(h<<6)+(h>>2));}
bool isXyz(unsigned reg) {return reg==0x04 || reg==0x05 || reg==0x0C || reg==0x0D;}
bool isFog(unsigned reg) {return reg==0x04 || reg==0x0C;}

Position read(std::span<const std::uint32_t> w,const Vertex& v) {
    if(v.wide)return {w[v.at]&0xFFFF,w[v.at]>>16,v.fog?w[v.at+1]&0xFFFFFF:w[v.at+1]};
    return {w[v.at]&0xFFFF,w[v.at+1]&0xFFFF,v.fog?(w[v.at+2]>>4)&0xFFFFFF:w[v.at+2]};
}

float asFloat(std::uint32_t w) {float f;std::memcpy(&f,&w,4);return f;}

// The vertices of one block, grouped by GIF tag. A tag whose data runs past the block ends the walk.
void parse(std::span<const std::uint32_t> w,std::size_t start,std::size_t words,Parsed& p) {
    p.vertices.clear();p.positions.clear();p.places.clear();p.units.clear();
    std::uint64_t prim=0,tex0=0;
    // The texture coordinates in force (ST and the Q of RGBAQ or packed ST, or UV) and whether each was written.
    float s=0,t=0,rq=1;std::uint32_t uv=0;bool has_st=false,has_uv=false;
    std::size_t at=start;
    const std::size_t end=start+words;
    while(at+4<=end) {
        const std::uint64_t lo=w[at]|std::uint64_t(w[at+1])<<32,hi=w[at+2]|std::uint64_t(w[at+3])<<32;
        at+=4;
        const unsigned nloop=unsigned(lo&0x7FFF),flg=unsigned(lo>>58)&3,nreg=unsigned(lo>>60)?unsigned(lo>>60):16;
        if(lo>>46&1)prim=(lo>>47)&0x7FF;
        const std::size_t first=p.vertices.size();
        std::uint64_t key=mix(lo&~std::uint64_t(0x8000),hi); // Not EOP: only a block's last tag has it.
        bool keyed=false;
        bool placed=true;
        const auto vertex=[&](std::size_t a,unsigned reg,bool wide) {
            if(!keyed) {key=mix(mix(key,prim),tex0);keyed=true;} // The state of the tag's first vertex.
            p.vertices.push_back({a,isFog(reg),wide});
            p.positions.push_back(read(w,p.vertices.back()));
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
            if(reg==0x01)rq=asFloat(high);
            else if(reg==0x02) {s=asFloat(low);t=asFloat(high);has_st=true;}
            else if(reg==0x03) {uv=low;has_uv=true;}
        };
        if(flg==0) { // PACKED
            const std::size_t size=std::size_t(nloop)*nreg*4;
            if(size>end-at)return;
            for(std::size_t n=0;n<std::size_t(nloop)*nreg;++n) {
                const std::size_t q=at+n*4;
                unsigned reg=unsigned(hi>>(4*(n%nreg)))&15;
                std::uint64_t value=w[q]|std::uint64_t(w[q+1])<<32;
                bool wide=false;
                if(reg==0x0E) {reg=w[q+2]&0xFF;wide=true;} // A+D: the register in the high half.
                if(reg==0x00)prim=wide?value&0x7FF:w[q]&0x7FF;
                else if(reg==0x06 || reg==0x07)tex0=value;
                else if(isXyz(reg))vertex(q,reg,wide);
                else if(wide)coordinate(reg,w[q],w[q+1]);
                else if(reg==0x02) {s=asFloat(w[q]);t=asFloat(w[q+1]);rq=asFloat(w[q+2]);has_st=true;} // Packed ST carries Q.
                else if(reg==0x03) {uv=(w[q]&0x3FFF)|(w[q+1]&0x3FFF)<<16;has_uv=true;}
            }
            at+=size;
        } else if(flg==1) { // REGLIST: 64-bit values
            const std::size_t count=std::size_t(nloop)*nreg,size=(count*2+3)/4*4;
            if(size>end-at)return;
            for(std::size_t n=0;n<count;++n) {
                const std::size_t q=at+n*2;
                const unsigned reg=unsigned(hi>>(4*(n%nreg)))&15;
                if(reg==0x00)prim=w[q]&0x7FF;
                else if(reg==0x06 || reg==0x07)tex0=w[q]|std::uint64_t(w[q+1])<<32;
                else if(isXyz(reg))vertex(q,reg,true);
                else coordinate(reg,w[q],w[q+1]);
            }
            at+=size;
        } else { // IMAGE
            const std::size_t size=std::size_t(nloop)*4;
            if(size>end-at)return;
            at+=size;
        }
        if(p.vertices.size()>first)p.units.push_back({key,first,p.vertices.size()-first,false,placed});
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
std::int64_t between(std::int64_t older,std::int64_t newer,float t) {return newer-std::llround(double(1-t)*double(newer-older));}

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

std::size_t blendGsPackets(Vif1Overlay& out,std::span<const std::uint32_t> older,std::span<const std::uint32_t> newer,float t,
                           const std::vector<Vif1Unpack>* older_blocks,const std::vector<Vif1Unpack>* newer_blocks,float max_pixels) {
    if(t>=1)return 0;
    std::optional<Vif1Walk> walked_older,walked_newer;
    if(!older_blocks && (walked_older=walkVif1(older)))older_blocks=&walked_older->directs;
    if(!newer_blocks && (walked_newer=walkVif1(newer)))newer_blocks=&walked_newer->directs;
    const auto* a=older_blocks;const auto* b=newer_blocks;
    if(!a || !b || a->empty() || b->empty())return 0;
    const auto pairs=alignSequences(keys(older,*a),keys(newer,*b),1024);
    if(!pairs)return 0;
    const std::int64_t limit=std::int64_t(max_pixels*16);
    // Every unit of the newer list's changed or unpaired blocks: its vertices, and where a partner was found, the
    // partner's positions (from), in the same order. Kept per thread from picture to picture.
    // paired: 0 none, 1 the nearest of its kind, 2 at its texture place. block: the newer list's DIRECT block it is in.
    // outvoted: its partner disagrees with its mesh (below).
    struct Moving {std::size_t first,count;int paired;std::size_t block;bool outvoted=false;};
    struct Scratch {
        Parsed pa,pb;
        std::vector<std::tuple<std::uint64_t,std::int64_t,std::size_t>> keyed; // (key, first vertex's x, older unit)
        std::vector<std::size_t> partner;std::vector<int> how;                  // each newer unit's older unit, and how found
        std::vector<std::pair<std::uint64_t,std::size_t>> corners;             // (position, vertex)
        std::vector<Moving> units;std::vector<Vertex> vertices;std::vector<Position> from,now,shift,sum;
        std::vector<std::size_t> group,owner;std::vector<std::int64_t> mesh_count,mesh_units;std::vector<char> known,has_partner,placed_mesh,whole_mesh;
    };
    thread_local Scratch s;
    auto& [pa,pb,keyed,partner,how,corners,units,vertices,from,now,shift,sum,group,owner,mesh_count,mesh_units,known,has_partner,placed_mesh,whole_mesh]=s;
    units.clear();vertices.clear();from.clear();
    const auto add=[&](const Unit& unit,const Unit* older_unit,int paired,std::size_t block) {
        units.push_back({vertices.size(),unit.count,paired,block,false});
        for(std::size_t n=0;n<unit.count;++n) {
            vertices.push_back(pb.vertices[unit.first+n]);
            from.push_back(older_unit?read(older,pa.vertices[older_unit->first+n]):Position{});
        }
    };
    has_partner.assign(b->size(),0);
    for(const auto& [i,j]:*pairs) {
        has_partner[j]=1;
        const auto& x=(*a)[i];const auto& y=(*b)[j];
        if(x.words==y.words && std::memcmp(older.data()+x.start,newer.data()+y.start,x.words*4)==0)continue;
        parse(older,x.start,x.words,pa);parse(newer,y.start,y.words,pb);
        // Each newer unit's partner: first the nearest alike unit at the same place on its texture, then for the
        // rest the nearest alike unit of its kind. The lava of the destroyed Namek (2026-12-21): about 900 decals,
        // sparks and lava triangles a frame in one block, dense; by nearness alone 40% took a neighbour when the camera
        // moved more than half their spacing.
        keyed.clear();
        for(std::size_t u=0;u<pa.units.size();++u)keyed.emplace_back(pa.units[u].key,pa.positions[pa.units[u].first].x,u);
        std::sort(keyed.begin(),keyed.end());
        partner.assign(pb.units.size(),SIZE_MAX);how.assign(pb.units.size(),0);
        for(int pass=0;pass<2;++pass)for(std::size_t n=0;n<pb.units.size();++n) {
            const auto& unit=pb.units[n];
            const bool by_place=pass==0;
            if(partner[n]!=SIZE_MAX || (by_place && !unit.placed))continue;
            // The nearest candidate: the one whose farthest vertex moved least, the first in (x, unit) order among
            // equals. Its first vertex is within the limit across; candidates are taken outward from the unit's x,
            // and a side ends where that x alone is farther than the best found (a glow's layer holds about 1,700
            // triangles of one kind in a block: tried in x order through the limit's whole width, about 236 each,
            // 8.5 ms a frame; fight 3 of the user's recorded fights, 2026-12-21).
            const Position* q0=&pb.positions[unit.first];
            const std::int64_t at=q0->x;
            using Key=std::tuple<std::uint64_t,std::int64_t,std::size_t>;
            const auto lo=std::lower_bound(keyed.begin(),keyed.end(),Key(unit.key,at-limit,0));
            const auto hi=std::upper_bound(lo,keyed.end(),Key(unit.key,at+limit,SIZE_MAX));
            const auto mid=std::lower_bound(lo,hi,Key(unit.key,at,0));
            std::size_t best=SIZE_MAX;std::int64_t best_distance=0,best_x=0;
            const auto consider=[&](const Key& c) {
                const std::size_t index=std::get<2>(c);
                const auto& candidate=pa.units[index];
                if(candidate.used || candidate.count!=unit.count)return;
                if(by_place) {
                    if(!candidate.placed)return;
                    for(std::size_t v=0;v<unit.count;++v) {
                        const Place &e=pb.places[unit.first+v],&f=pa.places[candidate.first+v];
                        if(!(std::abs(e.u-f.u)<=1 && std::abs(e.v-f.v)<=1))return;
                    }
                }
                // Every vertex within the limit, and all moving alike (a quarter of the limit around the first move):
                // a polygon the game clips anew each frame (the sky) has its corners on other edges. A coordinate
                // the same in both frames is held by the edge the game clips to (the destroyed Namek's backdrop:
                // triangles cut at its guard band, x 541.69 and -29.75, y -26, the other corners moving 34 pixels)
                // and is not compared: counted, it left the whole backdrop at the newer frame's place, and the
                // lava behind it showed through where neither frame has it (2026-11-11).
                const Position* p=&pa.positions[candidate.first];
                std::int64_t distance=0,dx0=0,dy0=0;
                bool alike=true,moved_x=false,moved_y=false;
                for(std::size_t v=0;v<unit.count && alike;++v) {
                    const std::int64_t dx=q0[v].x-p[v].x,dy=q0[v].y-p[v].y;
                    if(dx && !moved_x) {dx0=dx;moved_x=true;}
                    if(dy && !moved_y) {dy0=dy;moved_y=true;}
                    const std::int64_t far=std::max(std::abs(dx),std::abs(dy));
                    if(far>distance)distance=far;
                    // Also at its texture place: sparks share one sprite's place (tried without, 2026-12-21: a hit's
                    // spark took another's). The lava plane's widest triangles, whose corners a turning camera moves
                    // unlike, are left to move with their mesh (below).
                    alike=distance<=limit && (!dx || std::abs(dx-dx0)<=limit/4) && (!dy || std::abs(dy-dy0)<=limit/4);
                }
                const std::int64_t cx=std::get<1>(c);
                if(alike && (best==SIZE_MAX || distance<best_distance || (distance==best_distance && (cx<best_x || (cx==best_x && index<best)))))
                    {best=index;best_distance=distance;best_x=cx;}
            };
            for(auto left=mid,right=mid;left!=lo || right!=hi;) {
                const bool take_left=left!=lo && (right==hi || at-std::get<1>(*(left-1))<=std::get<1>(*right)-at);
                const std::int64_t across=take_left?at-std::get<1>(*(left-1)):std::get<1>(*right)-at;
                if(best!=SIZE_MAX && across>best_distance)break; // Every candidate left is at least that far.
                if(take_left)consider(*--left);else consider(*right++);
            }
            if(best!=SIZE_MAX) {pa.units[best].used=true;partner[n]=best;how[n]=by_place?2:1;}
        }
        for(std::size_t n=0;n<pb.units.size();++n)add(pb.units[n],partner[n]!=SIZE_MAX?&pa.units[partner[n]]:nullptr,how[n],j);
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
        corners.emplace_back(std::uint64_t(now[n].x)|std::uint64_t(now[n].y)<<16,n);
    }
    std::sort(corners.begin(),corners.end());
    // Where paired units share a position they should come from one older position too. One that came from another
    // than the most (counting a unit paired at its texture place twice) took another polygon (the lava plane's tiles
    // repeat their texture places 175 pixels apart): it loses its partner and moves with its mesh.
    const auto from_at=[&](std::size_t n){return std::uint64_t(from[n].x)|std::uint64_t(from[n].y)<<16;};
    for(std::size_t r=0;r<corners.size();) {
        std::size_t e=r;
        while(e<corners.size() && corners[e].first==corners[r].first) {
            if(e>r)group[root(owner[corners[e].second])]=root(owner[corners[r].second]);
            ++e;
        }
        if(e-r>1) {
            std::uint64_t most=0;int most_votes=0;
            for(std::size_t k=r;k<e;++k) {
                if(!units[owner[corners[k].second]].paired)continue;
                int votes=0;
                for(std::size_t l=r;l<e;++l)if(units[owner[corners[l].second]].paired && from_at(corners[l].second)==from_at(corners[k].second))
                    votes+=units[owner[corners[l].second]].paired;
                if(votes>most_votes) {most=from_at(corners[k].second);most_votes=votes;}
            }
            for(std::size_t k=r;k<e;++k) {
                auto& unit=units[owner[corners[k].second]];
                if(!unit.paired || from_at(corners[k].second)==most)continue;
                int votes=0;
                for(std::size_t l=r;l<e;++l)if(units[owner[corners[l].second]].paired && from_at(corners[l].second)==from_at(corners[k].second))
                    votes+=units[owner[corners[l].second]].paired;
                if(votes<most_votes)unit.outvoted=true;
            }
        }
        r=e;
    }
    shift.assign(count,Position{});known.assign(count,0);
    for(std::size_t r=0;r<corners.size();) {
        std::size_t e=r;std::size_t source=SIZE_MAX;int trust=0;
        for(;e<corners.size() && corners[e].first==corners[r].first;++e) {
            const auto& unit=units[owner[corners[e].second]];
            if(!unit.outvoted && unit.paired>trust) {source=corners[e].second;trust=unit.paired;}
        }
        if(source!=SIZE_MAX) {
            const Position d{from[source].x-now[source].x,from[source].y-now[source].y,from[source].z-now[source].z};
            for(std::size_t k=r;k<e;++k) {shift[corners[k].second]=d;known[corners[k].second]=1;}
        }
        r=e;
    }
    // Per mesh (at its root unit): the sum of its known shifts and their count; and its units with a partner the
    // vote kept against those without. A mesh moves when at least half its units have one: across a camera cut a
    // few chance partners would carry a whole mesh (the destroyed Namek's lava plane) somewhere neither frame has it.
    sum.assign(units.size(),Position{});mesh_count.assign(units.size(),0);mesh_units.assign(units.size(),0);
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
    std::size_t blended=0;
    for(std::size_t u=0;u<units.size();++u) {
        const std::size_t m=root(u);
        if(!mesh_count[m] || mesh_units[m]<0 || (!placed_mesh[m] && !whole_mesh[m]))continue;
        Position mean{0,0,0};std::int64_t own=0;
        for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n)
            if(known[n]) {mean.x+=shift[n].x;mean.y+=shift[n].y;mean.z+=shift[n].z;++own;}
        if(!own) {mean=sum[m];own=mesh_count[m];}
        mean={mean.x/own,mean.y/own,mean.z/own};
        auto* words=out.touch((*b)[units[u].block]);
        for(std::size_t n=units[u].first;n<units[u].first+units[u].count;++n) {
            const Position q=now[n],d=known[n]?shift[n]:mean;
            write(words,vertices[n],{between(q.x+d.x,q.x,t),between(q.y+d.y,q.y,t),between(q.z+d.z,q.z,t)});
        }
        blended+=units[u].count;
    }
    return blended;
}
