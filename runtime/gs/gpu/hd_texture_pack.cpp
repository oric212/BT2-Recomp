#include "gs/gpu/hd_texture_pack.h"
#include "gs/textures/loaded_textures.h"
#include "gs/textures/opaque_alpha.h"
#include "host/thread_priority.h"
#include "gs/gpu/hd_texture_image.h"
#include "device.hpp"
#include "thread_id.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <set>
#include <cstring>
#include <fstream>
#include <stdexcept>

// `done`: loaded, or refused (`none`).
struct HdTexturePack::Entry {Image image;std::filesystem::path path;std::uint64_t bytes=0,used=0;bool none=false,done=false;};

namespace {
std::uint32_t u32(const std::vector<std::uint8_t>& d,std::size_t at) {std::uint32_t v;std::memcpy(&v,d.data()+at,4);return v;}
bool isDds(const std::filesystem::path& p) {
    auto e=p.extension().string();std::transform(e.begin(),e.end(),e.begin(),[](unsigned char c){return char(std::tolower(c));});
    return e==".dds";
}
// The pack's names below `root`, in path order, so the first of a duplicated name is always the same one.
std::vector<std::filesystem::path> ddsFiles(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> files;
    if(!std::filesystem::is_directory(root))return files;
    for(const auto& e:std::filesystem::recursive_directory_iterator(root))if(e.is_regular_file() && isDds(e.path()))files.push_back(e.path());
    std::sort(files.begin(),files.end());
    return files;
}
}

std::optional<HdTexturePack::Dds> HdTexturePack::readDds(const std::vector<std::uint8_t>& file) {
    if(file.size()<128 || std::memcmp(file.data(),"DDS ",4))return std::nullopt;
    Dds dds;dds.height=u32(file,12);dds.width=u32(file,16);
    const std::uint32_t mips=std::max<std::uint32_t>(1,u32(file,28));
    const std::uint32_t fourcc=u32(file,84);
    std::size_t at=128;
    auto code=[](const char* c){std::uint32_t v;std::memcpy(&v,c,4);return v;};
    if(fourcc==code("DX10")) {
        if(file.size()<148)return std::nullopt;
        switch(u32(file,128)) { // DXGI format; sRGB variants are read as UNORM.
        case 71:case 72:dds.format=VK_FORMAT_BC1_RGBA_UNORM_BLOCK;dds.block_bytes=8;break;
        case 74:case 75:dds.format=VK_FORMAT_BC2_UNORM_BLOCK;dds.block_bytes=16;break;
        case 77:case 78:dds.format=VK_FORMAT_BC3_UNORM_BLOCK;dds.block_bytes=16;break;
        case 98:case 99:dds.format=VK_FORMAT_BC7_UNORM_BLOCK;dds.block_bytes=16;break;
        default:return std::nullopt;
        }
        at=148;
    } else if(fourcc==code("DXT1")) {dds.format=VK_FORMAT_BC1_RGBA_UNORM_BLOCK;dds.block_bytes=8;}
    else if(fourcc==code("DXT3")) {dds.format=VK_FORMAT_BC2_UNORM_BLOCK;dds.block_bytes=16;}
    else if(fourcc==code("DXT5")) {dds.format=VK_FORMAT_BC3_UNORM_BLOCK;dds.block_bytes=16;}
    else return std::nullopt;
    if(!dds.width || !dds.height || dds.width>16384 || dds.height>16384)return std::nullopt;
    for(std::uint32_t level=0,w=dds.width,h=dds.height;level<mips;++level,w=std::max(1u,w/2),h=std::max(1u,h/2)) {
        const std::size_t size=std::size_t((w+3)/4)*((h+3)/4)*dds.block_bytes;
        if(at+size>file.size())break; // A shorter mip chain than the header says: keep the levels present.
        dds.levels.emplace_back(file.begin()+std::ptrdiff_t(at),file.begin()+std::ptrdiff_t(at+size));at+=size;
    }
    if(dds.levels.empty())return std::nullopt;
    return dds;
}

std::optional<HdTexturePack::Key> HdTexturePack::key(const std::string& stem) {
    // Hexadecimal parts separated by '-': two (texture, format) or three (texture, palette, format).
    std::uint64_t parts[3]{};unsigned count=0;
    for(std::size_t at=0;;) {
        const auto end=std::min(stem.find('-',at),stem.size());
        if(count==3 || end==at || end-at>16)return std::nullopt; // More than three parts, or an empty or long one.
        std::uint64_t value=0;
        for(std::size_t i=at;i<end;++i) {
            const char c=stem[i];
            const int digit=c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:c>='A' && c<='F'?c-'A'+10:-1;
            if(digit<0)return std::nullopt;
            value=value<<4|std::uint64_t(digit);
        }
        parts[count++]=value;
        if(end==stem.size())break;
        at=end+1;
    }
    if(count<2 || parts[count-1]>0xFFFFFFFFull)return std::nullopt;
    Key k;k.texture=parts[0];k.format=std::uint32_t(parts[count-1])&~0x4000u;
    if(count==3) {k.palette=parts[1];k.has_palette=true;}
    return k;
}

HdTexturePack::HdTexturePack(Vulkan::Device& device,const std::filesystem::path& folder,std::uint64_t budget_bytes,bool playstation_buttons,
                             const std::filesystem::path& overrides)
    :device_(device),budget_(budget_bytes) {
    const auto replacements=std::filesystem::is_directory(folder/"replacements")?folder/"replacements":folder;
    if(!std::filesystem::is_directory(replacements))throw std::runtime_error("HD textures: no pack folder at "+folder.string());
    for(const auto& file:ddsFiles(replacements))
        if(const auto k=key(file.stem().string()))if(!index_.emplace(*k,file).second)++duplicates;
    if(playstation_buttons)for(const auto& file:ddsFiles(folder/"Original Buttons"))if(const auto k=key(file.stem().string()))index_[*k]=file;
    std::vector<Key> overridden;
    if(!overrides.empty())for(const auto& file:ddsFiles(overrides))if(const auto k=key(file.stem().string())) {index_[*k]=file;overridden.push_back(*k);}
    // The port's own few files are loaded from the start, so they are there at their first draw.
    for(const auto& k:overridden)entry(&index_.at(k));
    for(const auto& named:index_)if(named.first.has_palette)variants_[Key{named.first.texture,0,named.first.format,false}].push_back(&named);
    if(const char* log=std::getenv("BT2_HD_VARIANT_LOG"))choice_log_=std::fopen(log,"w");
    for(unsigned n=0;n<reader_threads;++n)readers_.emplace_back([this]{read();});
    loader_=std::thread([this]{run();});
}

HdTexturePack::~HdTexturePack() {
    {std::lock_guard<std::mutex> hold(lock_);stop_=true;}
    changed_.notify_all();
    for(auto& reader:readers_)reader.join();
    loader_.join();
    if(follower_.joinable())follower_.join();
    for(auto& [name,entry]:cache_)delete entry;
    if(choice_log_)std::fclose(choice_log_);
}

void HdTexturePack::expect(std::uint64_t texture,std::uint32_t format) {
    std::lock_guard<std::mutex> hold(lock_);
    if(ahead_.empty())ahead_bytes_=0;
    if(const auto one=index_.find(Key{texture,0,format,false});one!=index_.end() && !cache_.contains(&one->second))ahead_.push_back({&one->second,false,true});
    if(const auto list=variants_.find(Key{texture,0,format,false});list!=variants_.end())
        for(const auto* variant:list->second)
            if(!cache_.contains(&variant->second) || !colours_[&variant->second].asked)ahead_.push_back({&variant->second,true,true});
    changed_.notify_all();
}

void HdTexturePack::followLoads(std::span<const std::uint8_t> ram) {
    if(follower_.joinable())return;
    ram_=ram;
    follower_=std::thread([this]{follow();});
}

void HdTexturePack::stopFollowing() {
    {std::lock_guard<std::mutex> hold(lock_);stop_following_=true;}
    changed_.notify_all();
    if(follower_.joinable())follower_.join();
}

void HdTexturePack::noteLoads(std::uint64_t count,bool fight) {
    std::lock_guard<std::mutex> hold(lock_);
    in_fight_=fight;
    if(count!=loads_) {loads_=count;since_load_=0;}
    else if(since_load_>=quiet_flips)return;
    else ++since_load_;
    scan_wanted_=true;
    changed_.notify_all();
}

void HdTexturePack::follow() {
    giveWayToTheGame();
    std::set<std::uint32_t> formats;
    for(const auto& [name,file]:index_)formats.insert(name.format);
    LoadedTextures loaded_textures(std::move(formats),[this](const LoadedTextures::Texture& t) { // index_ and variants_ never change.
        const Key key{t.texture,0,t.format,false};
        return variants_.contains(key) || index_.contains(key);
    });
    std::unique_lock<std::mutex> hold(lock_);
    for(;;) {
        changed_.wait(hold,[this]{return stop_ || stop_following_ || scan_wanted_;});
        if(stop_ || stop_following_)return;
        scan_wanted_=false;hold.unlock();
        const auto began=std::chrono::steady_clock::now();
        const auto textures=loaded_textures.scan(ram_);
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
        for(const auto& t:textures)expect(t.texture,t.format);
        hold.lock();
        ++scans;scan_seconds+=seconds;
        changed_.wait_for(hold,in_fight_?scan_pause_in_fight:scan_pause,[this]{return stop_ || stop_following_;});
    }
}

HdTexturePack::Entry* HdTexturePack::entry(const std::filesystem::path* file) {
    if(const auto cached=cache_.find(file);cached!=cache_.end())return cached->second;
    auto* made=new Entry;made->path=*file;
    cache_.emplace(file,made);
    wanted_.push_back({file,false});
    changed_.notify_all();
    return made;
}

HdTexturePack::Found HdTexturePack::find(const Key& name) {
    std::unique_lock<std::mutex> hold(lock_);
    const std::filesystem::path* file=nullptr;
    if(const auto same=index_.find(name);same!=index_.end())file=&same->second;
    else if(name.has_palette)
        if(const auto every=index_.find(Key{name.texture,0,name.format,false});every!=index_.end())file=&every->second;
    if(!file) {++missing;return {};}
    const bool first=!cache_.contains(file);
    entry(file);
    // The first time, a little time for the loader (the file is small; most are ready for their first draw),
    // within what is left of the frame's wait.
    if(first && wait_left_>0) {
        const auto began=std::chrono::steady_clock::now();
        changed_.wait_for(hold,std::chrono::duration<double>(wait_left_),[&]{
            const auto it=cache_.find(file);return it==cache_.end() || it->second->done;
        });
        wait_left_-=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
    }
    const auto it=cache_.find(file);
    if(it==cache_.end()) {++waiting;return {nullptr,true};} // Dropped for the budget meanwhile: asked for again next time.
    auto* e=it->second;
    if(e->none) {++missing;return {};}
    if(!e->image.handle) {++waiting;if(first)++late;return {nullptr,true};} // Drawn as the original until loaded.
    e->used=++tick_;++found;
    return {&e->image,false};
}

void HdTexturePack::startFrame() {std::lock_guard<std::mutex> hold(lock_);wait_left_=frame_wait_seconds;}

HdTexturePack::Choice HdTexturePack::closest(std::uint64_t texture,std::uint32_t format,const TextureColours& wanted) {
    std::lock_guard<std::mutex> hold(lock_);
    const auto list=variants_.find(Key{texture,0,format,false});
    if(list==variants_.end())return {};
    // First the amount of detail, then the colour (2026-12-08, the user: parts of fighters' bodies without their
    // lines from frame to frame): a pack often holds a fighter texture with its lines and plain (lines hidden by
    // the palette), and when the game fades lines in or lights a body anew, the colours of both can be about as far
    // from the game's, so the colour alone chose the plain one in many frames (in a fight, 412 of 3,668 choices
    // for a texture with clear lines; 36 so).
    struct Candidate {const Key* key;float detail,colour;const TextureColours* level;};
    std::vector<Candidate> candidates;bool loading=false;
    for(const auto* variant:list->second) {
        auto& c=colours_[&variant->second];
        if(!c.done) {
            if(!c.asked) {c.asked=true;variants_wanted_.push_back({&variant->second,true});changed_.notify_all();}
            loading=true;continue;
        }
        if(c.levels.empty())continue;
        // The level as wide as the game's texture (the spreads of a cell compare only at one scale), else the
        // nearest one.
        const TextureColours* level=&c.levels.front();
        for(const auto& l:c.levels)
            if(std::abs(int(l.width)-int(wanted.width))<std::abs(int(level->width)-int(wanted.width)))level=&l;
        const auto colour=TextureColours::distance(wanted,*level);
        const auto detail=TextureColours::detailDistance(wanted,*level);
        if(colour && detail)candidates.push_back({&variant->first,*detail,*colour,level});
    }
    if(loading)return {std::nullopt,true};
    if(candidates.empty())return {};
    // Variants of one look have about the same detail: those near the least detail distance count as equals.
    float least=candidates.front().detail;
    for(const auto& c:candidates)least=std::min(least,c.detail);
    const float equal=least+std::max(0.15f,0.1f*least); // Detail distances are log ratios.
    const Key* best=nullptr;const TextureColours* best_level=nullptr;float nearest=0;
    for(const auto& c:candidates)
        if(c.detail<=equal && (!best || c.colour<nearest)) {best=c.key;best_level=c.level;nearest=c.colour;}
    // Its colours taken to the game's: the limit is on what that leaves.
    const auto fit=TextureColours::fit(wanted,*best_level).value_or(TextureColours::Fit{});
    nearest=TextureColours::distance(wanted,fit.apply(*best_level)).value_or(nearest);
    if(choice_log_) {
        // One line a choice: texture, format, the game's width and mean spread, the chosen palette (0: none within the
        // limit), then each candidate's palette, detail distance, colour distance and mean spread.
        float spread=0;unsigned n=0;
        for(unsigned c=0;c<TextureColours::cells;++c)if(wanted.cover[c]>=1.0f/16) {spread+=wanted.spread[c];++n;}
        std::fprintf(choice_log_,"%016llx %08x w%u s%.1f -> %016llx |",(unsigned long long)texture,format,wanted.width,n?spread/float(n):0.0f,
                     (unsigned long long)(nearest>variant_limit?0:best->palette));
        for(const auto& c:candidates) {
            float v=0;unsigned m=0;
            for(unsigned k=0;k<TextureColours::cells;++k)if(wanted.cover[k]>=1.0f/16 && c.level->cover[k]>=1.0f/16) {v+=c.level->spread[k];++m;}
            std::fprintf(choice_log_," %016llx:%.1f:%.1f:%.1f",(unsigned long long)c.key->palette,c.detail,c.colour,m?v/float(m):0.0f);
        }
        std::fprintf(choice_log_," fit %.2f,%.2f,%.2f %.0f,%.0f,%.0f left %.1f\n",fit.gain[0],fit.gain[1],fit.gain[2],fit.offset[0],fit.offset[1],fit.offset[2],nearest);
    }
    if(nearest>variant_limit) {++variants_too_far;return {};}
    ++variants_chosen;
    return {*best,false,fit};
}

void HdTexturePack::waitLoaded() {
    std::unique_lock<std::mutex> hold(lock_);
    changed_.wait(hold,[this]{return wanted_.empty() && variants_wanted_.empty() && ahead_.empty() && !reading_ && read_.empty() && !busy_;});
}

void HdTexturePack::makeImage(const Dds& dds,Entry& entry) {
    auto info=Vulkan::ImageCreateInfo::immutable_2d_image(dds.width,dds.height,VkFormat(dds.format));
    info.levels=unsigned(dds.levels.size());
    std::vector<Vulkan::ImageInitialData> initial;
    std::uint64_t bytes=0;
    for(const auto& level:dds.levels) {initial.push_back({level.data(),0,0});bytes+=level.size();}
    entry.image.handle=device_.create_image(info,initial.data());
    entry.bytes=bytes;
}

namespace {
// A variant's colours at each level of at least 16 x 16 pixels (enough blocks for the cells' averages; a 4 x 4
// level is a single block's two colours), largest first, or its largest level alone when none is.
std::vector<TextureColours> variantColours(const HdTexturePack::Dds& dds) {
    const unsigned bc=dds.block_bytes==8?1:dds.format==VK_FORMAT_BC2_UNORM_BLOCK?2:dds.format==VK_FORMAT_BC3_UNORM_BLOCK?3:0;
    std::vector<TextureColours> levels;
    unsigned w=dds.width,h=dds.height;
    for(std::size_t level=0;level<dds.levels.size() && (level==0 || (w>=16 && h>=16));++level,w/=2,h/=2)
        if(auto colours=TextureColours::ofBlocks(bc,w,h,dds.levels[level]))levels.push_back(*colours);
    return levels;
}
}

namespace {
// A whole file in one read (a stream iterator takes it a byte at a time).
std::vector<std::uint8_t> readFile(const std::filesystem::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in)return {};
    std::vector<std::uint8_t> file(std::size_t(in.tellg()));
    in.seekg(0);
    if(!in.read(reinterpret_cast<char*>(file.data()),std::streamsize(file.size())))return {};
    return file;
}
}

void HdTexturePack::read() {
    giveWayToTheGame();
    std::unique_lock<std::mutex> hold(lock_);
    for(;;) {
        // While the loader has enough read files waiting, reading more would only hold memory.
        changed_.wait(hold,[this]{return stop_ || (read_.size()<read_ahead_limit && (!wanted_.empty() || !variants_wanted_.empty() || !ahead_.empty()));});
        if(stop_)return;
        auto& queue=!wanted_.empty()?wanted_:!variants_wanted_.empty()?variants_wanted_:ahead_;
        const auto job=queue.front();queue.pop_front();
        if(job.ahead) {
            // Half the budget at most in one go: files expected would push out others just loaded.
            if(ahead_bytes_>=budget_/2) {ahead_.clear();changed_.notify_all();continue;}
            if(job.colours) {
                auto& c=colours_[job.file];
                if(c.asked && cache_.contains(job.file)) {changed_.notify_all();continue;}
                c.asked=true;
            } else if(cache_.contains(job.file)) {changed_.notify_all();continue;} // Asked for meanwhile.
        } else if(!job.colours) {
            const auto it=cache_.find(job.file);
            if(it==cache_.end() || it->second->done)continue; // Dropped for the budget, or made from a variant's read.
        }
        ++reading_;hold.unlock();
        // A variant's image is made from the same bytes as its colours (read ahead): the game relights a fighter
        // gradually, so the variants of a texture it draws are soon drawn too.
        Read done{job,{},{}};
        const auto began=std::chrono::steady_clock::now();
        try {
            done.dds=readDds(readFile(*job.file));
            if(done.dds && done.dds->format==VK_FORMAT_BC3_UNORM_BLOCK)for(auto& level:done.dds->levels)opaque_alpha::fix(level);
            if(job.colours && done.dds)done.colours=variantColours(*done.dds);
        } catch(...) {done.dds.reset();}
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
        hold.lock();
        --reading_;read_seconds+=seconds;
        read_.push_back(std::move(done));
        changed_.notify_all();
    }
}

void HdTexturePack::run() {
    Util::register_thread_index(loader_thread_index);
    giveWayToTheGame();
    std::unique_lock<std::mutex> hold(lock_);
    for(;;) {
        changed_.wait(hold,[this]{return stop_ || !read_.empty();});
        if(stop_)return;
        // A file a renderer asked for before a variant's.
        auto next=std::find_if(read_.begin(),read_.end(),[](const Read& r){return !r.job.colours && !r.job.ahead;});
        if(next==read_.end())next=read_.begin();
        Read done=std::move(*next);read_.erase(next);
        busy_=true;hold.unlock();
        changed_.notify_all(); // A reader may read again.
        Entry made;made.path=*done.job.file;
        const auto began=std::chrono::steady_clock::now();
        if(done.dds)try {makeImage(*done.dds,made);} catch(...) {made.image.handle.reset();}
        done.dds.reset();
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-began).count();
        hold.lock();
        busy_=false;image_seconds+=seconds;
        const auto keep=[&](Entry& e) {
            e.image=std::move(made.image);e.bytes=made.bytes;e.used=++tick_;++loaded;
            resident_bytes+=e.bytes;peak_bytes=std::max(peak_bytes,resident_bytes);
        };
        if(done.job.colours || done.job.ahead) {
            if(done.job.colours) {auto& c=colours_[done.job.file];c.done=true;c.levels=std::move(done.colours);}
            if(done.job.ahead)ahead_bytes_+=made.bytes;
            if(made.image.handle && !cache_.contains(done.job.file)) {
                auto* entry=new Entry;entry->path=made.path;entry->done=true;keep(*entry);++(done.job.ahead?expected:read_ahead);
                cache_.emplace(done.job.file,entry);
            }
        } else if(const auto it=cache_.find(done.job.file);it!=cache_.end() && !it->second->done) {
            auto& e=*it->second;e.done=true;e.none=!made.image.handle;
            if(e.none)++refused;else keep(e);
        }
        if(resident_bytes>budget_)evict();
        changed_.notify_all();
    }
}

void HdTexturePack::evict() {
    // Least recently used first; one dropped is loaded again when it is drawn again.
    std::vector<std::pair<std::uint64_t,const std::filesystem::path*>> order;
    for(const auto& [file,entry]:cache_)if(entry->image.handle)order.push_back({entry->used,file});
    std::sort(order.begin(),order.end());
    for(const auto& [used,file]:order) {
        if(resident_bytes<=budget_)break;
        auto it=cache_.find(file);
        resident_bytes-=it->second->bytes;++evicted;
        delete it->second;cache_.erase(it);
    }
}
